param([string]$Dest = $PSScriptRoot, [switch]$RemoveUserData)
Get-Process plasmashell, kfenetre-tray, kfenetre-globalaccel, dbus-daemon -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($Dest, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force
if (-not (Get-Process explorer -ErrorAction SilentlyContinue)) { Start-Process explorer }
Remove-Item -Recurse -Force (Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs\KFenetre") -ErrorAction SilentlyContinue
if ($RemoveUserData) { Remove-Item -Recurse -Force "$env:LOCALAPPDATA\kfenetre", "$env:LOCALAPPDATA\applications", "$env:LOCALAPPDATA\menus" -ErrorAction SilentlyContinue }
Start-Process cmd -ArgumentList "/c ping -n 3 127.0.0.1 >nul & rmdir /s /q `"$Dest`"" -WindowStyle Hidden
Write-Host "Removed $Dest (user settings kept unless -RemoveUserData)."
