@echo off
rem Starts the KFenetre global shortcut daemon (needs to be in the same session/D-Bus as plasmashell).
set CRAFTROOT=C:\CraftRoot
set PATH=%CRAFTROOT%\bin;%CRAFTROOT%\dev-utils\bin;%PATH%
set QT_PLUGIN_PATH=%CRAFTROOT%\plugins
set XDG_DATA_DIRS=%CRAFTROOT%\bin\data;%CRAFTROOT%\share
start "" /b "%CRAFTROOT%\bin\kfenetre-globalaccel.exe"
