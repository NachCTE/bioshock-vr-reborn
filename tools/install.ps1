# Copies the built mod DLLs into the game folder. Backs up any pre-existing
# xinput1_3.dll (e.g. the headtracking mod) as xinput1_3.dll.bvr-backup once.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
# Deliberately NOT guarded against a conflicting game: copying files touches the
# disk, never the headset, so installing works while any game is running.
# If tools\switch-build.ps1 has put links in the BS1 folder, the build goes to out\builds\
# instead and becomes the active one.
# -DemoMap installs ONLY the developer test map (build\demo-map\VRTest.bsm, made by
# tools\demo-map-build.ps1) into <game>\ContentBaked\pc\Maps and touches nothing else.
# It is a dev tool: tools\package.ps1 never ships the map.
param(
    [switch]$Release,
    [ValidateSet("bs1", "bs2", "bsi")][string]$Game = "bs1",
    [string]$GamePath = "",
    [switch]$DemoMap
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$config = if ($Release) { "RelWithDebInfo" } else { "Debug" }
$outDir = Join-Path $repo "build\src\$config"

. (Join-Path $PSScriptRoot "lib\resolve-game-path.ps1")
$GamePath = Resolve-BvrGamePath -Game $Game -GamePath $GamePath

if ($DemoMap) {
    if ($Game -ne "bs1") { throw "-DemoMap is BS1 only" }
    $map = Join-Path $repo "build\demo-map\VRTest.bsm"
    if (-not (Test-Path $map)) { throw "$map missing - run tools\demo-map-build.ps1 first." }
    $maps = Join-Path (Split-Path -Parent (Split-Path -Parent $GamePath)) "ContentBaked\pc\Maps"
    if (-not (Test-Path $maps)) { throw "no ContentBaked\pc\Maps beside $GamePath" }
    Copy-Item $map (Join-Path $maps "VRTest.bsm") -Force
    Write-Host "Installed the dev test map to $maps\VRTest.bsm (remove: tools\uninstall.ps1 -DemoMap)"
    return
}

$proxy = Join-Path $outDir "xinput1_3.dll"
$mod = Join-Path $outDir "bioshockvr.dll"
if (-not (Test-Path $proxy) -or -not (Test-Path $mod)) {
    throw "Build output missing in $outDir - run tools\build.ps1 first."
}

# Back up a pre-existing proxy exactly once, and only if it isn't already ours
$existing = Join-Path $GamePath "xinput1_3.dll"
$backup = Join-Path $GamePath "xinput1_3.dll.bvr-backup"
if ((Test-Path $existing) -and -not (Test-Path $backup)) {
    $ours = Test-Path (Join-Path $GamePath "bioshockvr.dll")
    if (-not $ours) {
        Copy-Item $existing $backup
        Write-Host "Backed up existing xinput1_3.dll -> xinput1_3.dll.bvr-backup"
    }
}

$dest = $GamePath
$linked = $Game -eq "bs1" -and @("xinput1_3.dll", "bioshockvr.dll", "bvr_steamvr32.dll", "openvr_api.dll" |
    Where-Object { (Get-Item (Join-Path $GamePath $_) -ErrorAction SilentlyContinue).LinkType -eq "SymbolicLink" }).Count
if ($linked) {
    $commit = git -C $repo rev-parse --short HEAD
    if ($LASTEXITCODE -ne 0) { throw "git rev-parse failed in $repo" }
    $build = "$commit-" + (Get-FileHash $mod -Algorithm MD5).Hash.Substring(0, 6).ToLower()
    $dest = Join-Path $repo "out\builds\$build"
    New-Item -ItemType Directory -Force $dest | Out-Null
}

Copy-Item $proxy (Join-Path $dest "xinput1_3.dll") -Force
Copy-Item $mod (Join-Path $dest "bioshockvr.dll") -Force

# s62: the SteamVR shim runtime + Valve's OpenVR loader, when built. Optional
# by design - without them the mod simply has no SteamVR fallback.
$shim = Join-Path $outDir "bvr_steamvr32.dll"
$ovr = Join-Path $repo "third_party\openvr_headers\bin\win32\openvr_api.dll"
if (Test-Path $shim) {
    Copy-Item $shim (Join-Path $dest "bvr_steamvr32.dll") -Force
    Copy-Item $ovr (Join-Path $dest "openvr_api.dll") -Force
    Write-Host "Installed SteamVR shim (bvr_steamvr32.dll + openvr_api.dll)"
}
# The x64 DLSS helper (tools\build-dlss-host.ps1), when built: <game>\bvr_dlss\ beside the
# mod, where game\bioshock1r\temporal.cpp looks for it. Optional - without it DLSS reports
# itself unavailable and every eye keeps the normal copy.
$dlss = Join-Path $repo "build\dlss_host"
if (Test-Path (Join-Path $dlss "bvr_dlss_host64.exe")) {
    $dlssDst = Join-Path $GamePath "bvr_dlss"
    New-Item -ItemType Directory -Force -Path $dlssDst | Out-Null
    foreach ($f in "bvr_dlss_host64.exe", "nvngx_dlss.dll", "NVIDIA-DLSS-LICENSE.txt", "NOTICE.md") {
        $src = Join-Path $dlss $f
        if (Test-Path $src) { Copy-Item $src (Join-Path $dlssDst $f) -Force }
    }
    Write-Host "Installed the DLSS helper (bvr_dlss\bvr_dlss_host64.exe + nvngx_dlss.dll)"
}
# The controller models beside the mod DLL (optional: without them the mod draws its procedural ones).
$models = Join-Path $repo "assets\models\controllers"
foreach ($n in "controller_left.glb", "controller_right.glb", "ATTRIBUTION.md") {
    if (Test-Path (Join-Path $models $n)) { Copy-Item (Join-Path $models $n) (Join-Path $GamePath $n) -Force }
}
# The main menu's sign (optional: without it the menu keeps the flat plate).
if ($Game -eq "bs1") {
    $sign = Join-Path $repo "assets\models\menu-sign"
    Copy-Item (Join-Path $sign "menu_sign.glb") (Join-Path $GamePath "menu_sign.glb") -Force
    Copy-Item (Join-Path $sign "ATTRIBUTION.md") (Join-Path $GamePath "MENU-SIGN-ATTRIBUTION.txt") -Force
}
if ($linked) { & (Join-Path $PSScriptRoot "switch-build.ps1") $build -GamePath $GamePath }
Write-Host "Installed $config build to $GamePath"
switch ($Game) {
    "bs2" { Write-Host "Log will appear at $env:LOCALAPPDATA\BioshockVR\bs2\bioshockvr.log" }
    "bsi" { Write-Host "Log will appear at $env:LOCALAPPDATA\BioshockVR\bsi\bioshockvr.log" }
    default { Write-Host "Log will appear at $env:LOCALAPPDATA\BioshockVR\bioshockvr.log" }
}
