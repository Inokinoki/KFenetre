@echo off
rem Runs a Craft-built KDE app (dolphin, systemsettings, ...) with the same environment as the
rem companion shell, so it joins the same D-Bus session. Usage: run-kapp.cmd <exe> [args]
if not defined CRAFTROOT set "CRAFTROOT=C:\CraftRoot"
rem packaged layout: <install>\tools next to <install>\runtime
if exist "%~dp0..\runtime\bin\plasmashell.exe" for %%I in ("%~dp0..\runtime") do set "CRAFTROOT=%%~fI"
set PATH=%CRAFTROOT%\bin;%CRAFTROOT%\dev-utils\bin;%PATH%
set QT_PLUGIN_PATH=%CRAFTROOT%\plugins
set QML_IMPORT_PATH=%CRAFTROOT%\qml
set QML2_IMPORT_PATH=%CRAFTROOT%\qml
set XDG_DATA_DIRS=%CRAFTROOT%\bin\data;%CRAFTROOT%\share
set QSG_RHI_PREFER_SOFTWARE_RENDERER=1
rem Qt 6.10 windows11 style does not paint Dolphin's item selection (selected labels vanish); windowsvista does.
set QT_STYLE_OVERRIDE=windowsvista
set "QT_FORCE_STDERR_LOGGING=1"
set "QT_ASSUME_STDERR_HAS_CONSOLE=1"
set "QT_LOGGING_TO_CONSOLE=1"
set "QT_LOGGING_RULES=*.debug=false"
set EXE=%1
shift
"%CRAFTROOT%\bin\%EXE%" %1 %2 %3 %4 %5 %6 %7 %8 %9 > "%TEMP%\kapp-%EXE%.log" 2>&1
