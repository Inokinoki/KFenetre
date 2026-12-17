# KFenetre

Run the **KDE Plasma 6 shell on Windows 11** in place of the Explorer shell.

- **Companion mode** (first): `explorer.exe` keeps running; Plasma owns the visible shell (panel, launcher, tray, task switcher).
- **Full replacement mode** (later): Plasma is the per-user Winlogon shell (HKCU only, never HKLM).

KFenetre does **not** fork Plasma. Plasma's QML UIs are reused as-is; Windows-specific logic lives here as plugins and helper processes, and upstream Plasma only receives small "pick backend by platform" patches (kept in `patches/upstream/` until merged).

## Status

The Plasma 6 desktop runs on Windows 11 from a Craft-built tree (`C:\CraftRoot`): panel, wallpaper, desktop icons, kickoff launcher (populated from the Start Menu), task manager, clock, system tray, global shortcuts, plus Dolphin and System Settings launched from the panel.

| Piece | State |
|-------|-------|
| Companion mode (Explorer visible) | works |
| "Hide mode" (`KFENETRE_MODE=replace`): Explorer keeps running, its taskbar is hidden and auto-hidden, restored on exit | works; no registry change |
| Session watchdog (`kfenetre-session.exe`): restarts a crashed shell, falls back to Explorer after 3 crashes in 30 s, recovery hotkey **Ctrl+Alt+Shift+E** | works (tested with stand-in shells) |
| `kfenetre-appsync` (Start Menu + Store/UWP apps -> `.desktop`, icons, `applications.menu`) | works; 163 entries on the dev PC |
| `kfenetre-ctl` (`status`, `start`, `stop`, `restore`, `dump`) | works; `restore` forces Explorer's taskbar back even without a session |
| Winlogon shell replacement | not done (needs an explicit HKCU opt-in) |
| Panel as AppBar (work area, maximized windows stop at the panel) | works |
| Tray bridge (`src/tray`, `Shell_NotifyIcon` -> StatusNotifierItem, with its own watcher) | works; left-click and icon removal on app quit still being verified |
| Launcher search, window shadows, Plasma KCMs in System Settings | missing |

Upstream changes live in [patches/upstream/](patches/upstream/) (0001-0014); Craft blueprint overlays in `craft/blueprints/`. See [docs/m1-port-log.md](docs/m1-port-log.md) for what was ported and why, [docs/known-issues.md](docs/known-issues.md), and [docs/architecture.md](docs/architecture.md) for module boundaries and milestones.

## Building and running it (Windows)

Full steps (Craft setup, blueprint overlays, patch order, helper processes): [docs/building.md](docs/building.md) (not yet replayed on a clean machine).


```bat
tools\launch-plasmashell.cmd                 :: companion mode
powershell -File tools\replace-mode-trial.ps1 :: hide mode, restores Explorer on exit
tools\run-kapp.cmd dolphin.exe               :: run a Craft app with the shell environment
```

One-time setup: `kfenetre-appsync.exe` (Start Menu and Store/UWP apps for the launcher; `tools\gen-start-menu-apps.ps1` is the older script) and `tools\first-run-config.ps1` (icon theme, wallpaper, pinned launchers; run with plasmashell stopped). To get Explorer back at any time, create `%LOCALAPPDATA%\kfenetre\restore-explorer.flag`.

Do not set `QT_STYLE_OVERRIDE` for plasmashell: it also hits QtQuick Controls and every applet fails to load.

## Building the platform-neutral cores (any OS)

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Win32/Qt modules are gated by `KFENETRE_BUILD_*` options and only enabled on Windows. The full Windows build goes through [KDE Craft](https://community.kde.org/Craft) (see `craft/`).

## Safety

Every feature must work with Explorer running. Replacement-only code paths are gated behind `KFENETRE_MODE=replace`. The session watchdog restores Explorer after repeated Plasma crashes.

## License

GPL-2.0-or-later (application code) / LGPL-2.1-or-later (libraries), REUSE-compliant. See [LICENSES/](LICENSES/README.md).
