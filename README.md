# KFenetre

Run the **KDE Plasma 6 shell on Windows 11** in place of the Explorer shell.

- **Companion mode** (first): `explorer.exe` keeps running; Plasma owns the visible shell (panel, launcher, tray, task switcher).
- **Full replacement mode** (later): Plasma is the per-user Winlogon shell (HKCU only, never HKLM).

KFenetre does **not** fork Plasma. Plasma's QML UIs are reused as-is; Windows-specific logic lives here as plugins and helper processes, and upstream Plasma only receives small "pick backend by platform" patches (kept in `patches/upstream/` until merged).

## Status

M0 — skeleton. See [docs/architecture.md](docs/architecture.md) for module boundaries and the milestone table.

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
