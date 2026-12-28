# xrsim-selftest.ps1 - is the SIMULATOR healthy?
#
# Run this before debugging anything else. It exercises the runtime with
# xr_hello32, which is a client with no mod in it at all, so a failure here
# means the sim is broken and the mod is not the suspect.
#
# Exit codes mirror xr_hello32's own contract:
#   0  the simulator works
#   1  the SIMULATOR is broken - do not go looking in the mod
#
# Note it uses a SCRATCH directory by default, so a self-test can never clobber
# the state.json of a live game session.
#
# Usage:
#   .\tools\xrsim-selftest.ps1
[CmdletBinding()]
param(
    [switch]$Release,
    [string]$Dir = "$env:LOCALAPPDATA\BioshockVR\xrsim\selftest",
    [switch]$KeepFiles
)

$ErrorActionPreference = 'Stop'
$repo   = Split-Path -Parent $PSScriptRoot
$config = if ($Release) { "RelWithDebInfo" } else { "Debug" }
$hello  = Join-Path $repo "build\src\$config\xr_hello32.exe"

function Fail($msg) {
    Write-Host ""
    Write-Host "SELFTEST FAIL: $msg" -ForegroundColor Red
    Write-Host "The SIMULATED RUNTIME is broken. Do not blame the mod." -ForegroundColor Red
    exit 1
}

if (-not (Test-Path $hello)) { Fail "xr_hello32.exe not found at $hello - run .\tools\build.ps1 first." }

$install = & (Join-Path $PSScriptRoot "xrsim-install.ps1") -Release:$Release -Dir $Dir
Write-Host "testing $($install.Dll)"

$saved  = $env:XR_RUNTIME_JSON
$savedD = $env:BVR_XRSIM_DIR
$savedC = $env:BVR_XRSIM_CONTROLLERS
$savedH = $env:BVR_XRSIM_HEADSET
$savedR = $env:BVR_XRSIM_RUNTIME
# An implicit x64 layer (OBS's mirror, VD's compatibility layer) fails the loader for any
# 32-bit client before the sim is even reached; xr_hello32 has no guard of its own.
. (Join-Path $PSScriptRoot "lib\xr-layers.ps1")
$layerEnv = Disable-BvrUnloadableXrLayers
try {
    $env:XR_RUNTIME_JSON = $install.Manifest
    $env:BVR_XRSIM_DIR   = $Dir
    # 2>&1 under 'Stop' turns the loader's stderr into a terminating error.
    $ErrorActionPreference = 'Continue'
    $env:BVR_XRSIM_CONTROLLERS = $null
    $env:BVR_XRSIM_RUNTIME = $null
    $out = & $hello 2>&1 | Out-String
    $code = $LASTEXITCODE
    $env:BVR_XRSIM_RUNTIME = 'steamvr'
    $outR = & $hello 2>&1 | Out-String
    $env:BVR_XRSIM_RUNTIME = $null
    $env:BVR_XRSIM_CONTROLLERS = 'frame'
    $outF = & $hello --frame 2>&1 | Out-String
    $codeF = $LASTEXITCODE
    $env:BVR_XRSIM_CONTROLLERS = $null
    $outS = & $hello --sync 2>&1 | Out-String
    $codeS = $LASTEXITCODE
    $outPr = & $hello --profile 2>&1 | Out-String
    $codePr = $LASTEXITCODE
    # A boot headset profile sets the system, the view sizes and the FOV from the first
    # instance on; a bad or missing one fails instance creation.
    $headsetIni = Join-Path $Dir "headset-selftest.ini"
    $ini = "[headset]`r`nsystemName=Selftest HMD`r`n" +
           "[left]`r`nwidth=1832`r`nheight=1920`r`nmaxWidth=4096`r`nmaxHeight=4096`r`n" +
           "fovLeft=-52`r`nfovRight=40`r`nfovUp=45`r`nfovDown=-48`r`n" +
           "[right]`r`nwidth=1840`r`nheight=1936`r`nmaxWidth=4096`r`nmaxHeight=4096`r`n" +
           "fovLeft=-40`r`nfovRight=52`r`nfovUp=45`r`nfovDown=-48`r`n"
    Set-Content -Path $headsetIni -Value $ini -NoNewline
    $env:BVR_XRSIM_HEADSET = $headsetIni
    $outP = & $hello 2>&1 | Out-String
    $codeP = $LASTEXITCODE
    $stateP = Get-Content (Join-Path $Dir "state.json") -Raw | ConvertFrom-Json
    Set-Content -Path $headsetIni -Value ($ini -replace 'fovRight=40', 'fovRight=-60') -NoNewline
    $outBad = & $hello 2>&1 | Out-String
    $codeBad = $LASTEXITCODE
    $env:BVR_XRSIM_HEADSET = Join-Path $Dir "no-such-headset.ini"
    $outMissing = & $hello 2>&1 | Out-String
    $codeMissing = $LASTEXITCODE
    $env:BVR_XRSIM_HEADSET = Join-Path $PSScriptRoot "xrsim\quest3-vdxr.ini"
    $outQuest = & $hello --quest 2>&1 | Out-String
    $codeQuest = $LASTEXITCODE
    $stateQuest = Get-Content (Join-Path $Dir "state.json") -Raw | ConvertFrom-Json
    $env:BVR_XRSIM_HEADSET = $null
    Remove-Item $headsetIni -ErrorAction SilentlyContinue
    $outQ = & $hello --predict 2>&1 | Out-String
    $codeQ = $LASTEXITCODE
    $outO = & $hello --order 2>&1 | Out-String
    $codeO = $LASTEXITCODE
} finally {
    $ErrorActionPreference = 'Stop'
    $env:XR_RUNTIME_JSON = $saved
    $env:BVR_XRSIM_DIR   = $savedD
    $env:BVR_XRSIM_CONTROLLERS = $savedC
    $env:BVR_XRSIM_HEADSET = $savedH
    $env:BVR_XRSIM_RUNTIME = $savedR
    Restore-BvrXrLayerEnv $layerEnv
}

