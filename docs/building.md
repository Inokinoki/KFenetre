# Building and running KFenetre on Windows 11

> **Status: written from the development log, not yet replayed on a clean machine.** Package order and flags are what worked on the dev PC (Plasma 6.8.3, KDE Frameworks 6.32, Qt 6.10, MSVC from Visual Studio 2026). Expect to fix small things; please send them back.

Everything runs in the logged-in user's own session. Nothing here writes the Winlogon shell value or anything under HKLM.

## 0. Prerequisites

- Windows 11, Visual Studio with the "Desktop development with C++" workload, Git, PowerShell 7 or Windows PowerShell.
- About 15 GB free on the Craft drive (Qt, frameworks, Plasma and their build trees).
- Craft needs a clean `PATH`: Git's `usr\bin\sh` on the PATH breaks it (set `PATH` explicitly in `CraftSettings.ini`).

## 1. Install Craft (KDE's Windows build tool)

Follow <https://community.kde.org/Craft> and install to `C:\CraftRoot`. In `C:\CraftRoot\etc\CraftSettings.ini` set the ABI to the compiler you have, for example `ABI = windows-cl-msvc2026-x86_64` (or `msvc2022`). Open a Craft shell with:

```powershell
. C:\CraftRoot\craft\craftenv.ps1
```

Most Qt and KF6 packages come from KDE's binary cache; Plasma packages are built from source.

## 2. Add the KFenetre blueprint overlays

`craft/blueprints/kde/**` contains Windows-enabled versions of blueprints (kauth, krunner, kstatusnotifieritem, breeze-icons, kglobalacceld, plasma-desktop, plasma5support, kactivitymanagerd, knighttime, ...). Copy them over Craft's blueprint clone, keeping the directory layout:

```powershell
Copy-Item -Recurse -Force craft\blueprints\kde\* C:\CraftRoot\etc\blueprints\locations\craft-blueprints-kde\
Copy-Item -Recurse -Force craft\overlay-files\* C:\CraftRoot\etc\blueprints\locations\craft-blueprints-kde\
```

Also needed locally (not an overlay yet): add `-DCMAKE_DISABLE_FIND_PACKAGE_KF6UserFeedback=ON` to the plasma-workspace blueprint's configure arguments, because KUserFeedback enables a shell file that does not compile with MSVC.

Environment for every Craft call: `$env:KF_IGNORE_PLATFORM_CHECK = 'ON'` (the platform check in ECM otherwise refuses the Unix-only frameworks).

## 3. Build the Plasma packages from source

Fetch and unpack each package, apply its upstream patch(es) from `patches/upstream/` to the source tree with `patch -p1` (they are `diff -u` against the unpacked source), then build in steps. Do **not** use `craft -i` (it rebuilds every dependency) and do not run a plain `craft <pkg>` after patching (it re-unpacks and drops the patch).

```powershell
craft --no-cache --fetch --unpack <pkg>
# apply the patch(es) in C:\CraftRoot\build\kde\<category>\<pkg>\work\<pkg>-<version>
craft --configure --make --install --qmerge <pkg>
```

Order and patches:

| Package | Patch(es) |
|---|---|
| `kglobalaccel` | 0001 |
| `libplasma` | 0002, 0009 |
| `krunner` (overlay allows Windows) | 0014 |
| `plasma-activities-stats` | 0004 |
| `plasma5support` | 0005 |
| `kactivitymanagerd` | 0006 |
| `kglobalacceld` | 0008 |
| `kconfig` (build from source, the cache has no patch) | 0010 |
| `kstatusnotifieritem` (overlay enables `USE_DBUS`) | 0012 |
| `plasma-workspace` | 0003, 0011, 0013 |
| `plasma-desktop` | 0007 |

Also install from the overlays or the cache: `kauth` (FAKE backend), `krunner`, `breeze-icons`, `knighttime`. For Dolphin and System Settings: `craft dolphin systemsettings`.

Patches that target several files of one package are applied in the order of their number; 0011 and 0013 touch the same files as 0003, so apply 0003 first.

## 4. Build the KFenetre helper processes

The global-shortcut host and the tray bridge are standalone CMake projects built against the Craft tree:

```powershell
. C:\CraftRoot\craft\craftenv.ps1
foreach ($p in 'globalaccel','tray') {
  cmake -S src\$p -B build\$p -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_PREFIX_PATH=C:\CraftRoot
  cmake --build build\$p
}
Copy-Item build\globalaccel\kfenetre-globalaccel.exe, build\tray\kfenetre-tray.exe C:\CraftRoot\bin\
```

The platform-neutral cores and tests (any OS): `cmake -B build; cmake --build build; ctest --test-dir build`.

## 5. First-run setup

```powershell
powershell -File tools\gen-start-menu-apps.ps1   # Start Menu -> .desktop entries + applications.menu for the launcher
powershell -File tools\first-run-config.ps1      # icon theme, wallpaper, pinned Dolphin/System Settings (plasmashell stopped)
```

## 6. Run

```bat
tools\launch-plasmashell.cmd                 :: companion mode: Explorer's taskbar stays visible
```
```powershell
powershell -File tools\replace-mode-trial.ps1  # hide mode: Explorer keeps running, its taskbar is hidden; restored on exit
```

`launch-plasmashell.cmd` starts the D-Bus session, `kfenetre-globalaccel`, the tray watcher and host, and plasmashell. If something goes wrong in hide mode and the taskbar does not come back, create `%LOCALAPPDATA%\kfenetre\restore-explorer.flag`, or just start `explorer.exe`.

Logs: `%LOCALAPPDATA%\kfenetre\logs\` (one file per plasmashell run) and `%LOCALAPPDATA%\kfenetre\replace-trial.log`. Extra logging rules can be appended with `KFENETRE_EXTRA_LOG`; never enable `qt.qml*`, it floods the log and freezes the shell.

## Pitfalls

- Do not set `QT_STYLE_OVERRIDE` for plasmashell (it breaks every QML applet); `tools\run-kapp.cmd` sets `windowsvista` for apps like Dolphin only.
- Stale `CMakeCache.txt` in a work tree must be deleted when flipping options.
- Disk fills up quickly; clean old build trees under `C:\CraftRoot\build` when done.
- More background: [m1-port-log.md](m1-port-log.md), [known-issues.md](known-issues.md).

## Packages and CI

- `tools/package.ps1` stages a relocatable runtime (only the DLL closure of the shell and apps, not Craft's clang/python) and writes `KFenetre-<ver>.zip`; `installer/install.ps1` / `uninstall.ps1` install it per user (no admin, no HKLM). `installer/kfenetre.iss` builds `KFenetre-<ver>-setup.exe` with Inno Setup.
- `.github/workflows/package.yml` runs `tools/ci-build.ps1`: Craft bootstrap, overlays, patched builds in the order of section 3, helpers, then both packages. It is **untested on a fresh runner** (Plasma from source takes hours; run it manually with *workflow_dispatch* first). Pushing a `v*` tag attaches the artifacts to a release.
