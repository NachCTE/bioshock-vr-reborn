# ghidra-run.ps1 - run one Ghidra script headless against a game's exe.
#
#   .\tools\ghidra-run.ps1 -Game bs1 -Stage                                # import and analyse the exe once
#   .\tools\ghidra-run.ps1 -Game bs1 tools\ghidra\Decompile.java 0x380350  # run a script with its arguments
#   .\tools\ghidra-run.ps1 -Game bs1 -Stage -Force                         # re-import after a game update
#
# The workspace (tool-paths: ghidra_workspace, default Documents\BioshockVR-Ghidra) holds one
# Ghidra project per game (BS1, BS2, BSI), the same ones the GUI opens, and out\<game>\ with
# each script's output and log. None of it is in the repo: it is all game-derived. The
# SCRIPTS are ours and live in tools\ghidra\.
#
# The script sees BVR_GHIDRA_OUT (where to write) and BVR_GHIDRA_MD5 (the deployed exe, to
# refuse a stale database). Scripts run read-only. Close the project in the Ghidra GUI
# first: Ghidra locks a project to one process.
# Reads the game's exe and never launches it, so it needs no conflict guard.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
param(
    [Parameter(Position=0)][string]$Script = "",
    [Parameter(Position=1, ValueFromRemainingArguments=$true)][string[]]$ScriptArgs = @(),
    [ValidateSet("bs1", "bs2", "bsi")][string]$Game = "bs1",
    [string]$GamePath = "",
    [switch]$Stage,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot "lib\tool-paths.ps1")
. (Join-Path $PSScriptRoot "lib\resolve-game-path.ps1")

if (-not $Stage -and -not $Script) { throw "Name a script (tools\ghidra\*.java), or pass -Stage." }
$module   = (Get-BvrGameSpec -Game $Game).Exe
$exe      = Join-Path (Resolve-BvrGamePath -Game $Game -GamePath $GamePath -Quiet) $module
$headless = Join-Path (Get-BvrTool ghidra) "support\analyzeHeadless.bat"
$ws       = Get-BvrTool ghidra_workspace
$project  = $Game.ToUpper()
$out      = Join-Path $ws "out\$Game"
New-Item -ItemType Directory -Force -Path $out | Out-Null

if ($Stage) {
    $log = Join-Path $out "stage.log"
    Remove-Item -LiteralPath $log -ErrorAction SilentlyContinue   # Ghidra appends
    $a = @($ws, $project, '-import', $exe, '-log', $log)
    if ($Force) { $a += '-overwrite' }
    & $headless @a | Out-Null
    # analyzeHeadless exits 0 on most failures, so its log is the evidence.
    if (-not (Select-String -LiteralPath $log -SimpleMatch 'REPORT: Import succeeded' -Quiet)) {
        Get-Content -LiteralPath $log -Tail 20
        throw "Import of $module failed (already imported? then -Stage -Force). Log: $log"
    }
    Write-Output "OK imported $exe into $(Join-Path $ws "$project.gpr")"
    if (-not $Script) { exit 0 }
}

$scriptPath = (Resolve-Path -LiteralPath $Script).Path
$name   = [IO.Path]::GetFileNameWithoutExtension($scriptPath)
$outTxt = Join-Path $out "${name}_out.txt"
$log    = Join-Path $out "$name.log"
Remove-Item -LiteralPath $outTxt, $log -ErrorAction SilentlyContinue
$env:BVR_GHIDRA_OUT = $outTxt
$env:BVR_GHIDRA_MD5 = (Get-FileHash -Algorithm MD5 -LiteralPath $exe).Hash.ToLower()
try {
    & $headless $ws $project -process $module -noanalysis -readOnly -log $log `
        -scriptPath (Split-Path -Parent $scriptPath) -postScript (Split-Path -Leaf $scriptPath) @ScriptArgs | Out-Null
} finally {
    Remove-Item Env:\BVR_GHIDRA_OUT, Env:\BVR_GHIDRA_MD5 -ErrorAction SilentlyContinue
}
if ((Test-Path -LiteralPath $outTxt) -and -not (Select-String -LiteralPath $log -SimpleMatch 'SCRIPT ERROR' -Quiet)) {
    Write-Output "OK -> $outTxt"
    exit 0
}
if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Tail 30 }
throw "$name failed. Log: $log"
