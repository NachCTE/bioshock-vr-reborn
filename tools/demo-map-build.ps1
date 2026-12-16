# demo-map-build.ps1 - rebuild the developer test map VRTest.bsm from tools\demo-map\VRTest.t3d.
#
#   .\tools\demo-map-build.ps1              # -> build\demo-map\VRTest.unr + VRTest.bsm
#   .\tools\demo-map-build.ps1 -KeepEditor  # leave the editor open on the map afterwards
#
# Needs the Unofficial BioShock SDK 0.2.0 with the Legacy target set up (docs\MODDING_SDKS.md);
# its folder comes from the local tool file (tools\tool-paths.ps1 -Set bs_sdk=<folder>).
# Starts its own UnrealEd -edserver, drives it with edctl over that editor's own pipe, bakes
# INLINE (one .bsm, the bulk catalog untouched) and checks the result with UCC BioCheckPackage.
# The map is a DEV tool: tools\install.ps1 -DemoMap puts it in the game, package.ps1 never ships it.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
param(
    [string]$OutDir = "",
    [switch]$KeepEditor
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "lib\tool-paths.ps1")

$sdk = Get-BvrTool bs_sdk
$sys = Join-Path $sdk "Legacy\System"
$edctl = Join-Path $sys "edctl.exe"
$t3d = Join-Path $PSScriptRoot "demo-map\VRTest.t3d"
if (-not $OutDir) { $OutDir = Join-Path $repo "build\demo-map" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$unr = Join-Path $OutDir "VRTest.unr"
$bsm = Join-Path $OutDir "VRTest.bsm"

# The editor must run from its System folder; -edserver also opens the pipe bioed-<pid>,
# so this script talks to its own editor even when another one is open.
$ed = Start-Process (Join-Path $sys "UnrealEd.exe") -ArgumentList "-edserver" -WorkingDirectory $sys -PassThru
function Invoke-Edctl([string[]]$EdArgs, [int]$Timeout = 120) {
    $out = & $edctl --pid $ed.Id --timeout $Timeout @EdArgs 2>&1
    return @{ code = $LASTEXITCODE; text = ($out -join "`n") }
}
try {
    $deadline = (Get-Date).AddMinutes(5)
    do {
        Start-Sleep -Seconds 2
        if ($ed.HasExited) { throw "UnrealEd exited during start-up; see $sys\Editor.log" }
        $r = Invoke-Edctl @("exec", "BIO PING") 10
    } while ($r.code -ne 0 -and (Get-Date) -lt $deadline)
    if ($r.code -ne 0) { throw "UnrealEd did not answer BIO PING within 5 minutes" }

    # One stage per file line; edctl run stops at the first ERR. A bake takes minutes.
    $r = "MAP NEW`nBIO IMPORT FILE=`"$t3d`"" | & $edctl --pid $ed.Id --timeout 600 run - 2>&1
    $code = $LASTEXITCODE
    $r | Write-Output
    if ($code -ne 0) { throw "edctl import failed (exit $code)" }

    # The spawning manager lives in the LevelInfo, which a T3D import cannot reach, and the
    # LevelInfo's name differs per session: read it, then give the splicer its spawn zone.
    # bDontSpawnAIs holds the splicer back at level start (SpawnInitialAIs does nothing while it
    # is set), so every run starts alike; the developer kit's `vrtest spawn` brings it in.
    $li = Invoke-Edctl @("exec", "BIO ACTORS CLASS=LevelInfo")
    if ($li.text -notmatch "(?m)^(LevelInfo\d+)\t") { throw "no LevelInfo in the new map:`n$($li.text)" }
    $level = $Matches[1]
    $cmds = @(
        "BIO NEW $level SpawningManager CLASS=SpawningManager",
        "BIO NEW SpawningManager0 SpawningZones CLASS=SpawnZoneInfo",
        "BIO SET SpawningManager0.SpawnZoneInfo0 SpawnZoneName=VRTest bAggressorRepopulationEnabled=False",
        "BIO SET SpawningManager0 AIArchetypeNames=(ToastyMelee) bDontSpawnAIs=True",
        "BIO BUILD",
        "BIO MAPCHECK",
        "MAP SAVE FILE=`"$unr`"",
        "MAP SAVE FILE=`"$bsm`" BAKE=1 LEVELNAME=`"VRTest`""
    )
    $r = $cmds -join "`n" | & $edctl --pid $ed.Id --timeout 1800 run - 2>&1
    $code = $LASTEXITCODE
    $r | Write-Output
    if ($code -ne 0) { throw "edctl run failed (exit $code)" }

    $warn = Invoke-Edctl @("exec", "BIO LOG 2000 FIND=`"Bake: WARNING`"")
    if ($warn.text -match "(?m)^[^#\r\n].*Bake: WARNING") { throw "the bake reported warnings:`n$($warn.text)" }
    $spawn = Invoke-Edctl @("exec", "BIO LOG 2000 FIND=`"registered vrtSplicer`"")
    if ($spawn.text -notmatch "spawn zone 'VRTest'") { throw "the bake did not register the splicer:`n$($spawn.text)" }
} finally {
    if (-not $KeepEditor -and -not $ed.HasExited) { Stop-Process -Id $ed.Id }
}

if (-not (Test-Path $bsm) -or (Get-Item $bsm).Length -eq 0) { throw "no baked map at $bsm" }
Push-Location $sys
try { & (Join-Path $sys "UCC.exe") BioCheckPackage $bsm; $check = $LASTEXITCODE } finally { Pop-Location }
if ($check -ne 0) { throw "UCC BioCheckPackage failed for $bsm" }
Write-Output ("VRTest.bsm: {0:N1} MB at {1}" -f ((Get-Item $bsm).Length / 1MB), $bsm)
