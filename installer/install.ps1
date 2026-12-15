<#
 Install KFenetre for the current user (no admin rights, nothing under HKLM, Winlogon untouched).
   powershell -ExecutionPolicy Bypass -File install.ps1 [-Dest "$env:LOCALAPPDATA\Programs\KFenetre"]
#>
param([string]$Dest = "$env:LOCALAPPDATA\Programs\KFenetre")
$ErrorActionPreference = "Stop"
$src = $PSScriptRoot
if ((Resolve-Path $src).Path -ne (Resolve-Path -ErrorAction SilentlyContinue $Dest).Path) {
    New-Item -ItemType Directory -Force $Dest | Out-Null
    robocopy "$src\runtime" "$Dest\runtime" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    robocopy "$src\tools" "$Dest\tools" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    Copy-Item "$src\uninstall.ps1", "$src\README.md" $Dest -Force -ErrorAction SilentlyContinue
}
# Start Menu entries
$sm = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs\KFenetre"
New-Item -ItemType Directory -Force $sm | Out-Null
$sh = New-Object -ComObject WScript.Shell
function New-Link($name, $target, $args) {
    $l = $sh.CreateShortcut("$sm\$name.lnk"); $l.TargetPath = $target; $l.Arguments = $args
    $l.WorkingDirectory = $Dest; $l.WindowStyle = 7; $l.Save()
}
$ps = "powershell.exe"
New-Link "KFenetre (companion mode, simple)" "$Dest\tools\launch-plasmashell.cmd" ""
New-Link "KFenetre session (companion, watchdog)" "$Dest\runtime\bin\kfenetre-session.exe" "--mode companion"
New-Link "KFenetre session (hide Explorer taskbar, watchdog)" "$Dest\runtime\bin\kfenetre-session.exe" "--mode hide"
New-Link "KFenetre status and recovery" "$Dest\runtime\bin\kfenetre-ctl.exe" "status"
New-Link "KFenetre (hide Explorer taskbar)" $ps "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$Dest\tools\replace-mode-trial.ps1`""
New-Link "Restore Explorer taskbar" $ps "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command `"New-Item -Force '$env:LOCALAPPDATA\kfenetre\restore-explorer.flag' | Out-Null; if(-not (Get-Process explorer -EA 0)){Start-Process explorer}`""
# first-run: Start Menu apps for the launcher, then default config once plasmashell has written its own
$sync = "$Dest\runtime\bin\kfenetre-appsync.exe"
if (Test-Path $sync) { & $sync } else { & powershell -NoProfile -ExecutionPolicy Bypass -File "$Dest\tools\gen-start-menu-apps.ps1" }  # PowerShell script = fallback
Write-Host "Installed to $Dest."
Write-Host "Start 'KFenetre (companion mode)' from the Start Menu. After the first run, close it and run:"
Write-Host "  powershell -File `"$Dest\tools\first-run-config.ps1`"   (icon theme, wallpaper, pinned apps), then start it again."
Write-Host "Hide-mode is reversible: press Ctrl+Alt+Shift+E (session mode) or use 'Restore Explorer taskbar' to bring the normal taskbar back."
