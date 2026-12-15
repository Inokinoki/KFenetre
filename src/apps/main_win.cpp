// SPDX-License-Identifier: GPL-2.0-or-later
//
// kfenetre-appsync: turns the Windows application list into freedesktop .desktop entries so that KService,
// kickoff and KRunner have something to show.
//   sources:  Start Menu shortcuts (all users + current user)  and  shell:AppsFolder (Store/UWP apps and the rest)
//   output:   <apps-dir>\kfenetre-<slug>.desktop, <icons-dir>\<slug>.png, <menu-dir>\applications.menu
//   launch:   kfenetre-appsync --launch <AppUserModelID>   (used by the Exec= line of packaged apps)
#include "appsync_core.h"
#include "watch_core.h"

#include <windows.h>
#include <objbase.h>
#include <propkey.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
using namespace kfenetre::appsync;

namespace
{
std::string narrow(const std::wstring &w)
{
    if (w.empty()) {
        return {};
    }
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring widen(const std::string &s)
{
    if (s.empty()) {
        return {};
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::wstring env(const wchar_t *name)
{
    wchar_t buf[MAX_PATH * 2] = {};
    const DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    return n > 0 && n < std::size(buf) ? std::wstring(buf, n) : std::wstring();
}

std::wstring expand(const std::wstring &s)
{
    wchar_t buf[MAX_PATH * 2] = {};
    const DWORD n = ExpandEnvironmentStringsW(s.c_str(), buf, static_cast<DWORD>(std::size(buf)));
    return n > 0 && n < std::size(buf) ? std::wstring(buf) : s;
}

std::wstring knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR p = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) {
        r = p;
    }
    CoTaskMemFree(p);
    return r;
}

std::wstring lowerW(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

// ---- icons -------------------------------------------------------------------------------------------------------
bool savePng(HBITMAP bmp, const std::wstring &path)
{
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        return false;
    }
    ComPtr<IWICBitmap> src;
    if (FAILED(wic->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapUseAlpha, &src))) {
        return false;
    }
    UINT w = 0, h = 0;
    src->GetSize(&w, &h);
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))
        || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) || FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache))
        || FAILED(enc->CreateNewFrame(&frame, &props)) || FAILED(frame->Initialize(props.Get())) || FAILED(frame->SetSize(w, h))) {
        return false;
    }
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&fmt);
    if (FAILED(frame->WriteSource(src.Get(), nullptr)) || FAILED(frame->Commit()) || FAILED(enc->Commit())) {
        return false;
    }
    return true;
}

/// Renders the shell icon of `item` (a .lnk, an exe or an AppsFolder item) to a PNG.
bool saveIconOf(IShellItem *item, const std::wstring &png)
{
    ComPtr<IShellItemImageFactory> f;
    if (!item || FAILED(item->QueryInterface(IID_PPV_ARGS(&f)))) {
        return false;
    }
    HBITMAP bmp = nullptr;
    if (FAILED(f->GetImage(SIZE{64, 64}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bmp)) || !bmp) {
        return false;
    }
    const bool ok = savePng(bmp, png);
    DeleteObject(bmp);
    return ok;
}

// ---- sources ----------------------------------------------------------------------------------------------------
struct Found {
    AppEntry app;
    std::wstring iconSource; ///< path for SHCreateItemFromParsingName ("" = use `item`)
    ComPtr<IShellItem> item;
};

