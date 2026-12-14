# switch-build.ps1 - choose which stored BioShock 1 mod build the game loads.
#
#   .\tools\switch-build.ps1                 # list the stored builds, * = active
#   .\tools\switch-build.ps1 570eb65         # switch; the start of a build's name is enough
#
# Builds live in out\builds\<commit>-<first 6 of the DLL's md5>\ (install.ps1 adds them).
# The game folder holds file links to out\current, a junction to the active build.
# The first switch replaces the DLLs in the game folder with links and stores them as a
# build if they are not stored yet. File links need Windows Developer Mode or an
# elevated shell. uninstall.ps1 removes the links.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
param(
    [string]$Build = "",
    [string]$GamePath = ""
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$store = Join-Path $repo "out\builds"
$current = Join-Path $repo "out\current"
$files = "xinput1_3.dll", "bioshockvr.dll", "bvr_steamvr32.dll", "openvr_api.dll"

$builds = @(Get-ChildItem $store -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName "bioshockvr.dll") })

if (-not $Build) {
    $active = if (Test-Path $current) { Split-Path -Leaf @((Get-Item $current).Target)[0] }
    $ErrorActionPreference = "SilentlyContinue"   # 5.1 stops on git's stderr for a name with no commit
    $builds | ForEach-Object {
        [pscustomobject]@{
            Active = if ($_.Name -eq $active) { "*" } else { "" }
            Build  = $_.Name
            Built  = (Get-Item (Join-Path $_.FullName "bioshockvr.dll")).LastWriteTime
            Commit = git -C $repo log -1 --format=%s ($_.Name -split "-")[0] 2>$null
        }
    } | Sort-Object Built -Descending
    $global:LASTEXITCODE = 0   # git fails for a build with no commit
    return
}

$match = @($builds | Where-Object { $_.Name.StartsWith($Build, [StringComparison]::OrdinalIgnoreCase) })
if ($match.Count -ne 1) {
    throw "'$Build' matches $($match.Count) stored builds: $($match.Name -join ', '). Run tools\switch-build.ps1 for the list."
}
if (Get-Process BioshockHD -ErrorAction SilentlyContinue) {
    throw "BioShock is running and has the mod DLLs loaded - close it first."
}
. (Join-Path $PSScriptRoot "lib\resolve-game-path.ps1")
$GamePath = Resolve-BvrGamePath -Game bs1 -GamePath $GamePath

# Read-only, so a plain copy into the game folder fails instead of writing through a link
# into the stored build.
Get-ChildItem $match[0].FullName -File | ForEach-Object { $_.IsReadOnly = $true }

# Real DLLs in the game folder may be the only copy of a build: store them first.
$real = @($files | ForEach-Object { Get-Item (Join-Path $GamePath $_) -ErrorAction SilentlyContinue } |
    Where-Object { $_.LinkType -ne "SymbolicLink" })
$realMod = $real | Where-Object Name -eq "bioshockvr.dll"
if ($realMod) {
    $md5 = (Get-FileHash $realMod.FullName -Algorithm MD5).Hash.Substring(0, 6).ToLower()
    if (-not ($builds | Where-Object Name -like "*-$md5")) {
        $saved = Join-Path $store "installed-$md5"
        New-Item -ItemType Directory -Force $saved | Out-Null
        $real | Copy-Item -Destination $saved -Force
        Write-Host "Stored the installed DLLs as installed-$md5"
    }
}

# Without the mod beside it, a real xinput1_3.dll belongs to another mod: same backup as
# install.ps1, which uninstall.ps1 restores.
$backup = Join-Path $GamePath "xinput1_3.dll.bvr-backup"
if ($real.Name -contains "xinput1_3.dll" -and -not (Test-Path $backup) -and
    -not (Test-Path (Join-Path $GamePath "bioshockvr.dll"))) {
    Copy-Item (Join-Path $GamePath "xinput1_3.dll") $backup
    Write-Host "Backed up existing xinput1_3.dll -> xinput1_3.dll.bvr-backup"
}

# Delete() removes the junction only, and refuses a real folder that has files in it.
if (Test-Path $current) { [IO.Directory]::Delete($current) }
New-Item -ItemType Junction -Path $current -Target $match[0].FullName | Out-Null

foreach ($f in $files) {
    $link = Join-Path $GamePath $f
    $target = Join-Path $current $f
    $item = Get-Item $link -Force -ErrorAction SilentlyContinue
    if ($item -and $item.LinkType -eq "SymbolicLink" -and @($item.Target)[0] -eq $target -and (Test-Path $target)) { continue }
    if (-not (Test-Path $target)) {
        if ($item) { Remove-Item $link -Force }
        continue
    }
    # Link under a temporary name first: without the right to create links, the DLL stays.
    # mklink, because New-Item in PowerShell 5.1 ignores Developer Mode.
    cmd /c mklink "$link.new" "$target" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Cannot create a file link in $GamePath - turn on Windows Developer Mode." }
    Move-Item "$link.new" $link -Force
}
Write-Host "Active build: $($match[0].Name)"
