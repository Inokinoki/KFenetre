// SPDX-License-Identifier: LGPL-2.0-or-later
// kfenetre-globalaccel: host for KDE's global shortcut daemon (KGlobalAccelD) on Windows.
// KDE normally gets key events from KWin or the X server; here a WH_KEYBOARD_LL hook feeds them in and
// swallows a key only when a registered shortcut consumed it.

#include "metakey.h"

#include <kglobalacceld.h>

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QSet>

#include <atomic>

#include <windows.h>
#undef interface // objbase.h: clashes with QDBusConnection::interface()

namespace
{
KGlobalAccelD *g_daemon = nullptr;
HHOOK g_hook = nullptr;
bool g_acceptInjected = false; // KFENETRE_ACCEPT_INJECTED=1: lets automated tests drive shortcuts
QSet<DWORD> g_swallowed; // keys whose press was consumed: also swallow their release
kfenetre::MetaKeyTracker g_meta; // "Windows key tapped alone" -> shortcut "Meta" (the launcher)
std::atomic<bool> g_shellUp{false}; // org.kde.plasmashell is on the session bus

/// Presses and releases an unassigned key. Windows opens the Start menu when Win is released and nothing else was
/// pressed meanwhile; this makes the tap look like a combination so the Start menu stays closed.
void cancelStartMenu()
{
    INPUT in[2] = {};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = 0xFF;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

int qtKeyFromVk(DWORD vk)
{
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return int(vk); // Qt::Key_A.. / Key_0.. share ASCII codes
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return Qt::Key_F1 + int(vk - VK_F1);
    }
    switch (vk) {
    case VK_SPACE: return Qt::Key_Space;
    case VK_RETURN: return Qt::Key_Return;
    case VK_ESCAPE: return Qt::Key_Escape;
    case VK_TAB: return Qt::Key_Tab;
    case VK_BACK: return Qt::Key_Backspace;
    case VK_DELETE: return Qt::Key_Delete;
    case VK_INSERT: return Qt::Key_Insert;
    case VK_HOME: return Qt::Key_Home;
    case VK_END: return Qt::Key_End;
    case VK_PRIOR: return Qt::Key_PageUp;
    case VK_NEXT: return Qt::Key_PageDown;
    case VK_LEFT: return Qt::Key_Left;
    case VK_RIGHT: return Qt::Key_Right;
    case VK_UP: return Qt::Key_Up;
    case VK_DOWN: return Qt::Key_Down;
    case VK_SNAPSHOT: return Qt::Key_Print;
    case VK_PAUSE: return Qt::Key_Pause;
    case VK_VOLUME_MUTE: return Qt::Key_VolumeMute;
    case VK_VOLUME_DOWN: return Qt::Key_VolumeDown;
    case VK_VOLUME_UP: return Qt::Key_VolumeUp;
    case VK_MEDIA_PLAY_PAUSE: return Qt::Key_MediaTogglePlayPause;
    case VK_MEDIA_NEXT_TRACK: return Qt::Key_MediaNext;
    case VK_MEDIA_PREV_TRACK: return Qt::Key_MediaPrevious;
    case VK_OEM_1: return Qt::Key_Semicolon;
    case VK_OEM_PLUS: return Qt::Key_Equal;
    case VK_OEM_COMMA: return Qt::Key_Comma;
    case VK_OEM_MINUS: return Qt::Key_Minus;
    case VK_OEM_PERIOD: return Qt::Key_Period;
    case VK_OEM_2: return Qt::Key_Slash;
    case VK_OEM_3: return Qt::Key_QuoteLeft;
    case VK_OEM_4: return Qt::Key_BracketLeft;
    case VK_OEM_5: return Qt::Key_Backslash;
    case VK_OEM_6: return Qt::Key_BracketRight;
    case VK_OEM_7: return Qt::Key_Apostrophe;
    default: return 0;
    }
}

int modifiersNow()
{
    int mods = 0;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) {
        mods |= Qt::ShiftModifier;
    }
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) {
        mods |= Qt::ControlModifier;
    }
    if (GetAsyncKeyState(VK_MENU) & 0x8000) {
        mods |= Qt::AltModifier;
    }
    if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) {
        mods |= Qt::MetaModifier;
    }
    return mods;
}

