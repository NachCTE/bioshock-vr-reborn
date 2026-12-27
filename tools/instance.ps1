# instance.ps1 - a parallel copy of BioShock 1 with its own mod build, run from the
# same game folder as every other copy.
#
#   .\tools\instance.ps1 -Name a -Build 570eb65             # a stored build (switch-build.ps1)
#   .\tools\instance.ps1 -Name b -Build C:\src\bvr\build\src\Debug
#   .\tools\instance.ps1 -Name a -Refresh                   # recopy after a game update
#   .\tools\instance.ps1 -Name a -Remove
#
# A copy lives in <game>\Build\<Name>\, next to Build\Final. Every path in Startup.ini
# is ..\..\-relative, so from there the game finds the same content. The folder holds
# copies of Final's files (~170 MB: the game writes its shader cache and *.cache files
# there, so they cannot be shared), a link to Final's BakedScripts, and the mod DLLs
# of the chosen build. Start the game from that folder (it is the working directory
# the game needs) with -bvrinst=<Name> -changevideo, or in the simulator with
# tools\xrsim-launch.ps1 -Inst <Name>. -bvrinst makes the mod keep its
# log, command.txt and the simulator state in <data>\inst\<Name>\ instead of the
# shared data folder. -changevideo turns off the engine's own instance check, which
# otherwise hands a second copy's command line to the first one and quits.
#
# On Windows a copy also gets its own user profile, <user>\.bvr\<Name>, with a copy of
# the player's game settings and saves; the game uses it when USERPROFILE names it. It
# is outside AppData because a packaged app (a Store terminal, for one) redirects folders
# made there, and its short path keeps the mod's dump paths inside their buffers.
#
# Still shared between copies started without that profile: the game's own ini files and
# saves. Shared by all: the OpenXR runtime chosen for the machine or Wine bottle, unless
# XR_RUNTIME_JSON names another.
#
# Off Windows (a Wine bottle on macOS) pass -GamePath and -DataRoot as the bottle's
# Unix paths; the script prints what to launch.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
param(
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z0-9_-]{1,32}$')][string]$Name,
    # A folder holding the mod DLLs, or the start of a stored build's name under out\builds.
    # Left out, the copy keeps the DLLs Final has now.
    [string]$Build = "",
    # Build\Final of BS1. Found like the other tools when left out.
    [string]$GamePath = "",
    # The mod's data folder (%LOCALAPPDATA%\BioshockVR).
    [string]$DataRoot = "",
    [switch]$Refresh,
    [switch]$Remove
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$modFiles = "xinput1_3.dll", "bioshockvr.dll", "bvr_steamvr32.dll", "openvr_api.dll"
# Big and only read by the game, so linked rather than copied.
$linked = "BakedScripts"
$onWindows = [System.Environment]::OSVersion.Platform -eq "Win32NT"
$userProfile = $null

