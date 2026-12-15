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
function Step($msg) { $script:tail.Clear(); Write-Host "::group::$msg" }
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

# No unit tests for KDE packages: they only add build time and some need Qt modules the cache lacks (e.g. krunner autotests)
$bs = "$CraftRoot\etc\BlueprintSettings.ini"
if (-not (Select-String -Path $bs -Pattern '^\[kde\]\s*$' -Quiet)) { Add-Content $bs "`n[kde]`nbuildTests = False`n" }

function Invoke-Craft {
    craft --ci-mode @args 2>&1 | Capture
    if ($LASTEXITCODE) { throw "craft $($args -join ' ') failed ($LASTEXITCODE)" }
}

# ---- 2. blueprint overlays ------------------------------------------------------------------------------------------
Step "Blueprint overlays"
$bp = "$CraftRoot\etc\blueprints\locations\craft-blueprints-kde"
Copy-Item -Recurse -Force "$repo\craft\blueprints\kde\*" "$bp\kde"
# small edits to upstream blueprints (Windows platform flags, dropped kwin/kauth deps, KUserFeedback off)
git -C $bp apply --whitespace=nowarn "$repo\craft\blueprints\blueprint-edits.patch"
if ($LASTEXITCODE) { throw "blueprint-edits.patch does not apply to the current blueprints" }
# reconstructed KStatusNotifierItem D-Bus interface XMLs (not in the Windows cache)
New-Item -ItemType Directory -Force "$CraftRoot\bin\data\dbus-1\interfaces" | Out-Null
Copy-Item -Force "$repo\craft\overlay-files\dbus-interfaces\*.xml" "$CraftRoot\bin\data\dbus-1\interfaces\"
EndStep

# ---- 3. packages from cache (everything that needs no patch) ---------------------------------------------------------
# ---- 3. patched packages, in dependency order (kconfig/kglobalaccel first: nothing may pull them in unpatched) ------------------------------------------------------------------------
$patch = "C:\Program Files\Git\usr\bin\patch.exe"
$builds = @(
    @{ pkg = "kconfig";                 target = $FrameworksTarget; patches = @("0010") },
    @{ pkg = "kglobalaccel";            target = $FrameworksTarget; patches = @("0001") },
    @{ pkg = "kstatusnotifieritem";     target = $FrameworksTarget; patches = @("0012") },
    @{ pkg = "libplasma";               target = $PlasmaTarget;     patches = @("0002", "0009") },
    @{ pkg = "krunner";                 target = $FrameworksTarget; patches = @("0014") },
    @{ pkg = "plasma-activities-stats"; target = $PlasmaTarget;     patches = @("0004") },
    @{ pkg = "plasma5support";          target = $PlasmaTarget;     patches = @("0005") },
    @{ pkg = "kactivitymanagerd";       target = $PlasmaTarget;     patches = @("0006") },
    @{ pkg = "kglobalacceld";           target = $PlasmaTarget;     patches = @("0008") },
    @{ pkg = "plasma-workspace";        target = $PlasmaTarget;     patches = @("0003", "0011", "0013", "0015", "0016") },
    @{ pkg = "plasma-desktop";          target = $PlasmaTarget;     patches = @("0007") }
)
function Build-Patched($b) {
    Step "Build $($b.pkg) $($b.target)"
    # dependencies first (from the cache, or from source for the patched packages built earlier in this list)
    Invoke-Craft --install-deps --target $b.target $b.pkg
    Invoke-Craft --no-cache --target $b.target --fetch --unpack $b.pkg
    $work = Get-ChildItem "$CraftRoot\build" -Recurse -Directory -Depth 5 -Filter $b.pkg |
        ForEach-Object { Get-ChildItem "$($_.FullName)\work" -Directory -Filter "$($b.pkg)-*" -ErrorAction SilentlyContinue } | Select-Object -First 1
    if (-not $work) { throw "work tree for $($b.pkg) not found" }
    foreach ($n in $b.patches) {
        $p = (Get-ChildItem "$repo\patches\upstream" -Filter "$n-*.patch").FullName
        Write-Host "applying $p in $($work.FullName)"
        # Some patches were generated against a tree without tooling dotfiles (.clang-format, .vim-template:cpp ...);
        # those sections would "create" files that already exist (or have invalid Windows names): drop them.
        $text = [IO.File]::ReadAllText($p)
        $sections = [regex]::Split($text, '(?m)^(?=diff )')
        $kept = $sections | Where-Object { $_ -notmatch '^diff [^\n]* a/(?:[^/\n]+/)*\.[^/\n]*\s' }
        $tmp = Join-Path $env:TEMP "kf-$n.patch"
        [IO.File]::WriteAllText($tmp, ($kept -join ''), (New-Object Text.UTF8Encoding $false))
        & $patch -p1 --binary -N -d $work.FullName -i $tmp
        if ($LASTEXITCODE) { throw "patch $n failed for $($b.pkg)" }
    }
    Invoke-Craft --target $b.target --configure --make --install --qmerge $b.pkg
    EndStep}
$early = $builds | Select-Object -First 2
$later = $builds | Select-Object -Skip 2
foreach ($b in $early) { Build-Patched $b }

# ---- 4. extra prebuilt dependencies that the (modified) blueprints do not pull in by themselves -------------------------
Step "Extra dependencies from the binary cache"
# craft/preinstall.txt = every Qt/KF6 package installed on the dev PC (minus the ones we build from patched source)
$pre = Get-Content "$repo\craft\preinstall.txt" | Where-Object { $_ -and $_ -notmatch '^#' }
Invoke-Craft @pre
# KDE Plasma/application packages that plasma-workspace needs but its blueprint does not list
Invoke-Craft kde/plasma/plasma-activities kde/plasma/knighttime kde/unreleased/kirigami-addons kde/applications/libkexiv2
EndStep

foreach ($b in $later) { Build-Patched $b }
# Applications (their dependencies are all installed by now)
Step "Dolphin and System Settings"; Invoke-Craft kde/frameworks/tier2/kauth; Invoke-Craft dolphin systemsettings; EndStep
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
# kfenetre-session (watchdog / hide mode / recovery hotkey), kfenetre-ctl and kfenetre-appsync come from the repository's own CMake build
cmake -S $repo -B "$repo\build\repo" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DKFENETRE_BUILD_TESTS=ON
cmake --build "$repo\build\repo"
if ($LASTEXITCODE) { throw "build of kfenetre-session / kfenetre-ctl failed" }
ctest --test-dir "$repo\build\repo" --output-on-failure
if ($LASTEXITCODE) { throw "unit tests failed" }
Copy-Item "$repo\build\repo\src\session\kfenetre-session.exe", "$repo\build\repo\src\tools\kfenetre-ctl\kfenetre-ctl.exe", "$repo\build\repo\src\apps\kfenetre-appsync.exe" "$CraftRoot\bin\" -Force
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
