# xrsim-launch.ps1 - launch the game against the SIMULATED OpenXR runtime.
#
# A separate launcher rather than a -Sim switch on launch-game.ps1, because it
# must start the exe DIRECTLY: XR_RUNTIME_JSON is inherited from the parent
# process, and Steam launches the game itself, so going through Steam would mean
# setting the variable machine-wide - exactly what this design avoids. The
# guards are shared by CALLING launch-game.ps1 -PreflightOnly, so the two
# launchers cannot drift apart.
#
# The single most valuable check here is the runtime-name assertion. If
# XR_RUNTIME_JSON silently fails to take (an elevated shell, a bad manifest
# path, a 64-bit dll), the loader falls through to VDXR, nothing renders, and
# every later result is measured against the wrong runtime while the transcript
# claims otherwise. This throws instead.
#
# Usage:
#   $g = .\tools\xrsim-launch.ps1 -Game bs1
#   .\tools\xrsim-launch.ps1 -Game bs1 -AllowStale -WaitSeconds 120
#   .\tools\xrsim-launch.ps1 -Game bs1 -Controllers frame   # Steam Frame controllers
#   .\tools\xrsim-launch.ps1 -Inst a -Headset quest3       # a Quest 3 through Virtual Desktop (tools\xrsim\quest3-vdxr.ini)
#   .\tools\xrsim-launch.ps1 -Game bs1 -FpsCap 0            # BS1's desktop window at every frame
#   .\tools\xrsim-launch.ps1 -Game bs1 -RenderSize 3024x3024 # BS1 at the headset's render size
#   .\tools\xrsim-launch.ps1 -Game bs1 -Interactive          # play it: headset view window + mouse and keyboard
#   .\tools\xrsim-launch.ps1 -Game bs1 -Preview              # the headset view window only
#   .\tools\xrsim-launch.ps1 -Game bs1 -Interactive -Fullscreen   # the headset view full screen (F11 toggles)
#   .\tools\xrsim-launch.ps1 -Game bs1 -Runtime steamvr     # answer like the SteamVR shim (formats, spaces, images)
#   .\tools\xrsim-launch.ps1 -Game bs1 -NoCube             # VDXR without the cube layer, as measured on VD 1.1.0
#   .\tools\xrsim-launch.ps1 -Game bs1 -NoCylinder         # no cylinder layer: the F10 panel falls back to a flat quad
#   $g = .\tools\xrsim-launch.ps1 -Inst a                   # a BS1 copy made by instance.ps1, beside other copies
#                                                          # then: xrsim-cmd.ps1 / xrsim-shot.ps1 -Dir $g.Dir
#   .\tools\xrsim-launch.ps1 -Inst a -Hz 90                # a copy runs at 20 frames/s unless a test needs more
#   .\tools\xrsim-launch.ps1 -Inst a -Watch                # show its headset view on your desktop; the game stays on its own
#   .\tools\xrsim-launch.ps1 -Inst a -Sound                # a copy is silent unless asked, so it is not heard over a game
[CmdletBinding()]
param(
    [ValidateSet("bs1", "bs2", "bsi")][string]$Game = "bs1",
    [string]$GamePath = "",
    # A named BS1 copy (tools\instance.ps1): its own folder, log, settings and simulator state, so several run at once.
    [ValidatePattern('^[A-Za-z0-9_-]{0,32}$')][string]$Inst = "",
    [ValidateSet("touch", "frame")][string]$Controllers = "touch",
    # quest3: a Quest 3 through Virtual Desktop - view sizes and angles, Touch poses, the extensions VDXR offers.
    # "" keeps the simulator's own headset (or a headset.ini in -Dir).
    [ValidateSet("", "quest3")][string]$Headset = "",
    # Which real runtime the sim answers like: Virtual Desktop's VDXR, or our SteamVR shim (bvr_steamvr32) (issue #184).
    [ValidateSet("vdxr", "steamvr")][string]$Runtime = "vdxr",
    # No cube layer in the VDXR answer, as the VDXR 1.1.0 measured on a Quest 3 (issue #190).
    [switch]$NoCube,
    # No cylinder layer, so the mod's flat F10 panel fallback can be checked.
    [switch]$NoCylinder,
    [switch]$Release,
    [switch]$Force,
    [switch]$AllowStale,
    [switch]$NoInstall,
    [switch]$NoWaitSession,
    # Let an -Inst copy be heard, at the player's own master volume.
    [switch]$Sound,
    # The headset view window of an -Inst copy on your desktop, while the game stays on its own and takes no input.
    [switch]$Watch,
    # A window with both eyes as the headset shows them, every layer included (issue #183).
    [switch]$Preview,
    # -Preview plus the mouse-and-keyboard rig: keep the GAME focused, F8 toggles (docs/VERIFICATION.md 2.11).
    [switch]$Interactive,
    # The headset view window full screen on the game's monitor (F11 toggles it).
    [switch]$Fullscreen,
    [int]$WaitSeconds = 90,
    [string]$Dir = "$env:LOCALAPPDATA\BioshockVR\xrsim",
    # BS1's desktop window rate while frames go to the headset (-fpscap); a test run needs no more. 0 leaves it off.
    [int]$FpsCap = 10,
    # BS1's eye render for this launch (-vrres); a test run needs no more. "" keeps the size the game last ran at.
    [string]$RenderSize = "1024x1024",
    # The simulated headset's frames per second. 0: 20 for an -Inst copy nobody looks at, so it leaves the GPU to the
    # player's game, and the simulator's own 90 otherwise.
    [ValidateRange(0, 500)][int]$Hz = 0,
    [string[]]$ExtraArgs = @()
)

