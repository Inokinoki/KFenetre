// SPDX-License-Identifier: GPL-2.0-or-later
#include "taskbar.h"

#ifdef _WIN32

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <initializer_list>

namespace kfenetre::explorer
{
namespace
{
constexpr wchar_t kOwnTrayTitle[] = L"KFenetreTray";

template<typename F>
void eachExplorerTaskbar(F &&f)
{
    for (const wchar_t *cls : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
        HWND h = nullptr;
        while ((h = FindWindowExW(nullptr, h, cls, nullptr)) != nullptr) {
            wchar_t title[64] = {};
            GetWindowTextW(h, title, 64);
            if (wcscmp(title, kOwnTrayTitle) != 0) {
                f(h);
            }
        }
    }
}

HWND primaryExplorerTaskbar()
{
    HWND found = nullptr;
    eachExplorerTaskbar([&](HWND h) {
        wchar_t cls[32] = {};
        GetClassNameW(h, cls, 32);
        if (!found && wcscmp(cls, L"Shell_TrayWnd") == 0) {
            found = h;
        }
    });
    return found;
}

unsigned appBarState()
{
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    return static_cast<unsigned>(SHAppBarMessage(ABM_GETSTATE, &abd));
}

void setAppBarState(unsigned state)
{
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = primaryExplorerTaskbar();
    abd.lParam = static_cast<LPARAM>(state);
    SHAppBarMessage(ABM_SETSTATE, &abd);
}
} // namespace

void TaskbarHider::applyAppBarState(unsigned state)
{
    setAppBarState(state);
}

void TaskbarHider::hide()
{
    if (!m_hidden) {
        m_originalState = appBarState(); // bit0 = auto-hide, bit1 = always-on-top
        m_hidden = true;
    }
    setAppBarState(m_originalState | ABS_AUTOHIDE);
    tick();
}

void TaskbarHider::tick()
{
    if (!m_hidden) {
        return;
    }
    eachExplorerTaskbar([](HWND h) {
        if (IsWindowVisible(h)) {
            ShowWindow(h, SW_HIDE);
        }
    });
}

void TaskbarHider::restore()
{
    if (m_hidden) {
        forceRestore();
    }
}

void TaskbarHider::forceRestore()
{
    if (m_hidden) {
        setAppBarState(m_originalState);
    }
    eachExplorerTaskbar([](HWND h) {
        ShowWindow(h, SW_SHOWNA);
    });
    m_hidden = false;
}

bool explorerRunning()
{
    return primaryExplorerTaskbar() != nullptr;
}

bool ensureExplorerRunning()
{
    if (explorerRunning()) {
        return true;
    }
    wchar_t cmd[] = L"explorer.exe";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    for (int i = 0; i < 100; ++i) { // up to ~10 s for the taskbar window to appear
        if (explorerRunning()) {
            return true;
        }
        Sleep(100);
    }
    return explorerRunning();
}

} // namespace kfenetre::explorer

#endif
