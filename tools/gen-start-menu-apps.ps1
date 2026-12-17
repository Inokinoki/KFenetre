# LEGACY: superseded by kfenetre-appsync.exe (also lists Store/UWP apps). Kept as a fallback for trees built without it.
# Generates freedesktop .desktop entries from the Windows Start Menu so the Plasma
# application launcher (kickoff / KService) has applications to show.
# Output: %LOCALAPPDATA%\applications\kfenetre-*.desktop, icons in %LOCALAPPDATA%\kfenetre\icons,
#         %LOCALAPPDATA%\menus\applications.menu (flat menu: all apps).
# Idempotent: stale kfenetre-*.desktop files are removed first.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$apps  = Join-Path $env:LOCALAPPDATA 'applications'
$icons = Join-Path $env:LOCALAPPDATA 'kfenetre\icons'
$menus = Join-Path $env:LOCALAPPDATA 'menus'
New-Item -ItemType Directory -Force $apps,$icons,$menus | Out-Null
Get-ChildItem $apps -Filter 'kfenetre-*.desktop' -ErrorAction SilentlyContinue | Remove-Item -Force

$roots = @("$env:ProgramData\Microsoft\Windows\Start Menu\Programs",
           "$env:APPDATA\Microsoft\Windows\Start Menu\Programs")
$sh = New-Object -ComObject WScript.Shell
$seen = @{}
$n = 0
foreach ($r in $roots) {
  if (-not (Test-Path $r)) { continue }
  foreach ($f in Get-ChildItem $r -Recurse -Filter *.lnk -ErrorAction SilentlyContinue) {
    $name = $f.BaseName
    if ($name -match 'uninstall|卸载' -or $seen.ContainsKey($name.ToLower())) { continue }
    $lnk = $sh.CreateShortcut($f.FullName)
    $t = $lnk.TargetPath
    if (-not $t -or -not (Test-Path $t) -or $t -notmatch '\.(exe|bat|cmd)$') { continue }
    $seen[$name.ToLower()] = 1
    $slug = ($name -replace '[^A-Za-z0-9]+','-').Trim('-').ToLower()
    if (-not $slug) { $slug = "app$n" }
    $icon = ''
    try {
      $ico = [System.Drawing.Icon]::ExtractAssociatedIcon($t)
      $png = Join-Path $icons "$slug.png"
      $ico.ToBitmap().Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
      $icon = $png -replace '\\','/'
    } catch {}
    $tq = '"' + ($t -replace '\\','/') + '"'
    $args = $lnk.Arguments
    $exec = if ($args) { "$tq $args" } else { $tq }
    $wd = $lnk.WorkingDirectory
    $lines = @('[Desktop Entry]','Type=Application',"Name=$name","Exec=$exec",
               "Icon=$icon",'Categories=Application;','Terminal=false')
    if ($wd) { $lines += "Path=$($wd -replace '\\','/')" }
    [IO.File]::WriteAllText((Join-Path $apps "kfenetre-$slug.desktop"), (($lines -join "`n") + "`n"),
                            (New-Object Text.UTF8Encoding $false))
    $n++
  }
}
$menu = @'
<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd">
<Menu>
  <Name>Applications</Name>
  <Directory>kfenetre-applications.directory</Directory>
  <AppDir>@APPS@</AppDir>
  <AppDir>@CRAFT@</AppDir>
  <DefaultDirectoryDirs/>
  <Include><All/></Include>
</Menu>
'@
# Qt's ApplicationsLocation on Windows is the Start Menu, so name our dir explicitly.
$craft = if ($env:CRAFTROOT) { $env:CRAFTROOT } elseif (Test-Path "$PSScriptRoot\..\runtime\bin") { (Resolve-Path "$PSScriptRoot\..\runtime").Path } else { 'C:\CraftRoot' }
$menu = $menu.Replace('@APPS@', ($apps -replace '\\','/')).Replace('@CRAFT@', ("$craft\bin\data\applications" -replace '\\','/'))
[IO.File]::WriteAllText((Join-Path $menus 'applications.menu'), $menu, (New-Object Text.UTF8Encoding $false))
"Generated $n application entries in $apps"