Write-Host $out

# Catches "the loader picked the real runtime anyway" before anything else.
if ($out -notmatch "runtime:\s*bvr-xrsim") {
    Fail "xr_hello32 did not report runtime 'bvr-xrsim'. XR_RUNTIME_JSON did not take (elevated shell? bad manifest path? 64-bit dll?)."
}

# The mod takes its SteamVR path by this name, and only -Runtime steamvr may carry it.
if ($out -match "runtime:.*SteamVR" -or $outR -notmatch "runtime:\s*bvr-xrsim as SteamVR") {
    Write-Host $outR
    Fail "the runtime name must contain SteamVR with -Runtime steamvr, and only then."
}

# Unlike a real runtime, the sim must ALWAYS report a system and always reach
# READY, so xr_hello32's exit 2 ("no headset connected") is a sim bug here, not
# a missing headset.
if ($code -eq 2) { Fail "xr_hello32 exited 2 (partial). The sim must always present a system and reach READY." }
if ($code -ne 0) { Fail "xr_hello32 exited $code." }
if ($out -notmatch "FULL PASS") { Fail "xr_hello32 did not report FULL PASS." }
if ($out -notmatch "Meta Quest 3") { Fail "the sim did not report a Meta Quest 3 system." }

# Steam Frame controllers: a button only they have reaches the app, and an action bound
# only on Touch stays inactive, as on the device.
if ($codeF -ne 0 -or
    $outF -notmatch "frame: bumper pressed at frame \d+ on /interaction_profiles/valve/frame_controller_valve, Touch-only action inactive") {
    Write-Host $outF
    Fail "Steam Frame controllers: xr_hello32 --frame exited $codeF."
}

# Action state is sampled at xrSyncActions: a press is one changed sync, and a per-hand
# sync only activates that hand's actions.
if ($codeS -ne 0 -or $outS -notmatch "sync: press changed at frame \d+, steady after") {
    Write-Host $outS
    Fail "action sync: xr_hello32 --sync exited $codeS."
}

