# KFenetre architecture

## Guiding rules

1. **Don't fork Plasma.** Reuse QML UIs as-is; Windows logic goes into KFenetre as plugins/processes. Upstream gets only small "pick backend by platform" patches.
2. **C++17 / Qt6 / KF6, CMake + ECM.** No C#/.NET. Cairo (GPL-3) and ManagedShell are design references only — no code copying.
3. **Thin Win32 layer, testable core.** Each module splits into a platform-neutral core with unit tests that run anywhere, and a thin `*_win.cpp` layer.
4. **Private APIs are quarantined** in `src/private-api/` with build-number dispatch and a "degrade, never crash" contract.
5. **Companion mode first.** Everything works with explorer.exe running; replacement-only paths are gated behind `KFENETRE_MODE=replace`.

## Modules (`src/`)

| Dir | Purpose |
|---|---|
| `core` | `libKFenetreCore`: mode flags, Windows build detection, (later) logging, HWND/COM RAII |
| `session` | `kfenetre-session.exe`: launcher, watchdog, autostart runner, recovery hotkey. Pure `WatchdogPolicy` state machine |
| `explorer` | Companion-mode hide/restore of `Shell_TrayWnd`/`Shell_SecondaryTrayWnd`, Win-key interception |
| `appbar` | `SHAppBarMessage` registration + work area, panel placement for plasmashell |
| `windowsystem` | KWindowSystem Windows plugin (if the KF6 plugin interface allows) |
| `taskmanager` | libtaskmanager `WindowsTasksModel`, virtual desktop info, thumbnails |
| `private-api` | `IVirtualDesktopManagerInternal` & co., per-build GUID tables, capability probe |
| `apps` | `kfenetre-appsync`: Start Menu + `shell:AppsFolder` → `.desktop` files for KService |
| `tray` | `kfenetre-trayhost`: `Shell_TrayWnd` host → StatusNotifierItem over DBus (highest risk) |
| `notifications` | Toast bridge (sparse MSIX for `UserNotificationListener`; P1+) |
| `runners/windowssearch` | KRunner plugin over Windows Search |
| `applets-backends` | Volume, network, battery/brightness QML backends |
| `tools/kfenetre-ctl` | CLI: switch mode, restore Explorer, dump state for bug reports |

## Safety net (session)

- Starts plasmashell (+ trayhost, appsync); watchdog restarts on crash.
- **3 crashes within N seconds → start explorer.exe and restore its taskbar** (target < 5 s).
- Global recovery hotkey via `RegisterHotKey` works without plasmashell.
- Full mode only: HKCU `Winlogon\Shell` (never HKLM), Run/RunOnce + Startup folders, shell-ready signal, `TaskbarCreated` broadcast.

## Upstream patches (`patches/upstream/`, applied by Craft until merged)

1. `plasma-workspace/shell`: panel placement abstraction (PanelView) + Windows build fixes.
2. `plasma-workspace/libtaskmanager`: platform backend selection for tasks model and virtual desktop info.
3. Applet backend switches (volume/network/battery) — only if needed.

Each patch must leave Linux code paths untouched (`#ifdef Q_OS_WIN` or runtime factory).

## Build & CI

- Craft (Qt6, MSVC 2022 — confirm the cache that ships `plasma` packages; the restart plan's URL points at the gcc/MinGW tree).
- GitHub Actions: neutral cores on Linux/macOS/Windows now; Craft build on `windows-2022` from M1; Insider/ARM64 later.
- `-Werror` on KFenetre code only (`KFENETRE_WERROR`).

## Milestones

| Milestone | Code delivered |
|---|---|
| M0 skeleton | Layout, CMake, README, CI for `core` + tests, Craft stub |
| M1 plasmashell builds | Patched plasma-workspace/libplasma on Craft; build-error log in `docs/` |
| M2 first panel | AppBar placement + `appbar/`, clock-only panel; session watchdog + recovery hotkey; measurements |
| P0 companion MVP | `explorer/`, `taskmanager/`, `apps/` → Kickoff works; `kfenetre-ctl` |
| P1 alpha | `tray/`, windowssearch runner, volume/network/battery, installer + signing, Sentry |
| P2 full replacement | HKCU Winlogon shell, autostart runner, shell-ready, `private-api/` virtual desktops |
| 1.0 | Multi-monitor/high-DPI, Insider CI, ARM64, notification mirror |