void scanStartMenu(const std::wstring &root, std::vector<Found> &out)
{
    if (root.empty()) {
        return;
    }
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || lowerW(it->path().extension().wstring()) != L".lnk") {
            continue;
        }
        const std::wstring lnkPath = it->path().wstring();
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> pf;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) || FAILED(link.As(&pf))
            || FAILED(pf->Load(lnkPath.c_str(), STGM_READ))) {
            continue;
        }
        wchar_t path[MAX_PATH * 2] = {}, args[INFOTIPSIZE] = {}, wd[MAX_PATH * 2] = {}, desc[INFOTIPSIZE] = {};
        link->GetPath(path, MAX_PATH, nullptr, SLGP_RAWPATH);
        link->GetArguments(args, INFOTIPSIZE);
        link->GetWorkingDirectory(wd, MAX_PATH);
        link->GetDescription(desc, INFOTIPSIZE);
        const std::wstring target = expand(path);
        const std::wstring ext = lowerW(fs::path(target).extension().wstring());
        if (target.empty() || (ext != L".exe" && ext != L".bat" && ext != L".cmd") || !fs::exists(target, ec)) {
            continue; // advertised MSI shortcuts, URLs, documents...
        }
        Found f;
        f.app.kind = AppEntry::Kind::Exe;
        f.app.name = narrow(it->path().stem().wstring());
        f.app.comment = narrow(desc);
        f.app.target = narrow(target);
        f.app.arguments = narrow(expand(args));
        f.app.workingDir = narrow(expand(wd));
        f.iconSource = lnkPath;
        out.push_back(std::move(f));
    }
}

void scanAppsFolder(std::vector<Found> &out)
{
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> en;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))
        || FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en)))) {
        return;
    }
    for (;;) {
        ComPtr<IShellItem> item;
        ULONG got = 0;
        if (en->Next(1, &item, &got) != S_OK || got == 0) {
            break;
        }
        PWSTR name = nullptr, id = nullptr;
        item->GetDisplayName(SIGDN_NORMALDISPLAY, &name);
        item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id);
        if (name && id) {
            Found f;
            f.app.kind = AppEntry::Kind::Packaged;
            f.app.name = narrow(name);
            f.app.appId = narrow(id);
            f.item = item;
            out.push_back(std::move(f));
        }
        CoTaskMemFree(name);
        CoTaskMemFree(id);
    }
}

// ---- launch -----------------------------------------------------------------------------------------------------
int launch(const std::wstring &id)
{
    ComPtr<IApplicationActivationManager> mgr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&mgr)))) {
        DWORD pid = 0;
        if (SUCCEEDED(mgr->ActivateApplication(id.c_str(), nullptr, AO_NONE, &pid))) {
            return 0;
        }
    }
    // desktop apps listed in AppsFolder have no activatable AppUserModelID: let the shell open the item
    const std::wstring target = L"shell:AppsFolder\\" + id;
    const auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"explorer.exe", target.c_str(), nullptr, SW_SHOWNORMAL));
    return r > 32 ? 0 : 1;
}


// ---- command line -----------------------------------------------------------------------------------------------
struct Options {
    std::wstring launchId;
    std::wstring appsDir, iconsDir, menuDir, craftRoot;
    std::wstring rescanMinutes; ///< --rescan-interval, raw text
    bool noMenu = false, noPackaged = false, list = false, help = false, watch = false, noSycoca = false;
    std::string error;
};

Options parseArgs(int argc, wchar_t **argv)
{
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        auto value = [&](std::wstring &dst) {
            if (i + 1 >= argc) {
                o.error = "missing value for " + narrow(a);
                return;
            }
            dst = argv[++i];
        };
        if (a == L"--help" || a == L"-h") {
            o.help = true;
        } else if (a == L"--launch") {
            value(o.launchId);
        } else if (a == L"--apps-dir") {
            value(o.appsDir);
        } else if (a == L"--icons-dir") {
            value(o.iconsDir);
        } else if (a == L"--menu-dir") {
            value(o.menuDir);
        } else if (a == L"--craft-root") {
            value(o.craftRoot);
        } else if (a == L"--rescan-interval") {
            value(o.rescanMinutes);
        } else if (a == L"--watch") {
            o.watch = true;
        } else if (a == L"--no-sycoca") {
            o.noSycoca = true;
        } else if (a == L"--no-menu") {
            o.noMenu = true;
        } else if (a == L"--no-packaged") {
            o.noPackaged = true;
        } else if (a == L"--list") {
            o.list = true;
        } else {
            o.error = "unknown argument '" + narrow(a) + "'";
        }
        if (!o.error.empty()) {
            break;
        }
    }
    return o;
}

