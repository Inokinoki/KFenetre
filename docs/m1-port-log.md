# M1 port log (Craft on the dev PC, 2026-12-11)

Setup: Craft at `C:\CraftRoot`, ABI `windows-cl-msvc2026-x86_64` (VS 18 Insiders; msvc2022 not installed),
clean `PATH` in `CraftSettings.ini` (Git's `usr\bin\sh` on PATH breaks Craft).

## Binary cache (correction)

Cache root: `https://files.kde.org/craft/Qt6/26.12/windows/cl/msvc2026/x86_64/` — Craft uses the
**`RelWithDebInfo`** tree, not `Release`. It ships Qt, most KF6 frameworks and, under `kde/plasma/`,
only `breeze` and `plasma-activities`. No libplasma / plasma-workspace / plasma-desktop.

## Blueprint status

| Package | State |
|---|---|
| KF6 (kio, kdeclarative, kcmutils, knotifications, kpackage, kcrash, kwallet, kirigami, solid, ...) | installed from cache |
| kauth, kglobalaccel | blueprint says not supported on Windows (kauth: Unix only; kglobalaccel: Linux/FreeBSD) |
| krunner | not installed by the first run — check |
| libplasma | blueprint excludes Windows+macOS; depends on kglobalaccel |
| kwin | blueprint excludes Windows |
| plasma-workspace | blueprint exists, depends on libplasma + kwin |
| plasma-desktop | **no blueprint** |

## First port finding: kglobalaccel

Local blueprint edited to allow Windows; ECM platform check bypassed with env `KF_IGNORE_PLATFORM_CHECK=ON`
(the `-D` configure arg did not take effect via Craft options). Compile then fails:

    src/kglobalaccel.cpp(26): fatal error C1083: private/qtx11extras_p.h: No such file

Next: upstream-style patch guarding the X11 code with `Q_OS_WIN`/no-op backend, kept in `patches/upstream/`.

## Progress (same day, later)

- **kglobalaccel**: builds on Windows with `patches/upstream/0001-*.patch` (+ env `KF_IGNORE_PLATFORM_CHECK=ON`,
  blueprint platform flag widened). Runtime still needs a global-shortcut backend (daemon is DBus/X11/Wayland-only).
- **libplasma 6.8.3**: builds, installs (`Plasma.dll`, `PlasmaQuick.dll`, QML modules) with
  `patches/upstream/0002-*.patch`: `WITH_WAYLAND` option (default off on Win/macOS), no-op
  `PlasmaShellWaylandIntegration` and `BlurEffectWatcher` stand-ins, `KWindowInfo` include guarded.
  Blueprint platform flag widened locally.
- **Craft quirks**: `--options pkg.configure.args=...` did not reach CMake for these packages (edit sources in
  `C:\CraftRoot\build\...\work` instead); stale `CMakeCache.txt` must be deleted when flipping options; run
  `--configure --make --install --qmerge` (plain `craft pkg` re-unpacks).
- **plasma-workspace 6.8.3**: fetched/unpacked, configure fails on a long hard-required list, none of which exists on Windows yet:
  AccountsService (optional), Qt6Location/Positioning, Qt6WaylandClientPrivate, QCoro6, KF6 Auth/GlobalAccel(now ok)/Holidays/KDED/Parts/Prison/Runner/
  StatusNotifierItem/TextEditor/TextWidgets, KWayland, KSysGuard, KF6Screen, LayerShellQt, KWinDBusInterface, ScreenSaverDBusInterface.
  Plan: do not port the whole workspace; add a `BUILD_PLASMASHELL_ONLY`-style subset (shell, libtaskmanager,
  kickoff / taskmanager / digital-clock / systemtray applets) and make the rest optional.
- Local blueprint edits (not in git): libplasma/kglobalaccel platform flags, kwin+kauth deps removed from plasma-workspace.
  They must move into `craft/blueprints/` overlays.

## Progress (plasma-workspace subset, later still)

Installed from cache: Qt6 Location/Positioning, KParts, KTextEditor, KHolidays, Prison, KStatusNotifierItem, QCoro.
Built from source on Windows: kglobalaccel (0001), libplasma (0002), knighttime (new blueprint, unmodified),
plasma-activities-stats (blueprint platform flag widened).
Not buildable yet: kauth, kded, krunner (no install; reason unchecked), union (MSVC errors in
`LruCache.h`/`Style.cpp`; also needs rust cssparser -> `-DBUILD_INPUT_CSS=OFF`), layer-shell-qt/kwayland (Wayland-only).
New overlay blueprints in `craft/blueprints/kde/plasma/`: knighttime, union, libkscreen, libksysguard
(only knighttime verified; copy into the Craft blueprint clone to use).

plasma-workspace: `patches/upstream/0003-*.patch` (WIP) gets the **top-level configure** through on Windows
(Wayland/X11/KWin/UDev/Union/KSysGuard guarded, minimal subdirectory list). First subdirectory failure:
`libkworkspace` needs `SCREENSAVER_DBUS_INTERFACE` (kscreenlocker), logind (`login1_*`), kdisplaymanager and a
Wayland output-order watcher. These are Linux session-management pieces; on Windows they are replaced by the
`kfenetre-session` module (watchdog/autostart/lock) rather than ported. Next: a Windows build of libkworkspace
that keeps only `autostartscriptdesktopfile` + stubs, then `libtaskmanager` (Windows tasks model), then `shell`.

## Milestone (2026-12-12): plasmashell.exe builds and starts on Windows

`patches/upstream/0003-plasma-workspace-windows-minimal-shell.patch` (35 files, replaces the earlier WIP patch)
makes a minimal plasma-workspace 6.8.3 build and install with MSVC 2026: `plasmashell.exe`, `taskmanager.dll`
(with `WindowsTasksModel`: shell hook + EnumWindows + taskbar filter), `kworkspace6.dll` (Win32 session actions,
screen-based output order), `notificationmanager.dll`, `klookandfeel.dll`, digital-clock applet, components subset.
Key pieces: factory switch in `libtaskmanager/windowtasksmodel.cpp`; Windows `VirtualDesktopInfo` (single desktop);
`shell/windows/layershell/LayerShellQt/window.h` = AppBar-ready stand-in for LayerShellQt::Window; AlignedTimer on QTimer;
Linux-only bits (logind, KStartupInfo, canberra, KScreen mirror tracking, KWayland, kconf_update) guarded off.

First run (offscreen, session 0, `QT_QPA_PLATFORM=offscreen`): the process starts, loads all DLLs and reaches
`ShellCorona`, then prints `starting invalid corona "org.kde.plasma.desktop"`: the shell package, containments
(desktop + panel), kickoff, taskmanager and systemtray applets live in **plasma-desktop** / more of plasma-workspace.

Next:
1. plasma-desktop blueprint + Windows subset (shell package `org.kde.plasma.desktop`, desktop/panel containments, kickoff, taskmanager applet).
2. Apply `LayerShellQt::Window` placement through `SHAppBarMessage` (needs the interactive session; see known-issues).
3. Launch in the user's session (session 1) in companion mode, Explorer untouched; watchdog from `kfenetre-session`.

## Milestone (2026-12-12): plasma-desktop shell loads, "Plasma Shell startup completed" on Windows

Run with Qt's real `windows` platform in session 0 (screen `WinDisc`): the shell loads `org.kde.plasma.desktop`,
creates desktop + panel views and prints `Plasma Shell startup completed`. Rendering fails only because session 0
has no GPU (`Failed to create D3D11 swapchain`). The interactive session is *disconnected* during these runs
(`query user` shows `Disc`), so on-screen verification still needs the user's session.

New patches (all `diff -ruN` against the pristine 6.8.3 tarballs, regenerated with `tools`-style helper):
- `0003` regenerated: adds the `keyboardlayout` QML plugin (KWin VirtualKeyboard XML supplied locally), the
  `OutputOrderWatcher` initial emit (the screen pool was empty before; Wayland emits it async, Windows did not),
  and the `kicker` applet (`org.kde.plasma.private.kicker`: Wayland link/protocol guarded, KX11Extras stubs,
  MSVC protected-access workaround in `kastatsfavoritesmodel.cpp`).
- `0004` plasma-activities-stats: export nested `ResultSet::Result` / `const_iterator` (MSVC does not export nested classes).
- `0005` plasma5support: DBus component, drop weather/packagekit engines (MSVC error / Linux-only).
- `0006` kactivitymanagerd: `<version.h>` resolves to `Version.h` on a case-insensitive FS; KDirNotify/unistd stubs.
- `0007` plasma-desktop: Windows subset (shell package, desktop+panel containments, toolbox, kickoff/taskmanager/kicker applets,
  activity switcher); KSysGuard cgroup lookup, netwm, KWindowInfo, waylandtasksmodel guarded.
- krunner 6.32: enabled on Windows (blueprint overlay `craft/blueprints/kde/frameworks/tier3/krunner`), `KWaylandExtras` guarded.

Overlay blueprints added: `plasma5support`, `kactivitymanagerd`, `kglobalacceld`, `plasma-desktop`.
Helper `tools/launch-plasmashell.cmd` starts the shell next to Explorer (companion mode).

Remaining for a usable bar: `org.kde.kirigamiaddons.components` (kickoff), `org.kde.plasma.workspace.dbus` and
`org.kde.plasma.private.mpris` (task manager), a global-shortcut daemon, KWin-free window shadows, AppBar placement
and a tray applet. Visual confirmation requires the interactive session to be connected.

## 2026-12-12: first on-screen render (RDP session 1)

With session 1 reconnected over RDP, `tools/launch-plasmashell.cmd` (software Qt Quick backend, companion mode) runs
plasmashell next to Explorer. `PrintWindow` captures (`tools/probe-plasma-windows.ps1`) show the panel painted with the
Breeze style and the desktop view showing "Could not create KIO worker" (no `desktop:/` KIO worker, no wallpaper plugin).
`CopyFromScreen` over RDP returns black, so use PrintWindow for evidence.
Next: wallpaper plugin (`org.kde.image`), KIO workers for the folder view, icon theme (breeze icons), taskbar icons,
AppBar placement, global shortcuts daemon, tray applet.

## 2026-12-12 (later): icons, logging

- breeze-icons: Craft's blueprint passes `-DSKIP_INSTALL_ICONS=ON` (Windows expects a prebuilt rcc that the cache does not ship);
  overlay blueprint flips it OFF. Craft's qmerge of that package fails on symlinks (and removes `KF6BreezeIcons.dll` first):
  the icon tree was copied to `C:\CraftRoot\bin\data\icons` by hand and the DLL/lib/cmake/include restored from the image dir.
- Launcher now logs to `C:\Users\Inoki\craft-bootstrap\kf-launch.log` (`QT_ASSUME_STDERR_HAS_CONSOLE=1`, `QT_LOGGING_TO_CONSOLE=1`).
  Log shows "Application Launcher" and "Digital Clock" applets loaded; remaining warnings: KWindowShadow (no backend),
  KWin/kglobalaccel D-Bus services absent, `desktop:/` KIO worker missing, no wallpaper package, `breeze-internal` icon theme.
- Screen capture of the RDP session returns black for layered Qt windows; `PrintWindow` output was inconclusive for the panel contents.
  Needs eyes on the real screen.

- Wallpaper plugins (`org.kde.image`, `slideshow`, `color`) now built (`wallpapers/` enabled; file-item-action plugin and plugin autotests skipped on WIN32).
  Desktop view paints a white fallback background; no default wallpaper image is configured yet. Still missing: `desktop:/` KIO worker.

- Layer-shell shim now maps layers onto Win32 z-order (`zorder_win.cpp`): Background/Bottom -> `HWND_BOTTOM` + tool/no-activate styles,
  Top/Overlay -> topmost. Before this the Plasma desktop window covered the whole screen above every other app.
  Verified with a real full-screen capture (probe task launched hidden via `wscript`): with the fix other windows show above Plasma.

- `WindowsTasksModel` now provides `DecorationRole` icons (WM_GETICON, class-icon fallback, DIB -> QImage). Panel capture shows
  window icons in the task buttons (the active window highlighted). Panel strip is ~24 px visible inside a 56 px window.

- User-confirmed (screenshot, 2026-12-12 10:59): Plasma panel visible at the bottom of the real screen with window icons and the clock.
- AppBar: the layer-shell shim registers panels with `SHAppBarMessage` (ABM_NEW/QUERYPOS/SETPOS) from the exclusive zone/edge.
  Primary work area dropped to 1280x712 (800 - Explorer taskbar - 40 px Plasma panel), so maximized windows stop above the panel.
- Still open: kickoff launcher not drawn, wallpaper image, `desktop:/` KIO worker, tray applet, global-shortcut daemon, window shadows.

- First-run config for the Windows desktop (written to `%LOCALAPPDATA%\plasma-org.kde.plasma.desktop-appletsrc` / `kdeglobals`, to be generated by the
  KFenetre session module later): wallpaper `file:///C:/Windows/Web/Wallpaper/Windows/img0.jpg`, folder view `url=file:///C:/Users/<user>/Desktop`
  (replaces the Linux-only `desktop:/` KIO scheme), icon theme `breeze`. Result: wallpaper + the user's Desktop file names render.
- Open: file/mime icons on the folder view missing (KIO logs "couldn't create worker: c" -> a `C:\` path parsed as a URL scheme in preview/icon jobs),
  kickoff icon, tray applet, global-shortcut daemon, window shadows.

- systemtray applet builds on Windows: `KWaylandExtras` header shim (ready empty-token future), `netinet/in.h` -> winsock2, `libdbusmenuqt` enabled.
  KStatusNotifierItem's `kf6_org.kde.StatusNotifier{Item,Watcher}.xml` are not in the Windows cache: reconstructed XMLs in `craft/overlay-files/dbus-interfaces/`
  (copy to `C:\CraftRoot\bin\data\dbus-1\interfaces\`). The panel layout now includes the system tray; a Win32 notification-area
  (Shell_NotifyIcon) -> StatusNotifierItem bridge is still needed for real tray icons.
- shared-mime-info: `update-mime-database` produces no mime.cache here; file/mime icons on the folder view still missing.
  KIO PreviewJob logs "couldn't create worker: c" for `C:/...` paths.

- File/folder icons fixed: without the KDE QPA platform theme Qt used Kirigami's `breeze-internal` theme (empty), so `QIcon::fromTheme` failed.
  `shell/main.cpp` now sets the theme search path (`<bin>/data/icons`) and theme name `breeze` on Windows. Desktop shows breeze folder/file icons.

## 2026-12-13: global shortcuts

- `kglobalacceld` 6.8.3 library builds on Windows with a fix to its export macros (`patches/upstream/0008`: it used KF6GlobalAccel's `dllimport` macro).
- `src/globalaccel` (`kfenetre-globalaccel.exe`): host exe for `KGlobalAccelD`. Registers `org.kde.kglobalaccel` on the session bus and feeds a
  `WH_KEYBOARD_LL` hook into `KGlobalAccelD::keyEvent`, swallowing a key only when a shortcut consumed it. Injected input is ignored unless
  `KFENETRE_ACCEPT_INJECTED=1` (used by the test).
- Verified: plasmashell registers its actions (`kglobalshortcutsrc` lists plasmashell/ActivityManager); an injected Meta+Alt+P was consumed by the daemon.
  Defaults are written as inactive (`none,<default>`); first-run setup activates them (done by hand for now).
- `tools/launch-plasmashell.cmd` starts the daemon before plasmashell.
- Not done: Win-key-alone launcher binding, replacing Windows' own Win+<n> handling is implicit (our hook runs first).

- `tools/first-run-config.ps1` applies the per-user config (icon theme, wallpaper, desktop folder, default global shortcuts) idempotently with a backup.

## Launcher popup placement and application list
- `PopupPlasmaWindow::updatePosition` only applied the computed popup rect on Wayland; on Windows popups opened centred on screen. Now `setPosition()` is applied under `Q_OS_WIN` (libplasma patch 0009). Verified: kickoff opens above the panel, left-aligned.
- Kickoff's app list was empty: Qt's `ApplicationsLocation` on Windows is the Start Menu, so KService's `DefaultAppDirs` never saw our `.desktop` files. `tools/gen-start-menu-apps.ps1` converts Start Menu `.lnk` shortcuts to `.desktop` entries (+ extracted PNG icons) and writes `%LOCALAPPDATA%\menus\applications.menu` with an explicit `<AppDir>`. 70 entries generated; All Applications lists them with icons. Launching an entry from kickoff is not yet tested.

## Dolphin and System Settings (Craft, same D-Bus session)
- Dolphin 26.08.3 built via Craft (deps from the binary cache; boost built from source). One transient `LNK1168` on a benchmark exe; plain `--make` retry succeeded.
- System Settings 6.8.3 needs KF6Auth, which Craft marks Unix-only. Overlay `craft/blueprints/kde/frameworks/tier2/kauth/kauth.py` enables Windows with the FAKE backends and `BUILD_TESTING=OFF` (tests fail to link on MSVC).
- Pitfall: `craft -i` means "ignore installed" and rebuilds every dependency; do not use it for incremental builds.
- `tools/run-kapp.cmd <exe>` runs a Craft app with the shell environment. Verified in the RDP session: dolphin.exe and systemsettings.exe both join the existing session-1 `dbus-daemon` (no new daemon). Dolphin shows breeze icons and places; System Settings lists only Networking > Wi-Fi & Internet, since the Plasma-workspace KCMs are not built yet.
- Known harmless: CMake reports a failed symlink for the `kglobalaccel/*.desktop` shortcut registration during qmerge.

## Dolphin and System Settings inside the Plasma desktop
- `tools/gen-start-menu-apps.ps1` now also adds `%CRAFTROOT%\bin\data\applications` as an `<AppDir>`, so Craft-built apps (Dolphin, System Settings) are in the launcher's All Applications.
- `tools/first-run-config.ps1` pins `org.kde.dolphin.desktop` and `systemsettings.desktop` in the icon-tasks applet (run it with plasmashell stopped).
- `WindowsTasksModel` maps a window's executable to its `.desktop` entry (via KApplicationTrader and the `Exec` line): `AppId`, `AppName`, `GenericName` and `LauncherUrl` come from the service. A running Dolphin now merges with its pinned launcher instead of showing a second button.
- Launcher search ("dolphin" gives no results): needs krunner's applications/services runners, which are not built on Windows yet.
- Local-only (not in repo): the plasma-workspace blueprint in the Craft clone got `-DCMAKE_DISABLE_FIND_PACKAGE_KF6UserFeedback=ON`, because installing KUserFeedback (a Dolphin dependency) enabled `shell/userfeedback.cpp`, whose moc include fails on MSVC.

## Launching Craft apps from the panel
- KConfig `KDesktopFile::isAuthorizedDesktopFile` refuses `.desktop` files outside `ApplicationsLocation` (the Start Menu on Windows) unless executable or root-owned, so KIO would not launch Dolphin/System Settings. Patch `0010` also trusts `applications` dirs under `GenericDataLocation` on Windows. kconfig must be built from source (`craft --no-cache ... kconfig`) with it applied; the binary cache has no patch.
- AppDir-based entries get absolute-path storage ids, so launchers use `file:///.../x.desktop` URLs (first-run-config and `WindowsTasksModel::LauncherUrl`).
- Verified by the user: clicking the pinned Dolphin button opens Dolphin.
- Debugging: `KFENETRE_EXTRA_LOG` (appended to `QT_LOGGING_RULES` by `launch-plasmashell.cmd`). Never enable `qt.qml*`: it floods the log and freezes the shell.

## Tray bridge (kfenetre-tray)
- `src/tray/`: window of class `Shell_TrayWnd` receives Shell_NotifyIcon (`WM_COPYDATA`, dwData 1, 32-bit-handle wire format), mirrors each icon as a `KStatusNotifierItem`; clicks go back to the app's callback window (v0 and v4 formats). Non-tray COPYDATA (AppBar) is forwarded to Explorer's real taskbar. TaskbarCreated is broadcast at start so running apps re-add their icons.
- `kfenetre-tray.exe --watcher` hosts `org.kde.StatusNotifierWatcher` (the kded module is unavailable). It must be a separate process: KStatusNotifierItem queries the watcher synchronously.
- Upstream KStatusNotifierItem has D-Bus off on Windows (legacy QSystemTrayIcon only, which re-enters our own Shell_TrayWnd and loops). Overlay `craft/blueprints/kde/frameworks/tier2/kstatusnotifieritem/` enables it; patch `0012` fixes `__PRETTY_FUNCTION__` for MSVC. Icons owned by the tray process are ignored.
- Right-click: the tray is per-monitor DPI-aware (cursor position passed to apps must be physical). The placeholder menu is not exported over DBusMenu (`KSNI_NO_DBUSMENU`), so Plasma calls `ContextMenu(x,y)`; a never-shown QMenu turns that into WM_RBUTTONUP so the app opens its native menu.
- Dolphin selected labels vanished with Qt's windows11 style; `QT_STYLE_OVERRIDE=windowsvista` is set in `run-kapp.cmd` only. Never set it for plasmashell: it also hits QtQuick Controls (`module "windowsvista" is not installed`), every applet and the wallpaper fail to load, and the desktop looks black.
- Not done: left-click verification, tray startup from the launch script verified end to end, removal of debug logging; the tray is built with a standalone CMake (`craft-bootstrap/tray.ps1`), not yet part of the repo build.
- Lifetime: `TrayItem` destroys its `KStatusNotifierItem` before the menu (KSNI can delete the menu itself; deleting it first crashed the host when apps quit) and items are removed with `deleteLater()`, not inside the `WM_COPYDATA` handler. The launch script tells the `--watcher` process from the host by command line, so a leftover watcher no longer suppresses the host.

## Panel stacking and work area
- Patch `0011`: the panel is re-raised (500 ms timer, `SetWindowPos(HWND_TOPMOST, NOACTIVATE)`) only when a `Shell_TrayWnd`/`Shell_SecondaryTrayWnd` sits above it in z-order.
- Patch `0013`: `kfenetreApplyAppBar` clamps the reserved zone to the window extent and, with `KFENETRE_MODE=replace` (hide mode), skips `ABM_QUERYPOS`: Explorer's auto-hidden taskbar still counted there and left a gap above the panel under maximized windows. Verified by the user.

## M2 safety net: kfenetre-session (2026-12-15)
- `src/session/main_win.cpp` (plain Win32, no Qt) runs `launch-plasmashell.cmd` in a job object, restarts it on a non-zero exit (`WatchdogPolicy`: 3 crashes in 30 s => fallback), and in `--mode hide` hides/auto-hides Explorer's taskbar (`src/explorer`, port of `replace-mode-trial.ps1`) and runs Plasma with `KFENETRE_MODE=replace`.
- Recovery without Plasma: **Ctrl+Alt+Shift+E** (`RegisterHotKey` in the session's own message loop) or the flag file `%LOCALAPPDATA%\kfenetre\restore-explorer.flag` => kill the whole job, force the taskbar back, start Explorer if missing, exit. Log: `%LOCALAPPDATA%\kfenetre\session.log`.
- Normal exit paths only undo what the session did (`restore()`); emergency paths use `forceRestore()`.
- Tested in the interactive session with stand-in launchers (clean quit, crash loop, hotkey via `keybd_event`, flag file): all end with Explorer running. Hide mode itself was not re-tested through the new exe (the old script was hiding the taskbar at the time).
- Not done: packaging the exe (add to `tools/package.ps1` / installer shortcuts), `kfenetre-ctl`, autostart/Winlogon.

## P0: kfenetre-ctl (2026-12-15)
- `src/tools/kfenetre-ctl`: `status` (Windows build, Explorer taskbar, session/plasmashell/tray processes, pending flag), `start [--mode companion|hide]` (detached `kfenetre-session`), `stop` (flag file, waits for the session), `restore` (emergency: flag + force the taskbar back, restore the AppBar state the session saved in `%LOCALAPPDATA%\kfenetre\taskbar-state.txt`, start Explorer if missing), `dump [--out file]` (bug-report text: status, env, tails of session/trial/plasmashell logs).
- The session writes `taskbar-state.txt` while hide mode is active so a separate process can undo the auto-hide.
- `kfenetre-session.exe` and `kfenetre-ctl.exe` are built by `tools/ci-build.ps1` from the repository CMake build (unit tests run there) and shipped in `runtime\bin`; the installer adds Start Menu shortcuts (session companion/hide, status).
- Still open in P0: `kfenetre-appsync` as a native tool (Start Menu + `shell:AppsFolder` -> `.desktop`; today `tools/gen-start-menu-apps.ps1`), `explorer/` Win-key interception.

## P0: kfenetre-appsync (2026-12-15)
- `src/apps`: native replacement for `tools/gen-start-menu-apps.ps1`. Sources: Start Menu `.lnk` files (all users + current user, `IShellLink`) and `shell:AppsFolder` (`IEnumShellItems`: Store/UWP apps such as Calculator, Terminal, Settings, plus desktop apps without a shortcut). Entries are merged by lower-cased name (Start Menu wins); uninstallers are dropped.
- Icons come from `IShellItemImageFactory` (64 px, real shell icons including packaged apps) and are written as PNG with WIC; file names are stable slugs (`slugify`, FNV-1a fallback `app-<hash>` for non-ASCII names).
- Packaged apps use `Exec="…/kfenetre-appsync.exe" --launch "<AppUserModelID>"` (`IApplicationActivationManager`, fallback `explorer shell:AppsFolder\<id>`): no backslash escaping in the Exec line.
- Pure core (`appsync_core`: slug, Exec/.desktop/menu text, merge) is unit-tested (`test_appsync`); the COM part is Win32 only. Options: `--list`, `--apps-dir/--icons-dir/--menu-dir`, `--craft-root`, `--no-menu`, `--no-packaged`.
- Dev PC: 163 entries (73 Start Menu, 90 packaged), 163 icons. Output verified by reading the generated files in a scratch directory; `--launch` and the effect on the live kickoff menu were not exercised yet.


## P0: kfenetre-appsync --watch (2026-12-15)
- `kfenetre-appsync --watch` keeps the application list current. Triggers: `ReadDirectoryChangesW` on both Start Menu `Programs` trees, `RegNotifyChangeKeyValue` on the AppModel package repository (`HKCU` and `HKLM`, the Store/MSIX signal), and a safety-net rescan every `--rescan-interval <minutes>` (default 10, `0` = events only; also `KFENETRE_APPSYNC_RESCAN_MINUTES`, the flag wins; clamped to 1..1440, invalid values are rejected).
- Pure `WatchScheduler` (`watch_core`, `test_watch`): 2 s debounce after the last event, forced scan after 30 s of continuous events, timer counted from the last scan. A buffer overflow is just another event.
- A pass rewrites only `.desktop`/menu files whose content differs, keeps existing icons (only the startup pass re-renders them) and removes stale `kfenetre-*.desktop`. When something changed it runs `kbuildsycoca6` (`--no-sycoca` to skip) and schedules one follow-up pass: the shell's AppsFolder lags behind the Start Menu, so a deleted shortcut briefly shows up as a "packaged" entry.
- One watcher per applications directory (named mutex). Stop with Ctrl+C or by killing the process.
- Verified on the dev PC (scratch and real profile): add and delete of a Start Menu shortcut is picked up within about 3 s, `ksycoca6` is rebuilt, the 1-minute timer pass reports "unchanged" and writes nothing. Not verified: the registry (Store install) trigger with a real install, and that a running Kickoff redraws without a restart. The watcher is not started by the session yet.

## P0: launcher search and the Win key (2026-12-15)
- **App-name search.** On Windows the plasma-workspace build returns before `runners/`, so Kickoff had no runner except System Settings ("calc" found nothing). Patch `0015` adds `runners/services` to the minimal Windows shell (`krunner_services` builds unchanged against KIO/KService/Activities). The plugin ends up in `plugins\kf6\krunner`, which `package.ps1` already stages. Plasma has to be restarted once to load it.
- **Latin keywords.** Store apps carry localized names ("计算器"), so typing "calc" matched nothing even with the runner. `appsync` now writes `Keywords=` derived from the package name (`Microsoft.WindowsCalculator_…!App` -> `WindowsCalculator;Windows;Calculator;Windows Calculator`) or the program name of a shortcut (`keywordsFor`, unit-tested). Verified on the live desktop: "calc" lists 计算器.
- **Win key.** `kfenetre-globalaccel`'s keyboard hook now recognises a lone Win tap (`MetaKeyTracker`, pure, `test_metakey`: auto-repeat, Win+key combos, both Win keys). A tap calls `org.kde.PlasmaShell.activateLauncherMenu` on the session bus (what KWin's modifier-only "Meta" shortcut does) and injects an unassigned key (0xFF) between Win-down and Win-up so Windows does not open Start. It only does this while `org.kde.plasmashell` is on the bus (`QDBusServiceWatcher`): without the shell, Win keeps opening Start. Win+key combinations are untouched.
- **Launcher without KWin.** `ShellCorona::activateLauncherMenu` asked `org.kde.KWin` for the active output and silently did nothing when that failed, so neither Win nor Alt+F1 could ever open the launcher. Patch `0016` falls back to the primary screen.
- Verified live (injected Win taps, `KFENETRE_ACCEPT_INJECTED=1` for the test only): first tap opens Kickoff and Windows Start stays closed, second tap closes it. Not verified with a physical keyboard, with the right Win key, or with the Windows IME active.
- Remaining in P0 from the plan: nothing in `explorer/` beyond the taskbar hider and this hook.

## P0: appsync watcher started with the shell (2026-12-16)

`tools/launch-plasmashell.cmd` now starts `kfenetre-appsync --watch` next to the tray and global-shortcut
host (log: `%LOCALAPPDATA%\kfenetre\appsync.log`, appended). It runs in `kfenetre-session`'s job object, so it dies
with the session; a relaunch of the shell starts a second one that exits at once (named mutex). No C++ change in
`kfenetre-session` itself. Checked: the launcher line starts the watcher and logs; not yet checked inside a full
session restart.
