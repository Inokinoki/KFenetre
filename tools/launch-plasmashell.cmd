@echo off
rem KFenetre companion-mode launcher: runs Craft-built plasmashell next to Explorer.
rem Stop it with: taskkill /im plasmashell.exe /f   (Explorer is never touched.)
set CRAFTROOT=C:\CraftRoot
set PATH=%CRAFTROOT%\bin;%CRAFTROOT%\dev-utils\bin;%PATH%
set QT_PLUGIN_PATH=%CRAFTROOT%\plugins
set QML_IMPORT_PATH=%CRAFTROOT%\qml
set QML2_IMPORT_PATH=%CRAFTROOT%\qml
set XDG_DATA_DIRS=%CRAFTROOT%\bin\data;%CRAFTROOT%\share
set KFENETRE_MODE=companion
set QSG_RHI_PREFER_SOFTWARE_RENDERER=1
set "QT_FORCE_STDERR_LOGGING=1"
set "QT_ASSUME_STDERR_HAS_CONSOLE=1"
set "QT_LOGGING_TO_CONSOLE=1"
set "QT_LOGGING_RULES=*.debug=false;kde.plasmashell.debug=true;kf.plasma.quick.debug=true"
rem global shortcut daemon (host for KGlobalAccelD)
tasklist /fi "imagename eq kfenetre-globalaccel.exe" | find /i "kfenetre-globalaccel.exe" >nul || start "" /b "%CRAFTROOT%\bin\kfenetre-globalaccel.exe"
"%CRAFTROOT%\bin\plasmashell.exe" > C:\Users\Inoki\craft-bootstrap\kf-launch.log 2>&1
