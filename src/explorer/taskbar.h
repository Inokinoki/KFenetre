// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#ifdef _WIN32

namespace kfenetre::explorer
{

/// Hides Explorer's taskbar without killing Explorer (Winlogon would respawn it anyway) and puts
/// everything back afterwards. Never touches the taskbar window owned by kfenetre-tray (title "KFenetreTray").
class TaskbarHider
{
public:
    /// Remembers the current AppBar state, sets auto-hide so the work area is released, hides the windows.
    void hide();
    /// Explorer re-shows its taskbar now and then: call this periodically while hidden.
    void tick();
    /// Undoes hide(): restores the remembered state and shows the taskbar windows. No-op if hide() was not called.
    void restore();
    /// Emergency path (hotkey, crash loop, restore flag): show Explorer's taskbar windows no matter who hid them.
    void forceRestore();
    bool hidden() const
    {
        return m_hidden;
    }
    /// AppBar state (bit0 auto-hide, bit1 always-on-top) saved by hide(); valid while hidden().
    unsigned originalState() const
    {
        return m_originalState;
    }
    /// For a separate process (kfenetre-ctl) that only knows the state the session saved on disk.
    static void applyAppBarState(unsigned state);
private:
    unsigned m_originalState = 0;
    bool m_hidden = false;
};

bool explorerRunning();
/// Starts explorer.exe if no Explorer process owns a taskbar window. Returns true if one is (now) present.
bool ensureExplorerRunning();

} // namespace kfenetre::explorer

#endif
