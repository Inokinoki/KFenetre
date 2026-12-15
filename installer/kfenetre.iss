; Inno Setup script. Build: iscc installer\kfenetre.iss /DStage=C:\path\to\dist\KFenetre-0.1.0 /DVersion=0.1.0
; (the staged folder is produced by tools\package.ps1 -NoZip)
#ifndef Version
  #define Version "0.1.0"
#endif
#ifndef Stage
  #error Pass /DStage=<staged KFenetre folder>
#endif

[Setup]
AppId={{6B3A1F52-7C0E-4E0B-9A55-4B6D2F1E0C11}
AppName=KFenetre
AppVersion={#Version}
AppPublisher=KFenetre
DefaultDirName={localappdata}\Programs\KFenetre
DefaultGroupName=KFenetre
PrivilegesRequired=lowest
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/max
SolidCompression=yes
OutputBaseFilename=KFenetre-{#Version}-setup
OutputDir=.
UninstallDisplayName=KFenetre (Plasma shell for Windows)
DisableProgramGroupPage=yes

[Files]
Source: "{#Stage}\runtime\*"; DestDir: "{app}\runtime"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#Stage}\tools\*"; DestDir: "{app}\tools"; Flags: recursesubdirs ignoreversion
Source: "{#Stage}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\LICENSES\*"; DestDir: "{app}\LICENSES"; Flags: recursesubdirs ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\KFenetre (companion mode)"; Filename: "{app}\tools\launch-plasmashell.cmd"; WorkingDir: "{app}"; Flags: runminimized
Name: "{group}\KFenetre session (companion, watchdog)"; Filename: "{app}\runtime\bin\kfenetre-session.exe"; Parameters: "--mode companion"; WorkingDir: "{app}"
Name: "{group}\KFenetre session (hide Explorer taskbar, watchdog)"; Filename: "{app}\runtime\bin\kfenetre-session.exe"; Parameters: "--mode hide"; WorkingDir: "{app}"
Name: "{group}\KFenetre status and recovery"; Filename: "cmd.exe"; Parameters: "/k ""{app}\runtime\bin\kfenetre-ctl.exe"" status"; WorkingDir: "{app}"
Name: "{group}\KFenetre (hide Explorer taskbar)"; Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File ""{app}\tools\replace-mode-trial.ps1"""; WorkingDir: "{app}"
Name: "{group}\Restore Explorer taskbar"; Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command ""New-Item -Force '{localappdata}\kfenetre\restore-explorer.flag' | Out-Null; if(-not (Get-Process explorer -EA 0)){{Start-Process explorer}"""
Name: "{group}\Uninstall KFenetre"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\runtime\bin\kfenetre-appsync.exe"; Flags: runhidden; StatusMsg: "Indexing installed apps for the launcher..."; Check: AppSyncExists
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\tools\gen-start-menu-apps.ps1"""; Flags: runhidden; StatusMsg: "Indexing Start Menu apps for the launcher..."; Check: not AppSyncExists

[Code]
function AppSyncExists: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\runtime\bin\kfenetre-appsync.exe'));
end;

[UninstallRun]
; stop only processes that run from this installation (never another Plasma instance), then make sure Explorer is back
Filename: "powershell.exe"; Parameters: "-NoProfile -Command ""Get-Process plasmashell,kfenetre-tray,kfenetre-globalaccel,dbus-daemon,dolphin,systemsettings -EA 0 | Where-Object {{ $_.Path -and $_.Path.StartsWith('{app}', [StringComparison]::OrdinalIgnoreCase) }} | Stop-Process -Force; if(-not (Get-Process explorer -EA 0)){{ Start-Process explorer }}"""; Flags: runhidden
