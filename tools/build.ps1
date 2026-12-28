# Builds the mod (32-bit) with Ninja, which compiles on all cores. cl, cmake and ninja come from
# Visual Studio (2022 Build Tools or newer), located via vswhere.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
# Deliberately NOT guarded against a conflicting game: building touches the disk,
# never the headset, so it works while BioShock 2 (or any game) is running. It then takes
# 2 jobs instead of all cores; CMAKE_BUILD_PARALLEL_LEVEL overrides that.
# A build folder configured for the Visual Studio generator keeps it, one file at a time.
# Delete build\ once to move it to Ninja.
# -Dev compiles the developer-only test tools (BVR_DEVTOOLS, the VRTest kit) into a Release build;
# Debug builds always have them. A build without -Dev switches them off again.
param(
    [switch]$Release,
    [switch]$Dev,
    [switch]$Install,
    [string[]]$Target = @(),   # CMake targets; everything when empty
    [ValidateSet("bs1", "bs2", "bsi")][string]$Game = "bs1"
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "lib\msvc.ps1")

$cache = Join-Path $repo "build\CMakeCache.txt"
$ninja = -not ((Test-Path $cache) -and (Select-String -Path $cache -Pattern "^CMAKE_GENERATOR:INTERNAL=Visual Studio" -Quiet))
$saved = Enter-BvrVcvars
# cmake presets are resolved relative to the current directory
Push-Location $repo
try {
    $devTools = if ($Dev) { "ON" } else { "OFF" }
    if (-not (Test-Path $cache)) {
        cmake --preset win32 "-DBIOSHOCKVR_DEVTOOLS=$devTools"
    } elseif (-not (Select-String -Path $cache -Pattern "^BIOSHOCKVR_DEVTOOLS:BOOL=$devTools$" -Quiet)) {
        # Without the preset, so the folder keeps the generator it was made with.
        cmake build "-DBIOSHOCKVR_DEVTOOLS=$devTools"
    }
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

    $build = @("--build", "--preset", $(if ($Release) { "release" } else { "debug" }))
    if ($Target) { $build += "--target"; $build += $Target }
    if ($ninja -and -not $env:CMAKE_BUILD_PARALLEL_LEVEL -and
        (Get-Process BioshockHD, Bioshock2HD, BioShockInfinite -ErrorAction SilentlyContinue)) {
        Write-Output "A game is running: building with 2 jobs."
        $build += "--parallel"; $build += "2"
    }
    cmake @build
    if ($LASTEXITCODE -ne 0) { throw "Build failed." }
}
finally {
    Pop-Location
    Exit-BvrVcvars $saved
}

if ($Install) {
    & (Join-Path $PSScriptRoot "install.ps1") -Release:$Release -Game $Game
}
