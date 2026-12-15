// SPDX-License-Identifier: GPL-2.0-or-later
//
// kfenetre-session: starts the Plasma shell, restarts it when it crashes, and gets Explorer back when
// things go wrong. Plain Win32 (no Qt) so it keeps working when everything else is broken.
//
//   - launcher:   cmd /c launch-plasmashell.cmd, inside a job object (so tray, global-shortcut host and the
//                 shell die together)
//   - watchdog:   exit code != 0 counts as a crash (WatchdogPolicy); too many crashes => Explorer fallback
//   - hide mode:  Explorer's taskbar is hidden/auto-hidden while Plasma runs, restored afterwards
//   - recovery:   Ctrl+Alt+Shift+E (RegisterHotKey, works even if Plasma is frozen) or the flag file
//                 %LOCALAPPDATA%\kfenetre\restore-explorer.flag => stop Plasma, restore Explorer, exit
#include "sessionoptions.h"
#include "taskbar.h"
#include "watchdogpolicy.h"

#include <windows.h>
#include <shellapi.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>

namespace
{
using kfenetre::SessionOptions;
using kfenetre::WatchdogPolicy;

constexpr int kHotkeyId = 1;
FILE *g_log = nullptr;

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

std::wstring envVar(const wchar_t *name)
{
    wchar_t buf[MAX_PATH * 2] = {};
    const DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    return n > 0 && n < std::size(buf) ? std::wstring(buf, n) : std::wstring();
}

bool fileExists(const std::wstring &p)
{
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring dirOf(const std::wstring &p)
{
    const auto i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? std::wstring() : p.substr(0, i);
}

void logf(const char *fmt, ...)
{
    if (!g_log) {
        return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "%04d-%02d-%02dT%02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

std::wstring stateDir()
{
    std::wstring d = envVar(L"LOCALAPPDATA") + L"\\kfenetre";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

/// <exe>\..\..\tools\launch-plasmashell.cmd (packaged), <exe>\launch-plasmashell.cmd, or the repo's tools\ dir.
std::wstring findLauncher(const SessionOptions &o)
{
    if (!o.launcher.empty()) {
        return widen(o.launcher);
    }
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::wstring dir = dirOf(exe);
    for (const wchar_t *rel : {L"\\..\\..\\tools\\launch-plasmashell.cmd", L"\\launch-plasmashell.cmd", L"\\..\\tools\\launch-plasmashell.cmd"}) {
        const std::wstring p = dir + rel;
        if (fileExists(p)) {
            return p;
        }
    }
    return {};
}

struct Shell {
    HANDLE job = nullptr;
    HANDLE process = nullptr;

    bool start(const std::wstring &launcher)
    {
        job = CreateJobObjectW(nullptr, nullptr);
        std::wstring cmd = L"cmd.exe /c \"\"" + launcher + L"\"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_BREAKAWAY_FROM_JOB, nullptr,
                            dirOf(launcher).c_str(), &si, &pi)) {
            // some parents forbid breakaway: retry without
            if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, dirOf(launcher).c_str(), &si, &pi)) {
                logf("CreateProcess failed (%lu): %s", GetLastError(), narrow(cmd).c_str());
                return false;
            }
        }
        if (job) {
            AssignProcessToJobObject(job, pi.hProcess);
        }
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        process = pi.hProcess;
        logf("started shell launcher pid %lu", pi.dwProcessId);
        return true;
    }

    /// Kills the launcher, plasmashell, tray and global-shortcut host (everything in the job).
    void killAll()
    {
        if (job) {
            TerminateJobObject(job, 1);
            CloseHandle(job);
            job = nullptr;
        }
        if (process) {
            CloseHandle(process);
            process = nullptr;
        }
    }
};

bool restoreRequested(const std::wstring &flag)
{
    return fileExists(flag);
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    LPWSTR *argvW = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    for (int i = 1; argvW && i < argc; ++i) {
        args.push_back(narrow(argvW[i]));
    }
    if (argvW) {
        LocalFree(argvW);
    }

    const std::wstring state = stateDir();
    const std::wstring logPath = state + L"\\session.log";
    if (_wfopen_s(&g_log, logPath.c_str(), L"a") != 0) {
        g_log = nullptr;
    }

    const SessionOptions opts = SessionOptions::parse(args);
    if (opts.help || !opts.error.empty()) {
        const std::wstring msg = opts.error.empty() ? L"kfenetre-session [--mode companion|hide] [--launcher <launch-plasmashell.cmd>] "
                                                      L"[--max-crashes N] [--window SECONDS]\n\nRecovery hotkey: Ctrl+Alt+Shift+E"
                                                    : widen(opts.error);
        MessageBoxW(nullptr, msg.c_str(), L"kfenetre-session", opts.error.empty() ? MB_OK : MB_OK | MB_ICONERROR);
        return opts.error.empty() ? 0 : 2;
    }

    const std::wstring launcher = findLauncher(opts);
    if (launcher.empty() || !fileExists(launcher)) {
        logf("launch-plasmashell.cmd not found");
        MessageBoxW(nullptr, L"launch-plasmashell.cmd not found. Pass --launcher <path>.", L"kfenetre-session", MB_OK | MB_ICONERROR);
        return 3;
    }

    const bool hide = opts.mode == SessionOptions::Mode::Hide;
    SetEnvironmentVariableW(L"KFENETRE_MODE", hide ? L"replace" : L"companion");
    const std::wstring flag = state + L"\\restore-explorer.flag";
    DeleteFileW(flag.c_str());

    // The recovery hotkey must work no matter what the shell is doing.
    const bool hotkey = RegisterHotKey(nullptr, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'E') != 0;
    logf("session start (%s mode), hotkey %s, launcher %s", hide ? "hide" : "companion", hotkey ? "Ctrl+Alt+Shift+E" : "UNAVAILABLE",
         narrow(launcher).c_str());

    kfenetre::explorer::TaskbarHider hider;
    const std::wstring stateFile = state + L"\\taskbar-state.txt"; // lets kfenetre-ctl restore the right AppBar state
    if (hide) {
        hider.hide();
        if (FILE *f = nullptr; _wfopen_s(&f, stateFile.c_str(), L"w") == 0 && f) {
            std::fprintf(f, "%u\n", hider.originalState());
            std::fclose(f);
        }
    }

    WatchdogPolicy policy(opts.maxCrashes, std::chrono::seconds(opts.windowSeconds));
    Shell shell;
    int exitCode = 0;
    bool stop = false;
    const char *reason = "shell exited";
    bool emergency = false; // hotkey, restore flag, crash loop: show Explorer's taskbar no matter what

    while (!stop) {
        if (!shell.start(launcher)) {
            reason = "could not start the shell";
            exitCode = 4;
            break;
        }
        const auto startedAt = std::chrono::steady_clock::now();
        DWORD code = 0;
        for (;;) {
            const DWORD w = MsgWaitForMultipleObjects(1, &shell.process, FALSE, 500, QS_ALLINPUT);
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                if (m.message == WM_HOTKEY && m.wParam == kHotkeyId) {
                    logf("recovery hotkey pressed");
                    reason = "recovery hotkey";
                    stop = true;
                    emergency = true;
                }
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            if (restoreRequested(flag)) {
                logf("restore flag found");
                reason = "restore flag";
                stop = true;
                emergency = true;
            }
            if (stop) {
                break;
            }
            if (w == WAIT_OBJECT_0) {
                GetExitCodeProcess(shell.process, &code);
                break;
            }
            hider.tick();
        }
        if (stop) {
            shell.killAll();
            break;
        }
        shell.killAll(); // clean up tray / global-shortcut host left behind by the launcher
        const auto upMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startedAt).count();
        logf("shell exited with code 0x%lX after %lld ms", code, static_cast<long long>(upMs));
        if (code == 0) {
            reason = "shell quit normally";
            break; // the user closed Plasma on purpose
        }
        if (policy.onCrash(std::chrono::steady_clock::now()) == WatchdogPolicy::Action::FallbackToExplorer) {
            logf("%zu crashes within %d s: falling back to Explorer", opts.maxCrashes, opts.windowSeconds);
            reason = "crash loop";
            exitCode = 5;
            emergency = true;
            break;
        }
        logf("restarting the shell after a crash");
        Sleep(1000);
    }

    logf("ending session: %s", reason);
    if (emergency) {
        hider.forceRestore();
    } else {
        hider.restore();
    }
    const bool explorerOk = kfenetre::explorer::ensureExplorerRunning();
    logf("explorer %s", explorerOk ? "running" : "NOT running");
    DeleteFileW(flag.c_str());
    DeleteFileW(stateFile.c_str());
    if (hotkey) {
        UnregisterHotKey(nullptr, kHotkeyId);
    }
    if (g_log) {
        std::fclose(g_log);
    }
    return exitCode;
}
