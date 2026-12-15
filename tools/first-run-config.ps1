<#
 KFenetre first-run configuration for the Windows Plasma shell (idempotent; backs up what it changes).
 Writes into %LOCALAPPDATA%: kdeglobals (icon theme), plasma-org.kde.plasma.desktop-appletsrc (wallpaper, desktop folder),
 kglobalshortcutsrc (activates the default shortcuts Plasma registered). Run with plasmashell and kfenetre-globalaccel stopped.
#>
param([string]$Wallpaper = "C:/Windows/Web/Wallpaper/Windows/img0.jpg")
$ErrorActionPreference = "Stop"
$dir = $env:LOCALAPPDATA
$bak = Join-Path $dir ("kfenetre-config-backup-" + (Get-Date -Format yyyyMMdd-HHmmss))
New-Item -ItemType Directory -Force $bak | Out-Null
foreach ($f in "kdeglobals","plasma-org.kde.plasma.desktop-appletsrc","kglobalshortcutsrc") {
    if (Test-Path "$dir\$f") { Copy-Item "$dir\$f" $bak }
}

function Set-IniValue([string]$Path, [string]$Section, [string]$Key, [string]$Value) {
    $lines = @(); if (Test-Path $Path) { $lines = [System.IO.File]::ReadAllLines($Path) }
    $out = New-Object System.Collections.Generic.List[string]
    $in = $false; $done = $false; $seen = $false
    foreach ($l in $lines) {
        if ($l -match '^\[(.+)\]\s*$') {
            if ($in -and -not $done) { $out.Add("$Key=$Value"); $done = $true }
            $in = ($Matches[1] -eq $Section); if ($in) { $seen = $true }
        } elseif ($in -and $l -match ("^" + [regex]::Escape($Key) + "=")) { $out.Add("$Key=$Value"); $done = $true; continue }
        $out.Add($l)
    }
    if ($in -and -not $done) { $out.Add("$Key=$Value"); $done = $true }
    if (-not $seen) { if ($out.Count) { $out.Add("") }; $out.Add("[$Section]"); $out.Add("$Key=$Value") }
    [System.IO.File]::WriteAllLines($Path, $out)
}

# icon theme (no KDE platform theme plugin on Windows)
Set-IniValue "$dir\kdeglobals" "Icons" "Theme" "breeze"

# wallpaper + desktop folder on the first folder-view containment (needs a generated layout, i.e. plasmashell ran once)
$applets = "$dir\plasma-org.kde.plasma.desktop-appletsrc"
if (Test-Path $applets) {
    $id = ([System.IO.File]::ReadAllLines($applets) | Select-String -Pattern '^\[Containments\]\[(\d+)\]$' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -First 1)
    $desk = "file:///" + ($env:USERPROFILE -replace '\\','/') + "/Desktop"
    Set-IniValue $applets "Containments][$id][Wallpaper][org.kde.image][General" "Image" "file:///$Wallpaper"
    Set-IniValue $applets "Containments][$id][General" "url" $desk
    $craftRoot = if ($env:CRAFTROOT) { $env:CRAFTROOT } elseif (Test-Path "$PSScriptRoot\..\runtime\bin") { (Resolve-Path "$PSScriptRoot\..\runtime").Path } else { "C:\CraftRoot" }
    $craftApps = ($craftRoot -replace '\\','/') + "/bin/data/applications"
    # pin Dolphin and System Settings (Craft-built) in the task manager
    $lines = [System.IO.File]::ReadAllLines($applets); $cur = $null; $tm = $null
    foreach ($l in $lines) {
        if ($l -match '^\[(Containments\]\[\d+\]\[Applets\]\[\d+)\]$') { $cur = $Matches[1] }
        elseif ($l -eq 'plugin=org.kde.plasma.icontasks' -and $cur) { $tm = $cur; break }
    }
    if ($tm) { Set-IniValue $applets "$tm][Configuration][General" "launchers" "file:///$craftApps/org.kde.dolphin.desktop,file:///$craftApps/systemsettings.desktop" }
} else { Write-Warning "No Plasma layout yet: start plasmashell once, stop it, then re-run for wallpaper/desktop folder." }

# activate default global shortcuts registered by plasmashell (none,<default> -> <default>,<default>)
$sc = "$dir\kglobalshortcutsrc"
if (Test-Path $sc) {
    $lines = [System.IO.File]::ReadAllLines($sc); $sec = ""; $res = New-Object System.Collections.Generic.List[string]
    foreach ($l in $lines) {
        if ($l -match '^\[(.+)\]\s*$') { $sec = $Matches[1] }
        if ($sec -eq "plasmashell" -and $l -match '^([^=]+)=none,([^,]+),(.*)$' -and $Matches[2] -ne "none" -and -not $Matches[1].StartsWith("_k_")) {
            $l = "$($Matches[1])=$($Matches[2]),$($Matches[2]),$($Matches[3])"
        }
        $res.Add($l)
    }
    [System.IO.File]::WriteAllLines($sc, $res)
}
Write-Host "KFenetre first-run config applied. Backup: $bak"
