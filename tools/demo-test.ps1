# demo-test.ps1 - an automated simulator run on the developer test map VRTest (BS1).
#
# Starts BS1 on the simulated OpenXR runtime straight into VRTest with the developer kit
# (-vrtestkit: every weapon, god mode, the AI frozen), puts the head and
# hands in fixed poses, captures each eye and checks every pose:
#   stereo    the world is a projection layer, not the flat-screen quad
#   left/right  each eye against its local baseline (img-diff mean absolute difference)
# and prints PASS or FAIL per check. Exit code 0 only when every check passed.
#
# Needs a developer build installed (tools\build.ps1 -Release -Dev, then tools\install.ps1) and
# the map (tools\demo-map-build.ps1, tools\install.ps1 -DemoMap). Baselines are game images:
# they live in %LOCALAPPDATA%\BioshockVR\baselines\vrtest and never go into the repo.
# -Rebaseline stores this run's captures as the new baselines.
#
# Never starts while a BioShock is already running, and stops only the game it started.
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
#
# Usage:
#   .\tools\demo-test.ps1                  # every pose
#   .\tools\demo-test.ps1 -Check turn      # one pose
#   .\tools\demo-test.ps1 -Rebaseline      # capture, store as the baselines
[CmdletBinding()]
param(
    [ValidateSet("", "grid", "turn", "down", "weapon")][string]$Check = "",
    [switch]$Rebaseline,
    # Mean absolute per-channel difference (0-255) an eye may have against its baseline.
    # Standing still with the AI frozen measures well under 1; a moved wall or a missing
    # weapon is tens.
    [double]$MaxDiff = 4.0,
    [string]$Baselines = "$env:LOCALAPPDATA\BioshockVR\baselines\vrtest",
    [string]$Out = "$env:TEMP\bvr-demo-test",
    [int]$SettleSeconds = 3,
    [switch]$KeepRunning
)

$ErrorActionPreference = 'Stop'

# Each pose: simulator commands, then optional mod commands (command.txt) before the capture.
$poses = [ordered]@{
    grid   = @{ sim = @("head rot 0 0 0");   mod = @() } # the 1 m grid wall straight ahead
    turn   = @{ sim = @("head rot 60 0 0");  mod = @() } # the pool and the side wall
    down   = @{ sim = @("head rot 0 -45 0"); mod = @() } # the floor, the hands
    weapon = @{ sim = @("head rot 0 0 0");   mod = @("vrcheat weapon Pistol") } # a gun in hand
}
$names = if ($Check) { @($Check) } else { @($poses.Keys) }

foreach ($proc in "BioshockHD", "Bioshock2HD", "BioShockInfinite") {
    if (Get-Process $proc -ErrorAction SilentlyContinue) {
        throw "$proc is running - close it first (this script never stops a game it did not start)."
    }
}
New-Item -ItemType Directory -Force $Out | Out-Null
if ($Rebaseline) { New-Item -ItemType Directory -Force $Baselines | Out-Null }

$results = New-Object System.Collections.Generic.List[object]
function Add-Result([string]$pose, [string]$name, [bool]$ok, [string]$detail) {
    $results.Add([pscustomobject]@{ Pose = $pose; Check = $name; Result = $(if ($ok) { "PASS" } else { "FAIL" }); Detail = $detail })
}
function Get-MeanDiff([string]$a, [string]$b) {
    $line = & (Join-Path $PSScriptRoot "img-diff.ps1") -A $a -B $b | Select-Object -First 1
    if ("$line" -notmatch 'mean-abs-diff=([0-9.]+)') { throw "img-diff gave no mean: $line" }
    return [double]$Matches[1]
}

# BS1 opens its pause menu when its window loses focus, and a paused level drops to the flat screen.
if (-not ("BvrDemoFg" -as [type])) {
    Add-Type 'using System; using System.Runtime.InteropServices;
public static class BvrDemoFg { [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h); }'
}
function Set-GameFront {
    $p = Get-Process -Id $game.Pid -ErrorAction SilentlyContinue
    if ($p -and $p.MainWindowHandle -ne [IntPtr]::Zero) { [BvrDemoFg]::SetForegroundWindow($p.MainWindowHandle) | Out-Null }
}

$game = & (Join-Path $PSScriptRoot "xrsim-launch.ps1") -Game bs1 -Release -AllowStale -WaitSeconds 150 `
    -ExtraArgs '-nointro', '-loadmap=VRTest', '-vrtestkit'
try {
    # The kit's last step is the frozen AI; it logs once the level is up and the hands are there.
    $t0 = Get-Date
    while (-not (Select-String -Path $game.Log -Pattern '\[vrtest\] AI frozen: on' -Quiet)) {
        Set-GameFront
        if (((Get-Date) - $t0).TotalSeconds -gt 180) {
            throw "no '[vrtest] AI frozen: on' in 180 s - is a developer build (-Dev) installed, and VRTest.bsm?"
        }
        Start-Sleep 2
    }
    foreach ($line in Select-String -Path $game.Log -Pattern '\[vrtest\] (god mode|AI frozen): (\S+)') {
        Add-Result "kit" $line.Matches[0].Groups[1].Value ($line.Matches[0].Groups[2].Value -eq "on") $line.Line.Trim()
    }

    foreach ($name in $names) {
        $pose = $poses[$name]
        Set-GameFront
        & (Join-Path $PSScriptRoot "xrsim-cmd.ps1") -Quiet @($pose.sim) | Out-Null
        if ($pose.mod.Count) { & (Join-Path $PSScriptRoot "game-cmd.ps1") @($pose.mod) | Out-Null }
        Start-Sleep $SettleSeconds
        Set-GameFront
        $shot = & (Join-Path $PSScriptRoot "xrsim-shot.ps1") -Out (Join-Path $Out $name) -Quiet
        $proj = @($shot.LayerTypes) -contains "projection"
        Add-Result $name "stereo" $proj "layers: $(@($shot.LayerTypes) -join ',')"
        foreach ($eye in "left", "right") {
            $img = if ($eye -eq "left") { $shot.Left } else { $shot.Right }
            $base = Join-Path $Baselines "${name}_$eye.png"
            if ($Rebaseline) {
                Copy-Item $img $base -Force
                Add-Result $name $eye $true "baseline written: $base"
            } elseif (-not (Test-Path $base)) {
                Add-Result $name $eye $false "no baseline at $base - run with -Rebaseline first"
            } else {
                $d = Get-MeanDiff $img $base
                Add-Result $name $eye ($d -le $MaxDiff) ("mean diff {0:N2} (max {1})" -f $d, $MaxDiff)
            }
        }
    }
} finally {
    if (-not $KeepRunning) {
        Stop-Process -Id $game.Pid -Force -ErrorAction SilentlyContinue
        # The next run refuses while any BioShock is up, so leave only once this one is gone.
        Wait-Process -Id $game.Pid -Timeout 30 -ErrorAction SilentlyContinue
    }
}

$results | Format-Table -AutoSize | Out-String -Width 200 | Write-Host
$failed = @($results | Where-Object Result -eq "FAIL").Count
Write-Host ("demo-test: {0} check(s), {1} failed. Captures in {2}" -f $results.Count, $failed, $Out)
exit $(if ($failed) { 1 } else { 0 })