# Boolean on a float path and float on a button convert, the profile event waits for the first
# focused sync, and controller sleep and wake drop and restore the profile.
if ($codePr -ne 0 -or $outPr -notmatch "profile: bool on trigger/value") {
    Write-Host $outPr
    Fail "profile and conversion: xr_hello32 --profile exited $codePr."
}

if ($codeQuest -ne 0 -or $outQuest -match "offers XR_KHR_composition_layer_cube" -or
    $outQuest -notmatch "offers XR_KHR_composition_layer_cylinder" -or
    $outQuest -notmatch "quest: X pressed at frame \d+ on /interaction_profiles/oculus/touch_controller, Frame-only action inactive, aim in grip pitch -60\.0 at -?0\.000 -0\.067 -0\.07[34]" -or
    [double]$stateQuest.fovDeg.l -ne -54 -or [double]$stateQuest.fovDeg.r -ne 40 -or
    [double]$stateQuest.fovDeg.u -ne 44 -or [double]$stateQuest.fovDeg.d -ne -55) {
    Write-Host $outQuest
    Fail "Quest 3 through VDXR: xr_hello32 --quest exited $codeQuest."
}
if ($codeP -ne 0 -or $outP -notmatch "system: Selftest HMD" -or
    $outP -notmatch "views: 1832x1920 and 1840x1936 recommended, 4096x4096 and 4096x4096 max" -or
    [double]$stateP.fovDeg.l -ne -52 -or [double]$stateP.fovDeg.u -ne 45) {
    Write-Host $outP
    Fail "headset profile: system, view sizes or FOV not taken from the profile."
}
if ($codeBad -ne 1 -or $codeMissing -ne 1) {
    Write-Host $outBad
    Write-Host $outMissing
    Fail "headset profile: a bad ($codeBad) or missing ($codeMissing) profile did not fail instance creation."
}

# A locate answers for the requested time: still rig equal, moving head extrapolated.
if ($codeQ -ne 0 -or $outQ -notmatch "predict: still rig") {
    Write-Host $outQ
    Fail "locate at a requested time: xr_hello32 --predict exited $codeQ."
}

# Frame and swapchain call order, an overlapped wait, bad layers and the pace wake.
if ($codeO -ne 0 -or $outO -notmatch "order: begin with no wait refused") {
    Write-Host $outO
    Fail "call order: xr_hello32 --order exited $codeO."
}

$statePath = Join-Path $Dir "state.json"
if (-not (Test-Path $statePath)) { Fail "no state.json was written to $Dir." }
try { $s = Get-Content $statePath -Raw | ConvertFrom-Json }
catch { Fail "state.json is not valid JSON: $_" }

# xr_hello32 runs exactly 60 frames. Allow a little slack: state.json is written
# on a rate limiter in free-run mode, so the count on disk can trail the true
# final frame by a few even with the teardown flush.
if ([int]$s.frame -lt 55) { Fail "state.json reports only $($s.frame) frames; expected ~60." }
# The --order run refused one begin and four layers on purpose, and nothing else.
if ([int]$s.beginsWithoutWait -ne 1 -or [int]$s.layersRejected -ne 4 -or [int]$s.imageOrderErrors -ne 2) {
    Fail "state.json counts $($s.beginsWithoutWait) begin(s) without a wait, $($s.layersRejected) refused layer(s), $($s.imageOrderErrors) image order error(s); expected 1, 4 and 2."
}
if ([int]$s.errors -ne 0) { Fail "the sim recorded $($s.errors) error(s): $($s.lastCmdError)" }

if (-not $KeepFiles) { Remove-Item (Join-Path $Dir "command.txt") -ErrorAction SilentlyContinue }

Write-Host ""
Write-Host "SELFTEST PASS: bvr-xrsim ran $($s.frame) frames, reached $($s.sessionState), 0 errors, Touch and Steam Frame controllers, action sync, path conversion, profile events and controller sleep, call order, locate at a requested time, headset profile." -ForegroundColor Green
exit 0