$ErrorActionPreference = 'Stop'

$repo   = Split-Path -Parent $PSScriptRoot
$config = if ($Release) { "RelWithDebInfo" } else { "Debug" }
$proc   = switch ($Game) { "bs2" { "Bioshock2HD" } "bsi" { "BioShockInfinite" }
                           default { "BioshockHD" } }
$exeName = "$proc.exe"
$modLog = switch ($Game) { "bs2" { "$env:LOCALAPPDATA\BioshockVR\bs2\bioshockvr.log" }
                           "bsi" { "$env:LOCALAPPDATA\BioshockVR\bsi\bioshockvr.log" }
                           default { "$env:LOCALAPPDATA\BioshockVR\bioshockvr.log" } }

if (-not $GamePath) {
    . (Join-Path $PSScriptRoot "lib\resolve-game-path.ps1")
    $GamePath = Resolve-BvrGamePath -Game $Game -Quiet
}
if ($Headset -and ($Controllers -ne "touch" -or $Runtime -ne "vdxr")) {
    throw "-Headset $Headset is Touch controllers through VDXR; drop -Controllers and -Runtime"
}
$gameUser = $env:USERPROFILE
$gameRoaming = $env:APPDATA
if ($Inst) {
    if ($Game -ne "bs1") { throw "-Inst is for BS1 only" }
    $GamePath = Join-Path (Split-Path -Parent $GamePath) $Inst
    $gameUser = Join-Path $env:USERPROFILE ".bvr\$Inst"
    $gameRoaming = Join-Path $gameUser "AppData\Roaming"
    if (-not (Test-Path (Join-Path $GamePath ".bvr-instance")) -or -not (Test-Path $gameUser)) {
        throw "no copy named '$Inst' - make it first: .\tools\instance.ps1 -Name $Inst -Build <build>"
    }
    $instData = Join-Path $env:LOCALAPPDATA "BioshockVR\inst\$Inst"
    $modLog = Join-Path $instData "bioshockvr.log"
    if (-not $PSBoundParameters.ContainsKey("Dir")) { $Dir = Join-Path $instData "xrsim" }
    $ExtraArgs = @("-bvrinst=$Inst", "-changevideo") + @($ExtraArgs)
}
$exe = Join-Path $GamePath $exeName
if (-not (Test-Path $exe)) { throw "game exe not found: $exe" }

