param([switch]$Tests)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath (Join-Path $repo 'assets\ui\launcher\icons\bioshock-vr-medallion.ico'))) { & "$PSScriptRoot\launcher-icons.ps1" }
$targets = @('bvr_launcher')
if ($Tests) { $targets += 'bvr_launcher_tests' }
& "$PSScriptRoot\build.ps1" -Release -Target $targets
