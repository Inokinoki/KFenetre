// SPDX-License-Identifier: GPL-2.0-or-later
// Clock-only AppBar panel: exercises SHAppBarMessage placement (M2 acceptance).
// Usage: kfenetre-appbar-demo [seconds]   (default 20; Esc also quits)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>

namespace
{
constexpr UINT kCallback = WM_APP + 1;
constexpr UINT kRegister = WM_APP + 2;
constexpr UINT_PTR kClockTimer = 1;
constexpr UINT_PTR kQuitTimer = 2;
constexpr int kBaseHeight = 32;

bool g_registered = false;

void place(HWND hwnd)
{
    const UINT dpi = GetDpiForWindow(hwnd);
    const int height = MulDiv(kBaseHeight, static_cast<int>(dpi), 96);

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd;
    abd.uEdge = ABE_TOP;
    abd.rc = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.bottom = abd.rc.top + height;
    SHAppBarMessage(ABM_SETPOS, &abd);
    MoveWindow(hwnd, abd.rc.left, abd.rc.top, abd.rc.right - abd.rc.left, abd.rc.bottom - abd.rc.top, TRUE);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        abd.hWnd = hwnd;
        abd.uCallbackMessage = kCallback;
        abd.uCallbackMessage = kCallback;
        PostMessageW(hwnd, kRegister, 0, 0);
        SetTimer(hwnd, kClockTimer, 1000, nullptr);
        return 0;
    }
    case kRegister: {
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        abd.hWnd = hwnd;
        abd.uCallbackMessage = kCallback;
        g_registered = SHAppBarMessage(ABM_NEW, &abd) != 0;
        if (g_registered) {
            place(hwnd);
        }
        return 0;
    }
    case kCallback:
        if (wp == ABN_POSCHANGED) {
            place(hwnd);
        }
        return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
        place(hwnd);
        return 0;
    case WM_TIMER:
        if (wp == kQuitTimer) {
            DestroyWindow(hwnd);
        } else {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(0x23, 0x26, 0x29));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t text[64];
        swprintf(text, 64, L"KFenetre   %02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0xEF, 0xF0, 0xF1));
        DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY: {
        // Always release the reserved work area, even on error paths.
        if (g_registered) {
            APPBARDATA abd{};
            abd.cbSize = sizeof(abd);
            abd.hWnd = hwnd;
            SHAppBarMessage(ABM_REMOVE, &abd);
            g_registered = false;
        }
        PostQuitMessage(0);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int seconds = 20;
    if (cmdLine && *cmdLine) {
        seconds = _wtoi(cmdLine);
        if (seconds <= 0) {
            seconds = 20;
        }
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"KFenetreAppBarDemo";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"KFenetre panel", WS_POPUP | WS_VISIBLE,
                                0, 0, 100, kBaseHeight, nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        return 1;
    }
    SetTimer(hwnd, kQuitTimer, static_cast<UINT>(seconds) * 1000U, nullptr);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
