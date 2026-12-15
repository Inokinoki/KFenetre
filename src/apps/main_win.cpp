// SPDX-License-Identifier: GPL-2.0-or-later
//
// kfenetre-appsync: turns the Windows application list into freedesktop .desktop entries so that KService,
// kickoff and KRunner have something to show.
//   sources:  Start Menu shortcuts (all users + current user)  and  shell:AppsFolder (Store/UWP apps and the rest)
//   output:   <apps-dir>\kfenetre-<slug>.desktop, <icons-dir>\<slug>.png, <menu-dir>\applications.menu
//   launch:   kfenetre-appsync --launch <AppUserModelID>   (used by the Exec= line of packaged apps)
#include "appsync_core.h"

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
#include <filesystem>
#include <fstream>
#include <map>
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
    bool noMenu = false, noPackaged = false, list = false, help = false;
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
                "  --launch <id>        start a packaged app by AppUserModelID\n");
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
    const fs::path exe = exeBuf;
    const std::wstring local = env(L"LOCALAPPDATA");
    const fs::path appsDir = !o.appsDir.empty() ? fs::path(o.appsDir) : fs::path(local) / L"applications";
    const fs::path iconsDir = !o.iconsDir.empty() ? fs::path(o.iconsDir) : fs::path(local) / L"kfenetre" / L"icons";
    const fs::path menuDir = !o.menuDir.empty() ? fs::path(o.menuDir) : fs::path(local) / L"menus";

    std::vector<Found> startMenu, packaged;
    scanStartMenu(knownFolder(FOLDERID_CommonPrograms), startMenu);
    scanStartMenu(knownFolder(FOLDERID_Programs), startMenu);
    if (!o.noPackaged) {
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

    if (!o.list) {
        std::error_code ec;
        fs::create_directories(appsDir, ec);
        fs::create_directories(iconsDir, ec);
        if (!o.noMenu) {
            fs::create_directories(menuDir, ec);
        }
        for (const auto &e : fs::directory_iterator(appsDir, ec)) { // idempotent: drop what an earlier run generated
            const std::wstring n = e.path().filename().wstring();
            if (n.rfind(L"kfenetre-", 0) == 0 && lowerW(e.path().extension().wstring()) == L".desktop") {
                fs::remove(e.path(), ec);
            }
        }
    }

    std::set<std::string> usedSlugs;
    int written = 0, withIcon = 0, nExe = 0, nPackaged = 0;
    for (AppEntry &app : apps) {
        std::string slug = slugify(app.name);
        for (int n = 2; !usedSlugs.insert(slug).second; ++n) {
            slug = slugify(app.name) + "-" + std::to_string(n);
        }
        app.kind == AppEntry::Kind::Exe ? ++nExe : ++nPackaged;
        if (o.list) {
            std::printf("%-9s %-40s %s\n", app.kind == AppEntry::Kind::Exe ? "startmenu" : "packaged", app.name.c_str(),
                        (app.kind == AppEntry::Kind::Exe ? app.target : app.appId).c_str());
            continue;
        }
        const auto sit = source.find(app.name + "\x01" + (app.kind == AppEntry::Kind::Exe ? "e" : "p"));
        if (sit != source.end()) {
            const Found &f = *sit->second;
            const fs::path png = iconsDir / (widen(slug) + L".png");
            ComPtr<IShellItem> item = f.item;
            if (!item && !f.iconSource.empty()) {
                SHCreateItemFromParsingName(f.iconSource.c_str(), nullptr, IID_PPV_ARGS(&item));
            }
            if (saveIconOf(item.Get(), png.wstring())) {
                app.iconPath = narrow(png.wstring());
                ++withIcon;
            }
        }
        std::ofstream out(appsDir / (L"kfenetre-" + widen(slug) + L".desktop"), std::ios::binary | std::ios::trunc);
        out << buildDesktopEntry(app, narrow(exe.wstring()));
        ++written;
    }

    if (o.list) {
        std::printf("\n%d entries (%d Start Menu, %d packaged)\n", nExe + nPackaged, nExe, nPackaged);
        return 0;
    }

    if (!o.noMenu) {
        fs::path craft = !o.craftRoot.empty() ? fs::path(o.craftRoot) : fs::path(env(L"CRAFTROOT"));
        if (craft.empty()) {
            craft = lowerW(exe.parent_path().filename().wstring()) == L"bin" ? exe.parent_path().parent_path() : fs::path(L"C:\\CraftRoot");
        }
        std::ofstream menu(menuDir / L"applications.menu", std::ios::binary | std::ios::trunc);
        menu << buildApplicationsMenu(narrow(appsDir.wstring()), narrow((craft / L"bin" / L"data" / L"applications").wstring()));
    }
    std::printf("Generated %d application entries (%d Start Menu, %d packaged, %d icons) in %s\n", written, nExe, nPackaged, withIcon,
                narrow(appsDir.wstring()).c_str());
    return 0;
}
