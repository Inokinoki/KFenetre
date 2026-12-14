<#
 Build the KFenetre runtime from scratch with Craft and produce the packages (used by .github/workflows/package.yml,
 runnable locally on a clean machine too).  UNTESTED end to end on a fresh runner: expect to iterate on the first CI runs.
   powershell -File tools\ci-build.ps1 [-CraftRoot C:\CraftRoot] [-Version 0.1.0] [-Abi windows-cl-msvc2022-x86_64]
#>
param(
    [string]$CraftRoot = "C:\CraftRoot",
    [string]$Version = "0.1.0",
    [string]$Abi = "windows-cl-msvc2026-x86_64",
    [string]$PlasmaTarget = "6.8.3",
    [string]$FrameworksTarget = "6.32.0"
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$env:KF_IGNORE_PLATFORM_CHECK = "ON"

$script:tail = New-Object System.Collections.Generic.Queue[string]
function Capture { process { $l = "$_"; Write-Host $l; $script:tail.Enqueue($l); if ($script:tail.Count -gt 25) { [void]$script:tail.Dequeue() } } }
function Step($msg) { Write-Host "::group::$msg" }
function EndStep() { Write-Host "::endgroup::" }

try {
# ---- 1. Craft ------------------------------------------------------------------------------------------------------
if (-not (Test-Path "$CraftRoot\craft\craftenv.ps1")) {
    Step "Bootstrap Craft"
    $boot = Join-Path $env:TEMP "CraftBootstrap.py"
    Invoke-WebRequest "https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py" -OutFile $boot
    # The bootstrap defaults to msvc2022 (+ MinSizeRel), for which KDE publishes no binary cache; select msvc2026 /
    # RelWithDebInfo *before* its own first `craft` call (the ABI cannot be changed afterwards without redoing it).
    $src = Get-Content $boot -Raw
    $src = $src -replace '(?m)^(\s*)\("msvc2022", "cl"\),\s*$', '$1("msvc2026", "cl"),'
    $src = $src -replace '(?m)^(\s*)boot\.setSettingsValue\("ShortPath"', ('$1boot.setSettingsValue("Compile", "BuildType", "RelWithDebInfo")' + "`n" + '$1boot.setSettingsValue("ShortPath"')
    if ($src -notmatch 'msvc2026", "cl"\),\s*\n\s*returnDefaultWithoutPrompt') { throw "CraftBootstrap.py layout changed: cannot select msvc2026" }
    Set-Content $boot $src -NoNewline
    python $boot --prefix $CraftRoot --use-defaults 2>&1 | Capture
    if ($LASTEXITCODE) { throw "Craft bootstrap failed" }
    EndStep
}
$settings = "$CraftRoot\etc\CraftSettings.ini"
(Get-Content $settings) -replace '^#?\s*ABI\s*=.*', "ABI = $Abi" | Set-Content $settings
# KDE's binary cache only exists for msvc2026 + RelWithDebInfo/Release (not msvc2022 / MinSizeRel)
(Get-Content $settings) -replace '^#?\s*BuildType\s*=.*', 'BuildType = RelWithDebInfo' | Set-Content $settings
# craftenv.ps1 starts with `cls`, which throws "The handle is invalid" without a console (CI)
Set-Alias -Name cls -Value Out-Null -Force -Option AllScope -Scope Global
. "$CraftRoot\craft\craftenv.ps1" *> $null

function Invoke-Craft {
    craft --ci-mode @args 2>&1 | Capture
    if ($LASTEXITCODE) { throw "craft $($args -join ' ') failed ($LASTEXITCODE)" }
}

# ---- 2. blueprint overlays ------------------------------------------------------------------------------------------
Step "Blueprint overlays"
$bp = "$CraftRoot\etc\blueprints\locations\craft-blueprints-kde"
Copy-Item -Recurse -Force "$repo\craft\blueprints\kde\*" $bp
Copy-Item -Recurse -Force "$repo\craft\overlay-files\*" $bp -ErrorAction SilentlyContinue
# plasma-workspace: KUserFeedback enables a shell file that does not compile with MSVC
$pw = "$bp\kde\plasma\plasma-workspace\plasma-workspace.py"
if ((Get-Content $pw -Raw) -notmatch 'KF6UserFeedback') {
    (Get-Content $pw -Raw) -replace '(class Package\(CMakePackageBase\):\s*\n\s*def __init__\(self\):\s*\n\s*CMakePackageBase.__init__\(self\)\s*\n)', "`$1        self.subinfo.options.configure.args += `"-DCMAKE_DISABLE_FIND_PACKAGE_KF6UserFeedback=ON `"`n" | Set-Content $pw -NoNewline
}
EndStep

# ---- 3. packages from cache (everything that needs no patch) ---------------------------------------------------------
Step "Dependencies from the binary cache"
Invoke-Craft --install-deps dolphin systemsettings
EndStep

# ---- 4. patched packages, in dependency order ------------------------------------------------------------------------
$patch = "C:\Program Files\Git\usr\bin\patch.exe"
$builds = @(
    @{ pkg = "kglobalaccel";            target = $FrameworksTarget; patches = @("0001") },
    @{ pkg = "kconfig";                 target = $FrameworksTarget; patches = @("0010") },
    @{ pkg = "kstatusnotifieritem";     target = $FrameworksTarget; patches = @("0012") },
    @{ pkg = "libplasma";               target = $PlasmaTarget;     patches = @("0002", "0009") },
    @{ pkg = "plasma-activities-stats"; target = $PlasmaTarget;     patches = @("0004") },
    @{ pkg = "plasma5support";          target = $PlasmaTarget;     patches = @("0005") },
    @{ pkg = "kactivitymanagerd";       target = $PlasmaTarget;     patches = @("0006") },
    @{ pkg = "kglobalacceld";           target = $PlasmaTarget;     patches = @("0008") },
    @{ pkg = "plasma-workspace";        target = $PlasmaTarget;     patches = @("0003", "0011", "0013") },
    @{ pkg = "plasma-desktop";          target = $PlasmaTarget;     patches = @("0007") }
)
foreach ($b in $builds) {
    Step "Build $($b.pkg) $($b.target)"
    Invoke-Craft --no-cache --target $b.target --fetch --unpack $b.pkg
    $work = Get-ChildItem "$CraftRoot\build" -Recurse -Directory -Depth 5 -Filter $b.pkg |
        ForEach-Object { Get-ChildItem "$($_.FullName)\work" -Directory -Filter "$($b.pkg)-*" -ErrorAction SilentlyContinue } | Select-Object -First 1
    if (-not $work) { throw "work tree for $($b.pkg) not found" }
    foreach ($n in $b.patches) {
        $p = (Get-ChildItem "$repo\patches\upstream" -Filter "$n-*.patch").FullName
        Write-Host "applying $p in $($work.FullName)"
        & $patch -p1 --binary -d $work.FullName -i $p
        if ($LASTEXITCODE) { throw "patch $n failed for $($b.pkg)" }
    }
    Invoke-Craft --target $b.target --configure --make --install --qmerge $b.pkg
    EndStep
}
# Not patched but built from the overlays
foreach ($pkg in "kauth", "krunner", "breeze-icons", "knighttime") { Step "Build $pkg"; Invoke-Craft $pkg; EndStep }

# ---- 5. helper processes ---------------------------------------------------------------------------------------------
Step "kfenetre helpers"
foreach ($p in "globalaccel", "tray") {
    cmake -S "$repo\src\$p" -B "$repo\build\$p" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DCMAKE_PREFIX_PATH=$CraftRoot"
    cmake --build "$repo\build\$p"
    if ($LASTEXITCODE) { throw "build of kfenetre-$p failed" }
    Copy-Item "$repo\build\$p\kfenetre-$p.exe" "$CraftRoot\bin\" -Force
}
EndStep

# ---- 6. packages -----------------------------------------------------------------------------------------------------
Step "Package"
$out = Join-Path $repo "dist"
& "$PSScriptRoot\package.ps1" -CraftRoot $CraftRoot -Out $out -Version $Version
$stage = Join-Path $out "KFenetre-$Version"
$iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (-not $iscc) { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
& $iscc "/DStage=$stage" "/DVersion=$Version" "/O$out" "$repo\installer\kfenetre.iss"
if ($LASTEXITCODE) { throw "Inno Setup failed" }
EndStep
} catch {
    $msg = $_.Exception.Message + " || last output: " + (($script:tail.ToArray() | ForEach-Object { $_ -replace '[\r\n%]', ' ' }) -join " // ")
    Write-Host "::error title=ci-build failed::$msg"
    if ($env:GITHUB_STEP_SUMMARY) { "## ci-build failed`n$msg" | Out-File -Append $env:GITHUB_STEP_SUMMARY }
    exit 1
}
