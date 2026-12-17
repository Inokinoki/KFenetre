@echo off
rem KFenetre companion-mode launcher: runs Craft-built plasmashell next to Explorer.
rem Stop it with: taskkill /im plasmashell.exe /f   (Explorer is never touched.)
if not defined CRAFTROOT set "CRAFTROOT=C:\CraftRoot"
rem packaged layout: <install>\tools next to <install>\runtime
if exist "%~dp0..\runtime\bin\plasmashell.exe" for %%I in ("%~dp0..\runtime") do set "CRAFTROOT=%%~fI"
set PATH=%CRAFTROOT%\bin;%CRAFTROOT%\dev-utils\bin;%PATH%
set QT_PLUGIN_PATH=%CRAFTROOT%\plugins
set QML_IMPORT_PATH=%CRAFTROOT%\qml
set QML2_IMPORT_PATH=%CRAFTROOT%\qml
set XDG_DATA_DIRS=%CRAFTROOT%\bin\data;%CRAFTROOT%\share
if not defined KFENETRE_MODE set KFENETRE_MODE=companion
set QSG_RHI_PREFER_SOFTWARE_RENDERER=1
rem NOTE: do NOT set QT_STYLE_OVERRIDE here: it also hits QtQuick Controls and breaks all QML applets ("module windowsvista is not installed"). Use run-kapp.cmd for Dolphin.
set "QT_FORCE_STDERR_LOGGING=1"
set "QT_ASSUME_STDERR_HAS_CONSOLE=1"
set "QT_LOGGING_TO_CONSOLE=1"
set "QT_LOGGING_RULES=*.debug=false;kde.plasmashell.debug=true;kf.plasma.quick.debug=true%KFENETRE_EXTRA_LOG%"
rem global shortcut daemon (host for KGlobalAccelD)
tasklist /fi "imagename eq kfenetre-globalaccel.exe" | find /i "kfenetre-globalaccel.exe" >nul || start "" /b "%CRAFTROOT%\bin\kfenetre-globalaccel.exe"
rem notification-area host (Shell_TrayWnd -> StatusNotifierItem)
powershell -NoProfile -Command "if(-not (@(Get-CimInstance Win32_Process -Filter \"Name='kfenetre-tray.exe'\")|?{$_.CommandLine -match '--watcher'})){exit 1}" || (start "" /b "%CRAFTROOT%\bin\kfenetre-tray.exe" --watcher & ping -n 3 127.0.0.1 >nul)
powershell -NoProfile -Command "if(-not (@(Get-CimInstance Win32_Process -Filter \"Name='kfenetre-tray.exe'\")|?{$_.CommandLine -notmatch '--watcher'})){exit 1}" || start "" /b "%CRAFTROOT%\bin\kfenetre-tray.exe"
rem app list watcher: keeps the Start Menu / Store .desktop entries and sycoca fresh (single instance via its own mutex)
if exist "%CRAFTROOT%\bin\kfenetre-appsync.exe" start "" /b cmd /c ""%CRAFTROOT%\bin\kfenetre-appsync.exe" --watch >>"%LOCALAPPDATA%\kfenetre\appsync.log" 2>&1"
rem Unique log per run: child apps (Dolphin...) inherit the handle and would block a fixed file next time.
if not exist "%LOCALAPPDATA%\kfenetre\logs" mkdir "%LOCALAPPDATA%\kfenetre\logs"
set "STAMP=%RANDOM%%RANDOM%"
set "KFLOG=%LOCALAPPDATA%\kfenetre\logs\plasmashell-%STAMP%.log"
"%CRAFTROOT%\bin\plasmashell.exe" > "%KFLOG%" 2>&1