# --- guard 0: elevation ------------------------------------------------------
# The loader reads XR_RUNTIME_JSON through a SECURE env path that returns
# nothing for a high-integrity process. From an elevated shell the sim is
# silently ignored and the game runs on the real runtime.
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if ((New-Object Security.Principal.WindowsPrincipal($id)).IsInRole(
        [Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "REFUSING: this shell is elevated. The OpenXR loader ignores " +
          "XR_RUNTIME_JSON in a high-integrity process, so the game would " +
          "silently run on the real runtime. Use a normal PowerShell window."
}

# --- guards 1 and 2: shared with the normal launcher -------------------------
if ($Inst) {
    # Other copies may run; only this one must not.
    $running = Get-Process $proc -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
    if ($running) { throw "REFUSING: the copy '$Inst' is already running (pid $($running.Id))." }
    Remove-Item (Join-Path $instData "command.txt") -Force -ErrorAction SilentlyContinue
    # The copy's own game setting, not -NOSOUND or a Windows mute: the sound code still runs, and the player's game keeps its volume.
    $volume = "0"
    if ($Sound) {
        $playerIni = Join-Path $env:APPDATA "BioshockHD\Bioshock\Bioshock.ini"
        $volume = if ((Test-Path $playerIni) -and (Get-Content $playerIni -Raw) -match '(?m)^MasterVolume=(\d+)') { $Matches[1] } else { "100" }
    }
    # No game rumble either: it goes through XInput to the player's real controllers. The mod's own haptics go to the simulator.
    # Default.ini too: the game can write the copy's settings anew from it during a start, and without these lines it plays at full volume.
    $latin1 = [Text.Encoding]::GetEncoding(28591)   # keeps every byte of the game's file
    $section = "[ShockGame.ShockUserSettings]"
    foreach ($ini in (Join-Path $gameRoaming "BioshockHD\Bioshock\Bioshock.ini"), (Join-Path $GamePath "Default.ini")) {
        if (-not (Test-Path $ini)) { continue }   # the game writes a missing Bioshock.ini from Default.ini
        $old = [IO.File]::ReadAllText($ini, $latin1)
        $text = $old -replace '(?m)^(MasterVolume|Vibration)=[^\r\n]*(\r?\n|$)', ''
        if (-not $text.Contains($section)) { $text = $text.TrimEnd() + "`r`n`r`n$section`r`n" }
        $text = $text.Replace($section, "$section`r`nMasterVolume=$volume`r`nVibration=False")
        if ($text -ceq $old) { continue }
        $date = (Get-Item $ini).LastWriteTimeUtc
        [IO.File]::WriteAllText($ini, $text, $latin1)
        # The game drops the copy's settings when Default.ini is newer than they are.
        if ($ini -like "*\Default.ini") { (Get-Item $ini).LastWriteTimeUtc = $date }
    }
    # The player's own output size, copied with their settings, would win over -vrres once a level is up.
    $menuIni = Join-Path $instData "menu-settings.ini"
    if ($RenderSize -match '^(\d+)x(\d+)$' -and (Test-Path $menuIni)) {
        $keep = @([IO.File]::ReadAllLines($menuIni) | Where-Object { $_ -notmatch '^P Output(Width|Height) ' })
        $size = $RenderSize -split 'x'
        [IO.File]::WriteAllLines($menuIni, [string[]]($keep + "P OutputWidth -1 - $($size[0])" + "P OutputHeight -1 - $($size[1])"))
    }
} else {
    & (Join-Path $PSScriptRoot "launch-game.ps1") -Game $Game -PreflightOnly -Force:$Force | Out-Null
}

# --- guard 3: the installed mod is older than what you just built -------------
$builtDll = Join-Path $repo "build\src\$config\bioshockvr.dll"
$instDll  = Join-Path $GamePath "bioshockvr.dll"
if (-not $AllowStale -and -not $Inst -and (Test-Path $builtDll) -and (Test-Path $instDll)) {
    # A link has its own date: follow it to the DLL (tools\switch-build.ps1).
    if ((Get-Item $instDll).LinkType -eq "SymbolicLink") { $instDll = @((Get-Item $instDll).Target)[0] }
    if ((Get-Item $instDll).LastWriteTimeUtc -lt (Get-Item $builtDll).LastWriteTimeUtc) {
        throw "the INSTALLED bioshockvr.dll is older than your build - run " +
              ".\tools\install.ps1 -Game $Game first (or pass -AllowStale)."
    }
}

if (-not $NoInstall) {
    & (Join-Path $PSScriptRoot "xrsim-install.ps1") -Release:$Release -Dir $Dir | Out-Null
}
$manifest = Join-Path $Dir "bvr_xrsim32.json"
if (-not (Test-Path $manifest)) { throw "no manifest at $manifest - run xrsim-install.ps1." }

# --- launch ------------------------------------------------------------------
if (-not $Hz -and $Inst -and -not ($Preview -or $Interactive -or $Fullscreen)) { $Hz = 20 }
$logBefore = if (Test-Path $modLog) { (Get-Item $modLog).LastWriteTimeUtc } else { [datetime]::MinValue }

if ($Game -eq "bs1" -and $FpsCap -gt 0 -and $ExtraArgs -notcontains "-fpscap") {
    $ExtraArgs = @($ExtraArgs) + @("-fpscap", "$FpsCap")
}
if ($Game -eq "bs1" -and $RenderSize -and $ExtraArgs -notcontains "-vrres") {
    $ExtraArgs = @($ExtraArgs) + @("-vrres", $RenderSize)
}

# A copy runs on a desktop of its own, so its window can't take the focus, the keyboard or the mouse from the player.
# The window scripts (game-shot, game-key, game-click) can't see it there; -Preview and -Interactive stay on the player's desktop.
$ownDesktop = $Inst -and -not ($Preview -or $Interactive -or $Fullscreen)
Add-Type -ErrorAction SilentlyContinue @'
using System; using System.ComponentModel; using System.Runtime.InteropServices; using System.Threading;
public static class BvrXrSimWin {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct StartupInfo {
    public int cb; public string reserved, desktop, title; public int x, y, w, h, cx, cy, fill, flags; public short show, cb2;
    public IntPtr reserved2, stdIn, stdOut, stdErr; }
  [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr process, thread; public int pid, tid; }
  [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
  [DllImport("user32.dll", SetLastError = true)] static extern bool SetThreadDesktop(IntPtr desktop);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern bool CreateProcess(string app, string args, IntPtr a, IntPtr b, bool inherit, int flags, IntPtr env, string dir, ref StartupInfo si, out ProcessInfo pi);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
  [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr RemoveProp(IntPtr h, string name);
  static IntPtr desk = IntPtr.Zero;
  public static int StartOnOwnDesktop(string exe, string args, string dir) {
    desk = CreateDesktop("bvrsim", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
    if (desk == IntPtr.Zero) throw new Win32Exception();
    var si = new StartupInfo(); si.cb = Marshal.SizeOf(typeof(StartupInfo)); si.desktop = "bvrsim";
    ProcessInfo pi;
    if (!CreateProcess(exe, "\"" + exe + "\" " + args, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi)) throw new Win32Exception();
    CloseHandle(pi.thread); CloseHandle(pi.process);
    return pi.pid;
  }
  // The next top-level window of one process, so another copy's dialog is never answered.
  static IntPtr Next(uint pid, IntPtr after, string cls, string title) {
    for (IntPtr h = after; (h = FindWindowEx(IntPtr.Zero, h, cls, title)) != IntPtr.Zero;) {
      uint owner; GetWindowThreadProcessId(h, out owner);
      if (owner == pid) return h;
    }
    return IntPtr.Zero;
  }
  // A thread only sees the windows of its own desktop.
  static T There<T>(Func<T> f) {
    if (desk == IntPtr.Zero) return f();
    T r = default(T); var t = new Thread(() => { if (SetThreadDesktop(desk)) r = f(); }); t.Start(); t.Join(); return r;
  }
  // A game started the normal way looks for a window with this mark, hands it its command line and quits.
  public static void Unmark(uint pid) {
    There(() => { for (IntPtr h = IntPtr.Zero; (h = Next(pid, h, null, null)) != IntPtr.Zero;) RemoveProp(h, "IsBrowser"); return 0; });
  }
  // Answers No on the revert-Options dialog; true when it was there.
  public static bool DismissRevert(uint pid) {
    return There(() => {
      IntPtr d = Next(pid, IntPtr.Zero, "#32770", "Message");
      IntPtr no = d == IntPtr.Zero ? d : FindWindowEx(d, IntPtr.Zero, "Button", "&No");
      if (no != IntPtr.Zero) SendMessage(no, 0x00F5, IntPtr.Zero, IntPtr.Zero);
      return no != IntPtr.Zero;
    });
  }
}
'@

$savedRuntime = $env:XR_RUNTIME_JSON
$savedDir     = $env:BVR_XRSIM_DIR
$savedControllers = $env:BVR_XRSIM_CONTROLLERS
$savedHeadset = $env:BVR_XRSIM_HEADSET
$savedPreview = $env:BVR_XRSIM_PREVIEW
$savedInput   = $env:BVR_XRSIM_INPUT
$savedFull    = $env:BVR_XRSIM_PREVIEW_FULL
$savedProfile = $env:BVR_XRSIM_RUNTIME
$savedCube    = $env:BVR_XRSIM_CUBE
$savedCyl     = $env:BVR_XRSIM_CYLINDER
$savedHz      = $env:BVR_XRSIM_HZ
$savedUser    = $env:USERPROFILE
$savedRoaming = $env:APPDATA
$savedOverlay = $env:SteamNoOverlayUIDrawing
try {
    $env:XR_RUNTIME_JSON = $manifest
    # No Steam overlay: when one closes with its game, SteamVR opens the dashboard over the game the player is in.
    $env:SteamNoOverlayUIDrawing = "1"
    $env:USERPROFILE     = $gameUser      # the game's settings and saves follow it
    $env:APPDATA         = $gameRoaming
    $env:BVR_XRSIM_DIR   = $Dir
    $env:BVR_XRSIM_CONTROLLERS = $Controllers
    if ($Headset) { $env:BVR_XRSIM_HEADSET = Join-Path $PSScriptRoot "xrsim\$Headset-vdxr.ini" }
    $env:BVR_XRSIM_PREVIEW = if ($Preview -or $Interactive -or $Watch) { "1" } else { $null }
    $env:BVR_XRSIM_INPUT   = if ($Interactive) { "1" } else { $null }
    $env:BVR_XRSIM_PREVIEW_FULL = if ($Fullscreen) { "1" } else { $null }
    $env:BVR_XRSIM_RUNTIME = $Runtime
    $env:BVR_XRSIM_CUBE   = if ($NoCube) { "0" } else { $null }
    $env:BVR_XRSIM_CYLINDER = if ($NoCylinder) { "0" } else { $null }
    $env:BVR_XRSIM_HZ     = if ($Hz) { "$Hz" } else { $null }
    Write-Host "launching $exeName directly with XR_RUNTIME_JSON -> the simulator"
    # -ArgumentList rejects an empty collection, so only pass it when there is
    # something to pass.
    $p = if ($ownDesktop) {
        $q = Get-Process -Id ([BvrXrSimWin]::StartOnOwnDesktop($exe, ($ExtraArgs -join ' '), $GamePath))
        $null = $q.Handle   # keeps ExitCode readable
        $q
    } elseif ($ExtraArgs -and $ExtraArgs.Count -gt 0) {
        Start-Process -FilePath $exe -WorkingDirectory $GamePath -ArgumentList $ExtraArgs -PassThru
    } else {
        Start-Process -FilePath $exe -WorkingDirectory $GamePath -PassThru
    }
} finally {
    # Restore immediately, so nothing else this shell runs inherits the sim.
    $env:XR_RUNTIME_JSON = $savedRuntime
    $env:BVR_XRSIM_DIR   = $savedDir
    $env:BVR_XRSIM_CONTROLLERS = $savedControllers
    $env:BVR_XRSIM_HEADSET = $savedHeadset
    $env:BVR_XRSIM_PREVIEW = $savedPreview
    $env:BVR_XRSIM_INPUT   = $savedInput
    $env:BVR_XRSIM_PREVIEW_FULL = $savedFull
    $env:BVR_XRSIM_RUNTIME = $savedProfile
    $env:BVR_XRSIM_CUBE   = $savedCube
    $env:BVR_XRSIM_CYLINDER = $savedCyl
    $env:BVR_XRSIM_HZ     = $savedHz
    $env:USERPROFILE     = $savedUser
    $env:APPDATA         = $savedRoaming
    $env:SteamNoOverlayUIDrawing = $savedOverlay
}

for ($i = 0; $i -lt 10; $i++) {
    Start-Sleep -Milliseconds 500
    if ($Inst) { [BvrXrSimWin]::Unmark($p.Id) }
}
if ($p.HasExited) {
    throw "the game exited within 5 s of a direct launch (exit $($p.ExitCode)). " +
          "Is the Steam client running? Start Steam, but do NOT launch the game from it."
}

if ($NoWaitSession) {
    return [pscustomobject]@{ Pid = $p.Id; Game = $Game; Exe = $exe; Log = $modLog; Dir = $Dir }
}

# --- wait for the mod to report a live session -------------------------------
# The revert-Options 'Message' dialog blocks the game before it ever presents, so
# a launcher that only waits will time out with a misleading "no session came up".
# Dismiss it here, the same way boot.ps1 does, rather than making every caller
# remember to. The dialog is a Remastered (BS1/BS2) prompt only - Infinite has no
# such dialog, so the probe is skipped there (its real launch hazard is the
# UNATTENDED attract-mode hang, which no dialog probe can fix - keep a driver at
# the menu).
$runtimeName = $null
$sessionUp   = $false
for ($i = 0; $i -lt $WaitSeconds; $i++) {
    if ($Inst) { [BvrXrSimWin]::Unmark($p.Id) }
    if ($Game -ne "bsi" -and [BvrXrSimWin]::DismissRevert($p.Id)) {
        Write-Host "dismissed the revert-Options dialog with No"
    }
    if (Test-Path $modLog) {
        $lines = Get-Content $modLog -ErrorAction SilentlyContinue
        foreach ($l in $lines) {
            if ($l -match "xr: instance created on runtime '([^']+)'") { $runtimeName = $Matches[1] }
            if ($l -match "xr: session running") { $sessionUp = $true }
        }
        if ($runtimeName -and $runtimeName -notlike "bvr-xrsim*") {
            throw "the simulator was NOT picked up - the mod is on runtime " +
                  "'$runtimeName'. XR_RUNTIME_JSON did not take: elevated shell, " +
                  "a bad manifest path, or a 64-bit dll. Every measurement from " +
                  "here would be against the wrong runtime."
        }
        if ($sessionUp) { break }
    }
    Start-Sleep -Seconds 1
}

if (-not $runtimeName) { throw "the mod never logged an XR instance within $WaitSeconds s (log: $modLog)." }
if (-not $sessionUp) {
    $hint = if ($Game -eq "bsi") {
        "Infinite presents from the menu, so no dialog should be blocking - check the log " +
        "for bring-up refusals, and make sure the menu is ATTENDED (the attract-mode hang " +
        "stops presents entirely)."
    } else {
        "The game may be sitting on the revert-Options dialog - dismiss it, or run " +
        "boot.ps1 -Attach."
    }
    throw "runtime '$runtimeName' loaded but no session came up within $WaitSeconds s. $hint"
}

# --- confirm frames are actually advancing -----------------------------------
$statePath = Join-Path $Dir "state.json"
function Read-State {
    for ($k = 0; $k -lt 5; $k++) {
        try { return Get-Content $statePath -Raw -ErrorAction Stop | ConvertFrom-Json } catch { Start-Sleep -Milliseconds 120 }
    }
    throw "could not read $statePath"
}
$s1 = Read-State
# A map load can hold the frames for some seconds.
for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Seconds 1
    $s2 = Read-State
    if ($s2.frame -gt $s1.frame) { break }
    $s1 = $s2   # state.json may still be the last run's, whose frame count was higher
}
if ($s2.frame -le $s1.frame) {
    throw "the simulator is loaded but produced no frames in 20 s (frame stuck at $($s1.frame))."
}

Write-Host "runtime '$runtimeName', session $($s2.sessionState), frame $($s2.frame) (+$($s2.frame - $s1.frame)/s)"

[pscustomobject]@{
    Pid          = $p.Id
    Game         = $Game
    Exe          = $exe
    Log          = $modLog
    Dir          = $Dir
    Runtime      = $runtimeName
    SessionState = $s2.sessionState
    Frame        = $s2.frame
}
