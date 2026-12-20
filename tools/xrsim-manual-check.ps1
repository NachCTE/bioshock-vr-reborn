# xrsim-manual-check.ps1 - prove the simulator's mouse-and-keyboard rig end to end.
#
# Drives the REAL low-level hook path (src/tools/xrsim/xrsim_window.cpp) with
# synthetic input and reads the rig back from state.json. Synthetic input
# normally passes straight through the hooks so the harness keeps working;
# this script turns on `input injected` for its run and off again afterwards.
#
# Needs a game running against the simulator with the rig on
# (`xrsim-launch.ps1 -Interactive`, or `xrsim-cmd.ps1 "input on"`), and the
# game focused - the hooks only act while a window of the game is foreground.
#
# Usage:
#   .\tools\xrsim-manual-check.ps1 -Game bs1
[CmdletBinding()]
param(
    [ValidateSet("bs1", "bs2", "bsi")][string]$Game = "bs1",
    [string]$Dir = "$env:LOCALAPPDATA\BioshockVR\xrsim"
)

$ErrorActionPreference = 'Stop'
if ($Game -eq "bsi") { & (Join-Path $PSScriptRoot "lib\assert-no-conflict.ps1") }

Add-Type @'
using System; using System.Runtime.InteropServices;
public class BvrManual {
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, int data, UIntPtr extra);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
}
'@

$proc = switch ($Game) { "bs2" { "Bioshock2HD" } "bsi" { "BioShockInfinite" } default { "BioshockHD" } }
$p = Get-Process $proc -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $p) { throw "$proc is not running" }
[void][BvrManual]::SetForegroundWindow($p.MainWindowHandle)
Start-Sleep -Milliseconds 300

function State { Get-Content (Join-Path $Dir "state.json") -Raw | ConvertFrom-Json }
function Cmd([string]$line) { & (Join-Path $PSScriptRoot "xrsim-cmd.ps1") $line -Dir $Dir | Out-Null }
function Key([byte]$vk, [bool]$down) {
    $scan = [byte][BvrManual]::MapVirtualKey($vk, 0)
    [BvrManual]::keybd_event($vk, $scan, $(if ($down) { 0 } else { 2 }), [UIntPtr]::Zero)
}
function Settle { Start-Sleep -Milliseconds 250 }
# Poll state.json until $pred holds or 2 s pass, and return the last state: a fixed
# sleep loses to a game that hitches (BS2 still streaming its level, for one).
function Until([scriptblock]$pred) {
    $deadline = [DateTime]::UtcNow.AddSeconds(2)
    do { $s = State; if (& $pred $s) { return $s }; Start-Sleep -Milliseconds 50 } while ([DateTime]::UtcNow -lt $deadline)
    return $s
}

$fails = 0
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "PASS  $what" } else { Write-Host "FAIL  $what"; $script:fails++ }
}

$s = State
if (-not $s.manualInput) { throw "manual input is off - launch with -Interactive or send 'input on'" }

Cmd "input injected on"
try {
    Cmd "reset"
    Settle

    # A held key deflects the stick; releasing it centres the stick.
    Key 0x57 $true                                # W
    $s = Until { param($x) $x.controls.stickL[1] -gt 0.99 }
    Check ($s.controls.stickL[1] -gt 0.99) "W holds the left stick up (stickL y = $($s.controls.stickL[1]))"
    Key 0x57 $false
    $s = Until { param($x) [math]::Abs($x.controls.stickL[1]) -lt 0.01 }
    Check ([math]::Abs($s.controls.stickL[1]) -lt 0.01) "releasing W centres it"

    # A mouse button pulls a trigger.
    [BvrManual]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)   # left down
    $s = Until { param($x) $x.controls.trigR -gt 0.99 }
    Check ($s.controls.trigR -gt 0.99) "left mouse button pulls the right trigger"
    [BvrManual]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)   # left up
    Check ((Until { param($x) $x.controls.trigR -lt 0.01 }).controls.trigR -lt 0.01) "and releases it"

    # Mouse right turns the head right (negative yaw).
    $y0 = (State).head.ypr[0]
    for ($i = 0; $i -lt 10; $i++) { [BvrManual]::mouse_event(0x0001, 20, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 15 }
    Settle
    $y1 = (State).head.ypr[0]
    Check ($y1 -lt $y0 - 5) "mouse right turns the head right (yaw $y0 -> $y1)"

    # Holding E and moving the mouse turns the right hand and unhooks it from the head.
    Key 0x45 $true; Start-Sleep -Milliseconds 100
    for ($i = 0; $i -lt 10; $i++) { [BvrManual]::mouse_event(0x0001, 0, -20, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 15 }
    Settle
    Key 0x45 $false; Settle
    $s = State
    Check (-not $s.handR.followsHead) "grabbing the right hand unhooks it from the head"
    Check ([math]::Abs((State).head.ypr[1]) -lt 0.5) "the head did not pitch while the hand was held"

    # F9 cycles the preview's eyes; each change rebuilds the window's swapchain.
    if ((State).preview) {
        foreach ($want in "left", "right", "both") {
            Key 0x78 $true; Key 0x78 $false; Start-Sleep -Milliseconds 400   # F9
            Check ((State).previewEyes -eq $want) "F9 shows $want"
        }
        $log = Get-Content (Join-Path $Dir "xrsim.log") -Tail 40
        Check (-not ($log -match "preview swapchain failed")) "the preview swapchain rebuilt on every change"
    }

    # The toggle key turns the rig off: W then reaches nothing.
    Key 0x77 $true; Key 0x77 $false; Settle      # F8
    Check (-not (State).manualInput) "F8 turns manual input off"
    Key 0x57 $true; Settle
    Check ([math]::Abs((State).controls.stickL[1]) -lt 0.01) "with it off, W does not move the stick"
    Key 0x57 $false
    Key 0x77 $true; Key 0x77 $false; Settle
    Check ((State).manualInput) "F8 turns it back on"
} finally {
    Cmd "input injected off"
    Cmd "reset"
}

if ($fails) { throw "$fails manual-input check(s) failed" }
Write-Host "manual input: all checks passed"