void help()
{
    std::printf("kfenetre-appsync [options]\n"
                "  --list               print what would be generated, write nothing\n"
                "  --apps-dir <dir>     .desktop output   (default %%LOCALAPPDATA%%\\applications)\n"
                "  --icons-dir <dir>    PNG icons         (default %%LOCALAPPDATA%%\\kfenetre\\icons)\n"
                "  --menu-dir <dir>     applications.menu (default %%LOCALAPPDATA%%\\menus)\n"
                "  --craft-root <dir>   runtime root whose bin\\data\\applications is added to the menu\n"
                "  --no-menu            do not write applications.menu\n"
                "  --no-packaged        skip shell:AppsFolder (Store/UWP) entries\n"
                "  --launch <id>        start a packaged app by AppUserModelID\n"
                "  --watch              keep running: rescan when the Start Menu or the installed packages change\n"
                "  --rescan-interval <minutes>\n"
                "                       with --watch: safety-net rescan every N minutes (default %d, 0 = events only;\n"
                "                       also settable with KFENETRE_APPSYNC_RESCAN_MINUTES)\n"
                "  --no-sycoca          with --watch: do not run kbuildsycoca6 after a change\n",
                kDefaultRescanMinutes);
}

// ---- one synchronisation pass -----------------------------------------------------------------------------------
struct Settings {
    fs::path exe, appsDir, iconsDir, menuDir, craftRoot;
    bool noMenu = false, noPackaged = false;
};

struct SyncResult {
    int entries = 0, startMenu = 0, packaged = 0, icons = 0;
    bool changed = false; ///< any .desktop / menu file was created, modified or removed
};

