# Known issues / dev-host notes

## Dev host: interactive session vs. tooling session

Automation shells (including Claude Code's Bash tool on the dev PC) may run in Windows **session 0**,
while Explorer and the visible desktop live in session 1. Consequences:

- `SHAppBarMessage(ABM_NEW)` returns 0 from session 0; no work area is reserved and no window is visible.
- Anything that must appear on the desktop (plasmashell, AppBar panel, Win-key hook) has to be launched
  in the user's interactive session (Terminal panel, or a scheduled task with "run only when user is logged on").
- Compiling and unit tests are unaffected.

Check with: `(Get-Process -Id $PID).SessionId` vs. `(Get-Process explorer).SessionId`.

## Craft binary cache has no KDE packages (checked 2026-12-11)

`https://files.kde.org/craft/Qt6/26.12/windows/cl/msvc2026/x86_64/Release/` only contains `dev-utils/` and `libs/`.
KF6, libplasma, plasma-workspace and plasma-desktop must be built from source (M1). Craft currently uses
`msvc2026`, not `msvc2022` as assumed in the plan.

## Dev host resources

C: is the only drive; ~23 GB free and <1 GB free RAM at the time of writing. A from-source KF6 + Plasma
build needs substantially more headroom; free space or add a drive before M1.
- Dolphin selected item labels vanished with Qt's default windows11 style (selection not painted, text white). `QT_STYLE_OVERRIDE=windowsvista` is set in launch-plasmashell.cmd and run-kapp.cmd; the same issue explains the blank Dolphin status bar tile.
