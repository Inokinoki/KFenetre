<#
 Stage a relocatable KFenetre runtime from a Craft tree and zip it.
   powershell -File tools\package.ps1 [-CraftRoot C:\CraftRoot] [-Out dist] [-Version 0.1.0]
 Layout produced (dist\KFenetre-<ver>\):  runtime\ (bin, plugins, qml, data...), tools\ (launchers), install.ps1, uninstall.ps1
 Only the DLL closure of the shell/apps is copied from <Craft>\bin (Craft's bin also holds clang/llvm/python: ~3 GB of dev tools).
#>
param([string]$CraftRoot = "C:\CraftRoot", [string]$Out = "dist", [string]$Version = "0.1.0", [switch]$NoZip)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$stage = Join-Path (Resolve-Path -LiteralPath (New-Item -ItemType Directory -Force $Out)) "KFenetre-$Version"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
$rt = Join-Path $stage "runtime"
New-Item -ItemType Directory -Force $rt, "$stage\tools" | Out-Null

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Collections.Generic; using System.Text;
public static class PeImports {
  public static List<string> Get(string path) {
    var r = new List<string>();
    try {
      using (var f = new BinaryReader(File.OpenRead(path))) {
        f.BaseStream.Seek(0x3c, SeekOrigin.Begin); int pe = f.ReadInt32();
        f.BaseStream.Seek(pe + 4, SeekOrigin.Begin);
        f.ReadUInt16(); int nsec = f.ReadUInt16(); f.BaseStream.Seek(12, SeekOrigin.Current);
        int optSize = f.ReadUInt16(); f.ReadUInt16();
        long opt = f.BaseStream.Position; int magic = f.ReadUInt16();
        int ddOff = magic == 0x20b ? 112 : 96;
        f.BaseStream.Seek(opt + ddOff + 8, SeekOrigin.Begin); uint impRva = f.ReadUInt32();
        if (impRva == 0) return r;
        long secs = opt + optSize; var va = new uint[nsec]; var vs = new uint[nsec]; var raw = new uint[nsec];
        for (int i = 0; i < nsec; i++) { f.BaseStream.Seek(secs + i*40 + 8, SeekOrigin.Begin); vs[i] = f.ReadUInt32(); va[i] = f.ReadUInt32(); f.ReadUInt32(); raw[i] = f.ReadUInt32(); }
        Func<uint,long> off = rva => { for (int i = 0; i < nsec; i++) if (rva >= va[i] && rva < va[i] + Math.Max(vs[i], 1u)) return raw[i] + (rva - va[i]); return -1; };
        long p = off(impRva);
        while (p >= 0) {
          f.BaseStream.Seek(p + 12, SeekOrigin.Begin); uint nameRva = f.ReadUInt32(); if (nameRva == 0) break;
          long no = off(nameRva); if (no < 0) break;
          f.BaseStream.Seek(no, SeekOrigin.Begin); var sb = new StringBuilder(); int c; while ((c = f.ReadByte()) > 0) sb.Append((char)c);
          r.Add(sb.ToString()); p += 20;
        }
      }
    } catch { }
    return r;
  }
}
'@

$bin = Join-Path $CraftRoot "bin"
$binFiles = @{}
Get-ChildItem $bin -File | ForEach-Object { $binFiles[$_.Name.ToLowerInvariant()] = $_.FullName }

# roots: runtime executables plus every plugin / QML module DLL
$exeRoots = '^(plasmashell|dolphin|systemsettings|kfenetre-.*|dbus-.*|kioworker|kioexec|kiod6|kded6|kbuildsycoca6|kcmshell6|kquitapp6|kreadconfig6|kwriteconfig6|kpackagetool6|kglobalacceld|kactivitymanagerd|kmimetypefinder6|update-mime-database|qdbus|kdialog|kstart|ksvgtopng6|krunner|kdeinit.*|kf6-.*|kconf_update.*)\.exe$'
$roots = @()
$roots += Get-ChildItem $bin -File -Filter *.exe | Where-Object { $_.Name -match $exeRoots } | ForEach-Object FullName
foreach ($d in "plugins", "qml") {
    $p = Join-Path $CraftRoot $d
    if (Test-Path $p) { $roots += Get-ChildItem $p -Recurse -File -Filter *.dll | ForEach-Object FullName }
}
$keep = New-Object 'System.Collections.Generic.HashSet[string]'
$queue = New-Object System.Collections.Generic.Queue[string]
foreach ($r in $roots) { $queue.Enqueue($r) }
$seen = New-Object 'System.Collections.Generic.HashSet[string]'
while ($queue.Count) {
    $f = $queue.Dequeue()
    if (-not $seen.Add($f.ToLowerInvariant())) { continue }
    if ($f.StartsWith($bin, [StringComparison]::OrdinalIgnoreCase)) { [void]$keep.Add($f) }
    foreach ($dep in [PeImports]::Get($f)) {
        $k = $dep.ToLowerInvariant()
        if ($binFiles.ContainsKey($k)) { $queue.Enqueue($binFiles[$k]) }
    }
}
Write-Host "bin: $($keep.Count) files in the dependency closure"
New-Item -ItemType Directory -Force "$rt\bin" | Out-Null
foreach ($f in $keep) { Copy-Item -LiteralPath $f -Destination "$rt\bin\" }
# non-binary runtime data next to the executables
foreach ($pat in "*.bat", "*.conf", "*.manifest") { Get-ChildItem $bin -File -Filter $pat -ErrorAction SilentlyContinue | Copy-Item -Destination "$rt\bin\" }

function Copy-Tree($rel, [string[]]$exclude = @()) {
    $src = Join-Path $CraftRoot $rel
    if (-not (Test-Path $src)) { return }
    $dst = Join-Path $rt $rel
    New-Item -ItemType Directory -Force $dst | Out-Null
    $xd = @(); foreach ($e in $exclude) { $xd += "/XF"; $xd += $e }
    robocopy $src $dst /E /NFL /NDL /NJH /NJS /NP /XF *.pdb *.lib *.exp *.ilk *.obj | Out-Null
}
Copy-Tree "bin\data"
Copy-Tree "plugins"
Copy-Tree "qml"
Copy-Tree "translations"
Copy-Tree "libexec"
foreach ($s in "fonts", "locale", "qt6", "poppler") { Copy-Tree "share\$s" }
foreach ($e in "dbus-1", "xdg", "ssl", "xml") { Copy-Tree "etc\$e" }
if (Test-Path "$CraftRoot\bin\kconf_update_bin") { Copy-Tree "bin\kconf_update_bin" }

Copy-Item "$repo\tools\*.cmd", "$repo\tools\*.ps1" "$stage\tools\" -Exclude probe-*.ps1, package.ps1, ci-build.ps1
Copy-Item "$repo\installer\install.ps1", "$repo\installer\uninstall.ps1" $stage
Copy-Item "$repo\README.md", "$repo\LICENSES" $stage -Recurse -ErrorAction SilentlyContinue
$size = (Get-ChildItem $stage -Recurse -File | Measure-Object Length -Sum).Sum / 1MB
Write-Host ("staged {0:N0} MB in {1}" -f $size, $stage)
if (-not $NoZip) {
    $zip = "$stage.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
    Write-Host ("zip: {0} ({1:N0} MB)" -f $zip, ((Get-Item $zip).Length / 1MB))
}