bool readFile(const fs::path &p, std::string &out)
{
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

/// Writes `content` unless the file already holds exactly that. Returns true when the file was (re)written.
bool writeIfChanged(const fs::path &p, const std::string &content)
{
    std::string existing;
    if (readFile(p, existing) && existing == content) {
        return false;
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << content;
    return true;
}

/// `refreshIcons`: re-render every icon; otherwise icons that already exist are kept (rendering is the slow part).
SyncResult sync(const Settings &s, bool refreshIcons)
{
    std::vector<Found> startMenu, packaged;
    scanStartMenu(knownFolder(FOLDERID_CommonPrograms), startMenu);
    scanStartMenu(knownFolder(FOLDERID_Programs), startMenu);
    if (!s.noPackaged) {
        scanAppsFolder(packaged);
    }

    // merge by name (Start Menu first), keeping the icon sources next to the surviving entries
    std::vector<AppEntry> a1, a2;
    for (const Found &f : startMenu) {
        a1.push_back(f.app);
    }
    for (const Found &f : packaged) {
        a2.push_back(f.app);
    }
    std::vector<AppEntry> apps = mergeUnique(a1, a2);
    std::map<std::string, const Found *> source;
    for (const Found &f : startMenu) {
        source.emplace(f.app.name + "\x01" + "e", &f);
    }
    for (const Found &f : packaged) {
        source.emplace(f.app.name + "\x01" + "p", &f);
    }

    std::error_code ec;
    fs::create_directories(s.appsDir, ec);
    fs::create_directories(s.iconsDir, ec);
    if (!s.noMenu) {
        fs::create_directories(s.menuDir, ec);
    }

    SyncResult r;
    std::set<std::string> usedSlugs;
    std::set<std::wstring> keep; // file names written in this pass
    for (AppEntry &app : apps) {
        std::string slug = slugify(app.name);
        for (int n = 2; !usedSlugs.insert(slug).second; ++n) {
            slug = slugify(app.name) + "-" + std::to_string(n);
        }
        app.kind == AppEntry::Kind::Exe ? ++r.startMenu : ++r.packaged;
        const auto sit = source.find(app.name + "\x01" + (app.kind == AppEntry::Kind::Exe ? "e" : "p"));
        if (sit != source.end()) {
            const Found &f = *sit->second;
            const fs::path png = s.iconsDir / (widen(slug) + L".png");
            if (!refreshIcons && fs::exists(png, ec)) {
                app.iconPath = narrow(png.wstring());
                ++r.icons;
            } else {
                ComPtr<IShellItem> item = f.item;
                if (!item && !f.iconSource.empty()) {
                    SHCreateItemFromParsingName(f.iconSource.c_str(), nullptr, IID_PPV_ARGS(&item));
                }
                if (saveIconOf(item.Get(), png.wstring())) {
                    app.iconPath = narrow(png.wstring());
                    ++r.icons;
                }
            }
        }
        const std::wstring fileName = L"kfenetre-" + widen(slug) + L".desktop";
        keep.insert(fileName);
        r.changed |= writeIfChanged(s.appsDir / fileName, buildDesktopEntry(app, narrow(s.exe.wstring())));
        ++r.entries;
    }

    for (const auto &e : fs::directory_iterator(s.appsDir, ec)) { // drop what an earlier pass generated and is gone now
        const std::wstring n = e.path().filename().wstring();
        if (n.rfind(L"kfenetre-", 0) == 0 && lowerW(e.path().extension().wstring()) == L".desktop" && !keep.count(n)) {
            fs::remove(e.path(), ec);
            r.changed = true;
        }
    }

    if (!s.noMenu) {
        r.changed |= writeIfChanged(s.menuDir / L"applications.menu",
                                    buildApplicationsMenu(narrow(s.appsDir.wstring()), narrow((s.craftRoot / L"bin" / L"data" / L"applications").wstring())));
    }
    return r;
}

void listApps(const Settings &s)
{
    std::vector<Found> startMenu, packaged;
    scanStartMenu(knownFolder(FOLDERID_CommonPrograms), startMenu);
    scanStartMenu(knownFolder(FOLDERID_Programs), startMenu);
    if (!s.noPackaged) {
        scanAppsFolder(packaged);
    }
    std::vector<AppEntry> a1, a2;
    for (const Found &f : startMenu) {
        a1.push_back(f.app);
    }
    for (const Found &f : packaged) {
        a2.push_back(f.app);
    }
    int nExe = 0, nPackaged = 0;
    for (const AppEntry &app : mergeUnique(a1, a2)) {
        app.kind == AppEntry::Kind::Exe ? ++nExe : ++nPackaged;
        std::printf("%-9s %-40s %s\n", app.kind == AppEntry::Kind::Exe ? "startmenu" : "packaged", app.name.c_str(),
                    (app.kind == AppEntry::Kind::Exe ? app.target : app.appId).c_str());
    }
    std::printf("\n%d entries (%d Start Menu, %d packaged)\n", nExe + nPackaged, nExe, nPackaged);
}

// ---- watch mode -------------------------------------------------------------------------------------------------
HANDLE g_stop = nullptr;

BOOL WINAPI onConsoleEvent(DWORD)
{
    if (g_stop) {
        SetEvent(g_stop);
    }
    return TRUE;
}

std::int64_t nowMs()
{
    return static_cast<std::int64_t>(GetTickCount64());
}

void logLine(const char *fmt, const std::string &arg = {})
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::printf("%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    std::printf(fmt, arg.c_str());
    std::printf("\n");
    std::fflush(stdout);
}

/// Change notification for one directory tree. Any event (including a buffer overflow) just means "rescan".
struct DirWatch {
    HANDLE dir = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    OVERLAPPED ov{};
    std::vector<char> buffer = std::vector<char>(64 * 1024);

    bool open(const std::wstring &path)
    {
        dir = CreateFileW(path.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                          FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        return dir != INVALID_HANDLE_VALUE && event && arm();
    }
    bool arm()
    {
        ResetEvent(event);
        ov = OVERLAPPED{};
        ov.hEvent = event;
        return ReadDirectoryChangesW(dir, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE,
                                     FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION,
                                     nullptr, &ov, nullptr)
            != 0;
    }
    /// Collects the finished request and starts the next one. False if the watch cannot continue.
    bool rearm()
    {
        DWORD n = 0;
        GetOverlappedResult(dir, &ov, &n, FALSE); // n == 0 is an overflow: also just a rescan trigger
        return arm();
    }
    ~DirWatch()
    {
        if (dir != INVALID_HANDLE_VALUE) {
            CancelIo(dir);
            CloseHandle(dir);
        }
        if (event) {
            CloseHandle(event);
        }
    }
};

/// Change notification for a registry subtree (the Store/MSIX package repository).
struct RegWatch {
    HKEY key = nullptr;
    HANDLE event = nullptr;

    bool open(HKEY root, const wchar_t *subKey)
    {
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        return event && RegOpenKeyExW(root, subKey, 0, KEY_NOTIFY, &key) == ERROR_SUCCESS && arm();
    }
    bool arm()
    {
        return RegNotifyChangeKeyValue(key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, event, TRUE) == ERROR_SUCCESS;
    }
    ~RegWatch()
    {
        if (key) {
            RegCloseKey(key);
        }
        if (event) {
            CloseHandle(event);
        }
    }
};

/// Refreshes the KService cache so a running Kickoff sees the change (best effort).
void runSycoca(const fs::path &craftRoot)
{
    const fs::path tool = craftRoot / L"bin" / L"kbuildsycoca6.exe";
    std::error_code ec;
    if (!fs::exists(tool, ec)) {
        logLine("kbuildsycoca6 not found at %s, skipping", narrow(tool.wstring()));
        return;
    }
    std::wstring cmd = L"\"" + tool.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        logLine("could not start kbuildsycoca6 (error %s)", std::to_string(GetLastError()));
        return;
    }
    if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        logLine("kbuildsycoca6 timed out%s");
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

int watch(const Settings &s, int rescanMinutes, bool noSycoca)
{
    // one watcher per output directory
    const std::wstring mutexName = L"Local\\KFenetreAppSyncWatch-" + std::to_wstring(std::hash<std::wstring>{}(lowerW(s.appsDir.wstring())));
    HANDLE mutex = CreateMutexW(nullptr, TRUE, mutexName.c_str());
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        std::fprintf(stderr, "kfenetre-appsync --watch is already running for this applications directory\n");
        return 0;
    }

    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(onConsoleEvent, TRUE);

    std::vector<std::unique_ptr<DirWatch>> dirs;
    for (const std::wstring &root : {knownFolder(FOLDERID_CommonPrograms), knownFolder(FOLDERID_Programs)}) {
        auto w = std::make_unique<DirWatch>();
        if (!root.empty() && w->open(root)) {
            logLine("watching %s", narrow(root));
            dirs.push_back(std::move(w));
        } else if (!root.empty()) {
            logLine("cannot watch %s (rescan timer only)", narrow(root));
        }
    }
    std::vector<std::unique_ptr<RegWatch>> regs;
    if (!s.noPackaged) {
        static const wchar_t *repo = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages";
        for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
            auto w = std::make_unique<RegWatch>();
            if (w->open(root, repo)) {
                regs.push_back(std::move(w));
            }
        }
        logLine("watching the package repository (%s key(s))", std::to_string(regs.size()));
    }

    WatchScheduler sched(2000, 30000, static_cast<std::int64_t>(rescanMinutes) * 60 * 1000);
    bool first = true;
    auto pass = [&]() {
        const SyncResult r = sync(s, first);
        sched.markScanned(nowMs());
        logLine(r.changed ? "changed: %s" : "unchanged: %s",
                std::to_string(r.entries) + " entries (" + std::to_string(r.startMenu) + " Start Menu, " + std::to_string(r.packaged) + " packaged)");
        if (r.changed && !first) {
            if (!noSycoca) {
                runSycoca(s.craftRoot);
            }
            // the shell's AppsFolder lags behind the Start Menu (a deleted shortcut can linger there for a few
            // seconds), so look once more after a change; the follow-up pass stops the chain when nothing differs
            sched.notifyChange(nowMs());
        }
        first = false;
    };
    pass();

    for (;;) {
        std::vector<HANDLE> handles{g_stop};
        for (auto &d : dirs) {
            handles.push_back(d->event);
        }
        for (auto &r : regs) {
            handles.push_back(r->event);
        }
        const std::int64_t wait = sched.msUntilDue(nowMs());
        const DWORD n = static_cast<DWORD>(handles.size());
        const DWORD rc = MsgWaitForMultipleObjects(n, handles.data(), FALSE, wait < 0 ? INFINITE : static_cast<DWORD>(wait), QS_ALLINPUT);
        if (rc == WAIT_OBJECT_0) {
            break; // stop requested
        }
        if (rc == WAIT_OBJECT_0 + n) { // window messages (COM apartment housekeeping)
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                DispatchMessageW(&msg);
            }
            continue;
        }
        if (rc > WAIT_OBJECT_0 && rc < WAIT_OBJECT_0 + n) {
            const size_t idx = rc - WAIT_OBJECT_0 - 1;
            if (idx < dirs.size()) {
                if (!dirs[idx]->rearm()) {
                    logLine("directory watch lost, relying on the rescan timer%s");
                    dirs.erase(dirs.begin() + static_cast<std::ptrdiff_t>(idx));
                }
            } else {
                const size_t r = idx - dirs.size();
                if (!regs[r]->arm()) {
                    regs.erase(regs.begin() + static_cast<std::ptrdiff_t>(r));
                }
            }
            sched.notifyChange(nowMs());
        } else if (rc == WAIT_FAILED) {
            logLine("wait failed (error %s), stopping", std::to_string(GetLastError()));
            return 1;
        }
        if (sched.due(nowMs())) {
            pass();
        }
    }
    logLine("stopped%s");
    CloseHandle(g_stop);
    CloseHandle(mutex);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    const Options o = parseArgs(argc, argv);
    if (!o.error.empty()) {
        std::fprintf(stderr, "kfenetre-appsync: %s\n\n", o.error.c_str());
        help();
        return 2;
    }
    if (o.help) {
        help();
        return 0;
    }

    // rescan interval: flag, else environment, else default
    int rescan = kDefaultRescanMinutes;
    if (!o.rescanMinutes.empty()) {
        if (!parseRescanMinutes(narrow(o.rescanMinutes), rescan)) {
            std::fprintf(stderr, "kfenetre-appsync: --rescan-interval expects a number of minutes (0 = off), got '%s'\n", narrow(o.rescanMinutes).c_str());
            return 2;
        }
    } else if (const std::wstring e = env(L"KFENETRE_APPSYNC_RESCAN_MINUTES"); !e.empty()) {
        if (!parseRescanMinutes(narrow(e), rescan)) {
            std::fprintf(stderr, "kfenetre-appsync: ignoring invalid KFENETRE_APPSYNC_RESCAN_MINUTES='%s'\n", narrow(e).c_str());
            rescan = kDefaultRescanMinutes;
        }
    }

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        std::fprintf(stderr, "COM initialisation failed\n");
        return 1;
    }
    struct CoGuard {
        ~CoGuard()
        {
            CoUninitialize();
        }
    } guard;

    if (!o.launchId.empty()) {
        return launch(o.launchId);
    }

    wchar_t exeBuf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    Settings s;
    s.exe = exeBuf;
    const std::wstring local = env(L"LOCALAPPDATA");
    s.appsDir = !o.appsDir.empty() ? fs::path(o.appsDir) : fs::path(local) / L"applications";
    s.iconsDir = !o.iconsDir.empty() ? fs::path(o.iconsDir) : fs::path(local) / L"kfenetre" / L"icons";
    s.menuDir = !o.menuDir.empty() ? fs::path(o.menuDir) : fs::path(local) / L"menus";
    s.craftRoot = !o.craftRoot.empty() ? fs::path(o.craftRoot) : fs::path(env(L"CRAFTROOT"));
    if (s.craftRoot.empty()) {
        s.craftRoot = lowerW(s.exe.parent_path().filename().wstring()) == L"bin" ? s.exe.parent_path().parent_path() : fs::path(L"C:\\CraftRoot");
    }
    s.noMenu = o.noMenu;
    s.noPackaged = o.noPackaged;

    if (o.list) {
        listApps(s);
        return 0;
    }
    if (o.watch) {
        return watch(s, rescan, o.noSycoca);
    }
    const SyncResult r = sync(s, true);
    std::printf("Generated %d application entries (%d Start Menu, %d packaged, %d icons) in %s\n", r.entries, r.startMenu, r.packaged, r.icons,
                narrow(s.appsDir.wstring()).c_str());
    return 0;
}