if ($Name -in "Final", "FinalEpic") { throw "'$Name' is the game's own folder, pick another name" }
if (-not $GamePath) {
    . (Join-Path $PSScriptRoot "lib\resolve-game-path.ps1")
    $GamePath = Resolve-BvrGamePath -Game bs1 -Quiet
}
$GamePath = (Resolve-Path $GamePath).Path.TrimEnd('\', '/')
if (-not (Test-Path (Join-Path $GamePath "BioshockHD.exe"))) { throw "no BioshockHD.exe in $GamePath" }
if (-not $DataRoot) { $DataRoot = Join-Path $env:LOCALAPPDATA "BioshockVR" }
$inst = Join-Path (Split-Path -Parent $GamePath) $Name
$data = Join-Path (Join-Path $DataRoot "inst") $Name
# Only a folder this script made is ever refreshed or removed; Build\ also holds
# other people's folders (backups, test builds).
$marker = Join-Path $inst ".bvr-instance"
if ((Test-Path $inst) -and -not (Test-Path $marker)) { throw "$inst exists and is not an instance folder" }

function Remove-Instance {
    if (-not (Test-Path $inst)) { return }
    # Drop the link itself first: a recursive delete through it would empty Final's folder.
    $link = Join-Path $inst $linked
    if (Test-Path $link) { (Get-Item $link -Force).Delete() }
    Remove-Item $inst -Recurse -Force
}

if ($Remove) {
    Remove-Instance
    "removed $inst (its data in $data and its profile in $HOME\.bvr\$Name are kept)"
    return
}
if ($Refresh) { Remove-Instance }

# --- the folder -----------------------------------------------------------------
New-Item -ItemType Directory -Force $inst | Out-Null
New-Item -ItemType File -Force $marker | Out-Null
foreach ($item in Get-ChildItem -LiteralPath $GamePath -Force) {
    $dst = Join-Path $inst $item.Name
    if (Test-Path $dst) { continue }
    if ($item.Name -eq $linked) {
        $type = if ($onWindows) { "Junction" } else { "SymbolicLink" }
        New-Item -ItemType $type -Path $dst -Target $item.FullName | Out-Null
    } else {
        Copy-Item -LiteralPath $item.FullName -Destination $dst -Recurse
    }
}

# --- the mod build --------------------------------------------------------------
if ($Build) {
    $src = $Build
    if (-not (Test-Path $src)) {
        $stored = @(Get-ChildItem (Join-Path $repo "out\builds") -Directory -Filter "$Build*" -ErrorAction SilentlyContinue)
        if ($stored.Count -ne 1) { throw "'$Build' is not a folder and matches $($stored.Count) stored builds" }
        $src = $stored[0].FullName
    }
    if (-not (Test-Path (Join-Path $src "bioshockvr.dll"))) { throw "no bioshockvr.dll in $src" }
    foreach ($f in $modFiles) {
        $dst = Join-Path $inst $f
        if (Test-Path $dst) { Remove-Item $dst -Force }   # may be a link left by switch-build.ps1
        $from = Join-Path $src $f
        if (Test-Path $from) { Copy-Item -LiteralPath $from -Destination $dst }
        $pdb = [System.IO.Path]::ChangeExtension($from, ".pdb")
        if (Test-Path $pdb) { Copy-Item -LiteralPath $pdb -Destination $inst -Force }
    }
}

# --- the data folder ------------------------------------------------------------
New-Item -ItemType Directory -Force $data | Out-Null
# Start from the player's settings; xr.ini stays shared (it is read from the root).
foreach ($ini in Get-ChildItem -LiteralPath $DataRoot -Filter "*.ini" -File -ErrorAction SilentlyContinue) {
    if ($ini.Name -eq "xr.ini") { continue }
    $dst = Join-Path $data $ini.Name
    if (-not (Test-Path $dst)) { Copy-Item -LiteralPath $ini.FullName -Destination $dst }
}
New-Item -ItemType Directory -Force (Join-Path $data "dumps") | Out-Null

# --- the user profile -----------------------------------------------------------
if ($onWindows) {
    $userProfile = Join-Path $env:USERPROFILE ".bvr\$Name"
    $modRoot = Join-Path $userProfile "AppData\Local\BioshockVR"
    $gameUser = Join-Path $userProfile "AppData\Roaming\BioshockHD\Bioshock"
    New-Item -ItemType Directory -Force (Join-Path $userProfile "Documents"), (Join-Path $modRoot "inst") | Out-Null
    # The mod finds its data folder through the profile, so lead it to the real one.
    $dataLink = Join-Path $modRoot "inst\$Name"
    if (-not (Test-Path $dataLink)) { New-Item -ItemType Junction -Path $dataLink -Target $data | Out-Null }
    $xrIni = Join-Path $DataRoot "xr.ini"
    if (Test-Path $xrIni) { Copy-Item -LiteralPath $xrIni -Destination $modRoot -Force }
    $playerUser = Join-Path $env:APPDATA "BioshockHD\Bioshock"
    if (-not (Test-Path $gameUser) -and (Test-Path $playerUser)) {
        New-Item -ItemType Directory -Force (Split-Path -Parent $gameUser) | Out-Null
        Copy-Item -LiteralPath $playerUser -Destination $gameUser -Recurse
        # Present only while a game runs; a copied one brings up the revert-Options dialog.
        Remove-Item (Join-Path $gameUser "Running.ini") -Force -ErrorAction SilentlyContinue
    }
}
# A command.txt left from the last run re-applies at boot (see launch-game.ps1).
$cmd = Join-Path $data "command.txt"
if (Test-Path $cmd) { Remove-Item $cmd -Force }

[pscustomobject]@{
    GamePath = $inst
    Exe      = Join-Path $inst "BioshockHD.exe"
    Args     = "-bvrinst=$Name -changevideo"
    DataDir  = $data
    XrsimDir = Join-Path $data "xrsim"
    Profile  = $userProfile
}