LRESULT CALLBACK keyboardProc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && g_daemon) {
        const auto *kb = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lp);
        if ((kb->flags & LLKHF_INJECTED) && !g_acceptInjected) {
            return CallNextHookEx(g_hook, code, wp, lp); // never react to synthetic input (including our own)
        }
        const bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
        const bool up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        const DWORD vk = kb->vkCode;

        const bool isLeftWin = vk == VK_LWIN, isRightWin = vk == VK_RWIN;
        const auto metaKey = isLeftWin ? kfenetre::MetaKeyTracker::Key::LeftMeta
            : isRightWin               ? kfenetre::MetaKeyTracker::Key::RightMeta
                                       : kfenetre::MetaKeyTracker::Key::Other;
        if ((down || up) && g_meta.onKey(metaKey, down) == kfenetre::MetaKeyTracker::Action::Tap && g_shellUp) {
            // Win tapped on its own: open Plasma's launcher (what KWin's modifier-only "Meta" shortcut does) and
            // keep the Windows Start menu closed. Only while plasmashell is on the bus: without it Win must keep
            // opening Start.
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"),
                                                                                   QStringLiteral("/PlasmaShell"),
                                                                                   QStringLiteral("org.kde.PlasmaShell"),
                                                                                   QStringLiteral("activateLauncherMenu")));
            qInfo() << "kfenetre-globalaccel: Win tap -> activateLauncherMenu";
            cancelStartMenu();
        }
        if (isLeftWin || isRightWin) {
            return CallNextHookEx(g_hook, code, wp, lp); // the Win key itself always reaches Windows
        }

        if (up && g_swallowed.remove(vk)) {
            g_daemon->keyEvent(qtKeyFromVk(vk), ShortcutKeyState::Released);
            return 1;
        }
        const int key = qtKeyFromVk(vk);
        if (key && (down || up)) {
            const int combined = key | modifiersNow();
            if (down) {
                if (g_daemon->keyEvent(combined, ShortcutKeyState::Pressed)) {
                    g_swallowed.insert(vk);
                    qInfo() << "kfenetre-globalaccel: consumed key" << Qt::hex << combined;
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName(QStringLiteral("kglobalaccel"));

    KGlobalAccelD daemon;
    if (!daemon.init()) {
        qCritical() << "kfenetre-globalaccel: could not register org.kde.kglobalaccel (is another instance running?)";
        return 1;
    }
    g_daemon = &daemon;
    g_acceptInjected = qEnvironmentVariableIntValue("KFENETRE_ACCEPT_INJECTED") != 0;
    // the Win key only opens the launcher while plasmashell can answer
    QDBusServiceWatcher shellWatcher(QStringLiteral("org.kde.plasmashell"), QDBusConnection::sessionBus());
    auto shellState = [](bool up) {
        g_shellUp = up;
        qInfo() << "kfenetre-globalaccel: plasmashell" << (up ? "is on the bus: Win key opens the launcher" : "left the bus: Win key opens Start");
    };
    QObject::connect(&shellWatcher, &QDBusServiceWatcher::serviceRegistered, &shellWatcher, [shellState] { shellState(true); });
    QObject::connect(&shellWatcher, &QDBusServiceWatcher::serviceUnregistered, &shellWatcher, [shellState] { shellState(false); });
    if (QDBusConnection::sessionBus().interface() && QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("org.kde.plasmashell"))) {
        shellState(true);
    }
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardProc, GetModuleHandleW(nullptr), 0);
    if (!g_hook) {
        qWarning() << "kfenetre-globalaccel: keyboard hook failed" << GetLastError();
    }
    const int rc = app.exec();
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
    }
    return rc;
}
