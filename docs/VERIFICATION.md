# Verification catalog - what can be checked, and by which tool

Read the decision table first. It maps **what you want to verify** to a tool, a
command, and how to read the result numerically.

Three tiers, and the difference matters:

1. **Numeric** - a number in a file decides pass or fail. No human, no judgement.
   Most per-change work lives here.
2. **Flat visual** - a picture an agent can compare against another picture with
   `img-diff.ps1`. Still no human, but the oracle is a threshold, not an opinion.
3. **Headset-only** - a person wearing the Quest 3 forms an opinion. Comfort,
   judder, world scale. The simulator does not touch this tier and never will.

The simulator moved a large amount of work from tier 3 to tiers 1 and 2. It did
not abolish tier 3. Asking the user to put the headset on for something the
simulator could have answered wastes a test session; claiming a simulator pass
settles a tier-3 question is worse.

---

## 1. The decision table

| I want to verify... | Tool | Command | How to read the result |
|---|---|---|---|
| The simulator itself works | `xrsim-selftest.ps1` | `.\tools\xrsim-selftest.ps1` | exit 0 = healthy. **Exit 1 = the SIM is broken; do not go looking in the mod** |
| **Play a change by hand, no headset** | `xrsim-launch.ps1 -Interactive` | `.\tools\xrsim-launch.ps1 -Game bs1 -Interactive` | The "xrsim headset view" window shows both eyes with every layer; mouse and keyboard are the headset and controllers, F8 toggles. See 2.11 |
| The mod opens an XR session at all | `xrsim-launch.ps1` | `.\tools\xrsim-launch.ps1 -Game bs1` | Returns `Runtime = bvr-xrsim` (`bvr-xrsim as SteamVR` with `-Runtime steamvr`), `SessionState`, `Frame`. Any other runtime name throws |
| **BS1 starts in a save or a level, no logos or menu** | `xrsim-launch.ps1` | `.\tools\xrsim-launch.ps1 -Game bs1 -Release -ExtraArgs '-nointro','-loadsave'` (also `-loadsave=<name>`, `-loadmap=<map>`; `docs/bioshock1/TESTING.md`) | Log: `[quickboot] <map> is up after <n> ms` |
| **BS1 regression run on the test map VRTest** | `demo-test.ps1` | `.\tools\demo-test.ps1` (`-Rebaseline` first; `-Check grid\|turn\|down\|weapon` for one pose) | One PASS/FAIL row per check: the kit is on, each pose is stereo, each eye is within `-MaxDiff` of its baseline. Exit 0 = all passed. Needs a `-Dev` build and `install.ps1 -DemoMap`; baselines live in `%LOCALAPPDATA%\BioshockVR\baselines\vrtest` and never go into the repo |
| The game reaches gameplay unattended | `boot.ps1` | `powershell -ExecutionPolicy Bypass -File .\tools\boot.ps1 -Attach` | exit 0 + `GAMEPLAY REACHED`; detector is `view state: GAMEPLAY` in the mod log |
| Frames are actually being submitted | `xrsim-state.ps1` | `.\tools\xrsim-state.ps1 -For "frame+60"` | Completes inside ~1 s at 90 Hz. `layersLastFrame >= 1` |
| Stereo produces two different eyes | `xrsim-shot` + `img-diff` | `$s = .\tools\xrsim-shot.ps1 -Out a`<br>`.\tools\img-diff.ps1 -A $s.Left -B $s.Right` | `$s.ProjViews -eq 2`; mean-abs-diff well above the ~0.4 noise floor. Near 0 = both eyes are the same image |
| The eye separation is real | capture JSON | `$s.EyeSeparationM` | Must equal the configured IPD (0.063 by default) to ~1e-5 |
| The claimed FOV matches the eye | capture JSON | `$s.ClaimRatioH` | 1.0 = the game's claim matches what the eye sees. Session 28's warp was 1.84. Anything off 1.0 is magnification in the headset |
| Head look drives the camera | `xrsim-cmd` + `img-diff` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\headlook.xrs` | `img-diff` between captures rises monotonically with yaw and sits well above 0.4 |
| **The room shows around a loading screen** | `xrsim-shot.ps1` | load a save, `game-cmd "vrroom capture"` (8 s; or sweep the head by hand), capture gameplay at `head rot <yaw> <pitch> 0`, then `sim-load-save.ps1 -FromPause` and capture the same poses during the load | `$s.LayerTypes` is `{cube, quad}`; each loading PNG shows the gameplay PNG's view at that pose without hands or gun, the board a circle. `rooms\<map>.cube` exists; `vrroom status` names the map and the saved room |
| **The aim laser is on screen** | `xrsim-shot.ps1` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\laser.xrs` | `$s.QuadLayers` jumps by the dot count. **No other tool in this repo can answer this** - quad layers never appear in a window screenshot |
| **The HUD quad is on screen** | `xrsim-shot` + `img-diff -Bands` | shot with and without `vrhud`, then `img-diff -A off_left.png -B on_left.png -Bands 16` | A `quad` layer in `space: view`; the CHANGED rows/cols bound its position |
| A quad layer, not the world, is what changed | two captures | capture, toggle the layer, capture again | `img-diff` between them isolates exactly the quad contribution |
| A controller button reaches the game | `xrsim-cmd.ps1` | `.\tools\xrsim-cmd.ps1 "btn a press 150"` | The mod's `vrinput status` counters, or the in-game effect via `img-diff` |
| A thumbstick moves the player | `xrsim-cmd.ps1` | `.\tools\xrsim-cmd.ps1 "stick l 0 1"` ... `"stick l center"` | before/after captures, `img-diff` well above 0.4 |
| **Is the viewmodel glued to the view or the world?** | `xrsim-run.ps1` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\coupling-viewmodel.xrs` | `img-diff -Grid 16`: the viewmodel's block quiet while the world is loud = view-locked (correct). See 2.8 |
| **Does the weapon model follow the controller?** | `xrsim-run.ps1` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\coupling-hand.xrs` | Head static, controller swept: a large LOCALISED image change. A noise-floor diff is a finding, not a pass. See 2.8 |
| **Is the aim in sync with the weapon model?** | capture JSON | same sequence, read `$s.AimRayMaxDev` | Constant across every controller position = in sync. Growing as the controller swings out = drifted apart |
| **Does the world warp or swim under 6DOF?** | `xrsim-run.ps1` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\world-6dof.xrs` | `ClaimRatioH` ~1.0 at every yaw AND pitch, not just at zero |
| The unfocused-pacing regression (session 33) | `xrsim-run.ps1` | `.\tools\xrsim-run.ps1 -Path .\tools\xrsim\unfocused-pacing.xrs` | The `@fps` steps must all pass. Frame rate holding through FOCUSED -> VISIBLE -> FOCUSED is the check; the session-state transition alone proves nothing. **Scope: this measures the mod against the SIM's model of focus loss, not VDXR's** |
| A headset going idle mid-session | `xrsim-cmd.ps1` | `.\tools\xrsim-cmd.ps1 "idle on 5000"` | With `vrpace thread on` the flat window keeps presenting; with `thread off` it stalls. Two log lines prove the session-28 fix |
| Connecting the headset mid-game | `xrsim-cmd.ps1` | `"hazard nosystem on"` ... `"hazard nosystem off"` | Mod logs `no headset connected ... will keep retrying quietly`, then a full bring-up with no restart |
| Teardown and clean re-bring-up | `xrsim-cmd.ps1` | `.\tools\xrsim-cmd.ps1 "hazard waitfail 1"` | Mod logs the failure, `session teardown`, then a fresh session after its 5 s cooldown |
| A flat (non-VR) render change | `game-shot` + `img-diff` | `.\tools\game-shot.ps1 -Out a.png` ... `.\tools\img-diff.ps1 -A a.png -B b.png` | Standing-still noise ~0.4; a real FOV change reads 4-7. Do it in a loaded save, never at the menu |
| Which screen region an effect covers | `img-diff` | `.\tools\img-diff.ps1 -A a.png -B b.png -Grid 16` | ASCII coverage map + `bbox=`. Flat top/bottom rows with every column changed = letterbox |
| Projection tangents / lens clusters | `dumpframe` + `decode-framedump` | `.\tools\game-cmd.ps1 "dumpframe full"` then `.\tools\decode-framedump.ps1 -Path <file>` | ONE cluster = the foreground lens matches the world; TWO = it does not |
| An input pipeline is deterministic | `vrrec` | `game-cmd "vrrec start"` ... `"vrrec play"` | `[rec] REC/PLAY mark` lines compare number for number |
| An engine value's address | `memscan` family | `game-cmd "memscani 100"` ... | Results in the mod log; narrow with rescan, then poke + shot + `img-diff` |
| **Comfort, judder, latency, lens warp** | **HUMAN, in the headset** | - | The sim models no distortion, no timewarp, no real display cadence |
| **World scale, IPD, "does the weapon swim"** | **HUMAN, in the headset**, via the F10 overlay | - | Anything judged by eye must be an overlay control, built before the test is asked for |

---

## 2. The simulated runtime (`bvr_xrsim32`)

### 2.1 What it is, and what it is not

`bvr_xrsim32.dll` is a purpose-built 32-bit OpenXR runtime that presents as a
Quest 3 with Touch controllers, or with Steam Frame controllers when launched with
`xrsim-launch.ps1 -Controllers frame` (section 2.4). It reports the same system name, layer limit, swapchain limit and
feature level the real device reported on this machine (recorded in
`docs/bioshock1/ENGINE_NOTES.md`), accepts the same session/swapchain/layer
calls VDXR does, and composites the submitted layers into per-eye PNGs the way a
compositor would.

**Which runtime it answers like** (`xrsim-launch.ps1 -Runtime vdxr|steamvr`, default `vdxr`, issue #184).
The two paths to the headset offer the mod different things, and the mod takes different branches for each.
`vdxr` answers like Virtual Desktop's VDXR: its D3D11 swapchain format list in its order, the cube layer, the STAGE space, and three images per swapchain.
`steamvr` answers like our SteamVR shim (`src/tools/ovrshim`): D3D11 alone with no cube layer, the four 8-bit formats, LOCAL and VIEW only, and one image per swapchain.
With `steamvr` the mod puts the room snapshot under the screen as a projection layer, as it does on Steam Link.
It also names the runtime `bvr-xrsim as SteamVR`, because the mod draws the hands into the eyes only when the name contains `SteamVR`.
In both, swapchain images are TYPELESS textures as on the real runtimes, so a view the mod creates with a null description fails in the simulator too.
The sim log says which runtime it answers as on the instance line.

**Where LOCAL starts, and what a recenter does** (issue #190, measured on a Quest 3 with VDXR 1.1.0 on 2026-12-20).
VDXR hands the first frames a stale LOCAL: in two runs the head read 0.38 m up and 0.55 m forward, then 1.2 m down.
0.4-0.8 s after the session runs it moves LOCAL onto the head and queues a change event for LOCAL and one for STAGE, each with `poseValid` false and an identity pose.
From then on the head sits at the LOCAL origin at its own height, not the floor's, with a yaw within a few degrees of the head's.
A system recenter (holding the Meta button) does the same again, height included: after a crouch the head still read 0.000 m.
The mod's own recenter (both stick clicks held) does not touch LOCAL.
The sim copies this under `vdxr`: LOCAL starts at the floor with the head 1.6 m up, and 300 ms after FOCUSED it moves onto the head with the two events.
Each `recenter` repeats it.
Under `steamvr` LOCAL stays SteamVR's standing space, the floor in the middle of the play area, and `recenter` changes nothing: the shim never queues the event (`ovrshim_main.cpp`), which is read from the code, not measured.

That VDXR also offered no cube layer, so the mod put the room under the screen as a projection layer.
`xrsim-launch.ps1 -NoCube` (`BVR_XRSIM_CUBE=0`) answers as VDXR without it; without the switch the sim still offers the cube, which other VDXR versions may have.

The sim also offers `XR_KHR_composition_layer_cylinder`, which the mod uses for the curved F10 panel.
A shot lists that layer with `"type": "cylinder"`, its `radiusM`, `centralAngleDeg`, `aspectRatio`, `orient` and `pose` (the cylinder's centre, the head when F10 opened).
The compositor draws it as a 32-column strip, so the eye capture shows the curve.
`xrsim-launch.ps1 -NoCylinder` (`BVR_XRSIM_CYLINDER=0`) withholds the extension, and the panel must then come back as a flat `quad`.

`BVR_XRSIM_AUDIO=<endpoint id>` in the environment makes the sim name that Windows output as the headset's (`XR_OCULUS_audio_device_guid`, as VDXR does).
The mod must then log `[audio] FMOD plays on driver ...` with that output's name; without the variable a sim run keeps Windows' default output.

It exists because BioShock is 32-bit and essentially nothing ships a 32-bit
OpenXR runtime - not Meta XR Simulator (x64, for Unity/Unreal editors), not
OpenXR-Simulator (x64), not `ox` (no D3D11). An OpenXR API layer cannot fill the
gap either: a layer needs a working runtime underneath, and with no headset VDXR
returns `XR_ERROR_FORM_FACTOR_UNAVAILABLE` so there is no session to intercept.

**It does NOT model:**

- lens distortion or chromatic aberration - "does the edge warp" is unanswerable
- timewarp, ASW or reprojection - judder and dropped-frame feel are unanswerable
- real display cadence or motion-to-photon latency - comfort is unanswerable
- VDXR's Wi-Fi encode and stream path, which dominates its real timing
- guardian, passthrough, hand tracking, haptics realism

What it proves is **geometry, content and protocol**: what was submitted, to
which layer, at what pose, with what FOV, and whether the two eyes differ.

**A pacing bug that reproduces in the sim is real. One that does not may still
exist on VDXR**, whose focus-granting behaviour is modelled here, not
reproduced. `focus policy vdxr|permissive` exists so neither reading is baked in.

### 2.2 How it is selected

Per-process, via the `XR_RUNTIME_JSON` environment variable, which the OpenXR
loader checks **before** the registry. `xrsim-launch.ps1` sets it, starts
`BioshockHD.exe` directly, and restores the variable in a `finally`.

**The registry is never touched.** The machine's ActiveRuntime stays on VDXR, so
putting the Quest 3 on still works with no switching, and a normal
`launch-game.ps1` run is completely unaffected.

Two traps, both of which fail by **silently falling back to VDXR**:

1. **An elevated shell.** The loader reads `XR_RUNTIME_JSON` through a secure-env
   path that returns nothing for a high-integrity process. `xrsim-launch.ps1`
   refuses to run elevated.
2. **A bad manifest path, a BOM in the JSON, or a 64-bit DLL.**
   `xrsim-install.ps1` checks the DLL's PE machine is `0x014C` and writes an
   absolute `library_path` with no BOM.

`xrsim-launch.ps1` then asserts the runtime **name** in the mod log and throws on
anything that does not start with `bvr-xrsim`. **Never skip that check** - it is the only
thing standing between you and a whole session of measurements taken against the
wrong runtime.

### 2.2b Boot headset profile

A client that reads `xrEnumerateViewConfigurationViews` once and sizes its swapchains from it cannot be tested with a `fov` command sent after start.
An optional headset profile sets the system name, each eye's recommended and maximum image size and each eye's FOV from the first instance on, and stays for the life of the process.
The sim reads the ini file named by `BVR_XRSIM_HEADSET`, else `headset.ini` in the sim directory, else uses its built-in Quest 3.
A named file that is missing, or a profile with a missing key, a size of zero or above 16384 or an empty, inverted or 180-degree FOV fails `xrCreateInstance`; nothing is half applied.
`state.json` reports the profile in `headsetProfile` and the sizes in `recommendedViews`.

```ini
[headset]
systemName=Meta Quest 3
[left]
width=2064
height=2208
; maxWidth and maxHeight are optional, 16384 by default
fovLeft=-54
fovRight=44
fovUp=55
fovDown=-55
[right]
width=2064
height=2208
fovLeft=-44
fovRight=54
fovUp=55
fovDown=-55
```

FOV angles are in degrees, left and down negative.
Two optional sections describe the runtime and the controllers; without them nothing changes:

```ini
[runtime]
; layers and extensions offered: cube (1), frameExtension (0; Touch stays in the hands)
cube=0
frameExtension=1
; 1: an action bound only for other controllers stays dead, as on VDXR (0)
oneProfile=1
[controllers]
; the aim pose in the grip pose's frame: degrees, and meters with y up and z back (-40 and 0)
aimPitch=-60
aimX=0
aimY=-0.0673
aimZ=-0.0735
```

**`xrsim-launch.ps1 -Headset quest3`** starts the sim as a Quest 3 through Virtual Desktop, from `tools/xrsim/quest3-vdxr.ini`, where each number has its source.
It takes the Touch controllers and VDXR, so it refuses `-Controllers` and `-Runtime`; an `-Inst` copy still runs at 20 Hz, and `-Hz 72`, `80`, `90` or `120` gives a rate the headset has.
The runtime name stays `bvr-xrsim`, because the launcher checks it and the mod only looks for `SteamVR` in it.
The eye size is the panel's: the size VDXR recommends follows Virtual Desktop's quality setting and is not measured.
`hand <h> point` drops the profile's grip-to-aim turn, so the gun, which follows the grip, does not follow it: to aim level, pitch the grip up instead (`hand r grip pose 0.18 1.35 -0.35 0 60 0`).
It cannot show VDXR's frame timing, the stream (compression, latency, dropped frames), Virtual Desktop's own overlay, hand tracking, or comfort.

To copy a real headset, take the `xr: view config recommends` and `xr: headset fov half-angles` lines from the mod log on that headset.
`reset` and `fov profile` go back to the profile's FOV; `fov quest3` sets the built-in Quest 3 one.

### 2.3 The scripts

| Script | Job |
|---|---|
| `xrsim-install.ps1` | Write the manifest, create the control dir, clear stale files. Throws if the DLL is missing or not x86 |
| `xrsim-launch.ps1` | Preflight, launch the exe directly with the env var, wait for a live session, assert the runtime name |
| `xrsim-cmd.ps1` | Send control lines and WAIT for the applied-count acknowledgement. Throws on a rejected command |
| `xrsim-shot.ps1` | Capture per-eye PNGs + the JSON sidecar; returns a parsed object. `-Out` also copies the `_marked` and `_src<i>` PNGs when those are on |
| `xrsim-state.ps1` | Read `state.json`, or wait on a `-For` predicate |
| `xrsim-run.ps1` | Run a `.xrs` sequence from `tools\xrsim\` |
| `xrsim-selftest.ps1` | Is the sim healthy? Run before blaming the mod |
| `xrsim-manual-check.ps1` | Does the mouse-and-keyboard rig work end to end? Drives the real hooks with synthetic input on a running `-Interactive` game (2.11) |
| `instance.ps1` | Make a BS1 copy in `Build\<name>\` with its own mod build, for a run in parallel with other copies. Start it with `xrsim-launch.ps1 -Inst <name>` (silent, no rumble, and on a Windows desktop of its own, so it never takes the focus, at 20 frames/s; `-Hz 90` for full speed, `-Watch` to see its headset view on your desktop (`preview on` and `preview off` do that in a running copy), `-Sound` to hear it, `-Preview` to have its window on your desktop for `game-shot.ps1`, `game-key.ps1` or `game-click.ps1`), then pass the returned `Dir` to `xrsim-cmd.ps1`, `xrsim-shot.ps1` and `xrsim-state.ps1`, and use `game-cmd.ps1 -Inst <name>`. Its log, `command.txt` and sim state are in `<data>\inst\<name>\`, its game settings and saves in `<user>\.bvr\<name>\` |

Two existing scripts gained one flag each:

- `launch-game.ps1 -PreflightOnly` - run the guards without launching, so
  `xrsim-launch.ps1` reuses them rather than reimplementing them.
- `boot.ps1 -Attach` - **mandatory in sim mode.** Without it, `boot.ps1` calls
  `Start-Process steam://rungameid/409710`, Steam does not know about a directly
  launched process, and you get a SECOND `BioshockHD.exe` on the real runtime.

### 2.4 Control commands

Angles in **degrees**, positions in **metres**, OpenXR axes (+X right, +Y up,
-Z forward). `<h>` is `l` or `r`. A duration ending in `f` counts **frames**
instead of milliseconds, which is the deterministic form under `pace step`.

Every command applies at a frame boundary, and a whole batch applies atomically -
`head pose ... ; trigger r 1.0 ; step 1` lands as one instantaneous rig change.

**Head**

| Command | Effect |
|---|---|
| `head pos <x> <y> <z>` | absolute position |
| `head rot <yaw> <pitch> <roll>` | absolute orientation |
| `head pose <x> <y> <z> <yaw> <pitch> <roll>` | both |
| `head move <dx> <dy> <dz>` | relative, world axes |
| `head movelocal <dfwd> <dright> <dup>` | relative, head axes |
| `head turn <dyaw> <dpitch> <droll>` | relative rotation |
| `head to <x> <y> <z> <y> <p> <r> <ms>` | smooth move (slerp + lerp, smoothstep) |
| `head orbit <degPerSec> <ms>` | continuous yaw sweep - the head-coupling instrument |
| `head height <m>` | eye height only (default 1.6) |
| `head valid on\|off` | drop tracking; `xrLocateSpace` clears the VALID bits |
| `recenter` | re-origin LOCAL on the current head pose and queue the LOCAL and STAGE change events, as VDXR does (2.1). Ignored under `-Runtime steamvr` |

**Hands**

| Command | Effect |
|---|---|
| `hand <h> grip pose <x> <y> <z> <y> <p> <r>` | absolute grip pose (also `pos` / `rot`) |
| `hand <h> aim pose ...` | absolute aim pose |
| `hand <h> point <yaw> <pitch>` | aim relative to where the head is looking |
| `hand <h> follow head on\|off` | park the hand at a head-local offset (default on) |
| `hand <h> offset <fwd> <right> <up>` | that offset |
| `hand <h> aimtrim <pitch> <yaw>` | grip-to-aim separation. Default -40 pitch, because on Touch the grip pose runs along the HANDLE and the aim pose along the pointing direction |
| `hand <h> valid on\|off` | untracked hand; the mod falls back to the view ray. Its controller model stays placed at the grip pose, as SteamVR leaves the model of a sleeping controller |
| `hand <h> tracking lost\|ok` | the pose stays valid but the TRACKED bits drop, as a controller that lost tracking reports; unlike `valid off` the pose is still delivered |
| `hands reset` | both back to default, tracking restored |
| `gaze rot <yaw> <pitch>` | where the eyes look, against the head; the first one opens them. Only when the game was launched with `$env:BVR_XRSIM_GAZE = '1'`: a Quest 3 tracks no eyes, so the sim offers `XR_EXT_eye_gaze_interaction` only then |
| `gaze jitter <deg>` | an offset of up to this much on both axes, new at every instant |
| `gaze off` | the eyes are not seen: the action is inactive |
| `controllers sleep\|wake` | both controllers drop or return, as when they sleep or are switched off. While asleep `xrGetCurrentInteractionProfile` returns `XR_NULL_PATH`, every action is inactive and the action poses are untracked. The app gets one `XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED` at its next focused `xrSyncActions`, and again on wake |

**Buttons and axes**

The simulator converts across path types as real runtimes do.
A boolean action bound to a trigger or squeeze value reads pressed from 0.6 and released below 0.4, and holds its state in between.
A float action bound to a button reads 1.0 while it is down and 0.0 otherwise.
`changedSinceLastSync` and `isActive` follow the converted value.

| Command | Effect |
|---|---|
| `btn a\|b\|x\|y\|menu down\|up\|press [ms\|Nf]` | face buttons; press defaults to 150 ms |
| `click <h> down\|up\|press [ms\|Nf]` | thumbstick click |
| `thumbrest <h> on\|off` | capacitive thumbrest touch |
| `trigger <h> <0..1>` / `trigger <h> pull [ms]` | analog trigger |
| `grip <h> <0..1>` / `grip <h> squeeze [ms]` | analog squeeze (drives the mod's 0.70/0.55 hysteresis) |
| `stick <h> <x> <y>` / `stick <h> center` | thumbstick, raw pre-deadzone |
| `input clear` | everything released |

**Steam Frame controllers** (`xrsim-launch.ps1 -Controllers frame`)

Only the controllers change; the headset is still the Quest 3. The simulator then offers
`XR_VALVE_frame_controller_interaction`, and a Touch-only binding reads inactive, as on the
device. `x` and `y` are on the right controller, `menu` too, and there is no thumbrest.

| Command | Effect |
|---|---|
| `btn bumper_l\|bumper_r down\|up\|press [ms\|Nf]` | the bumpers, separate from `grip` |
| `btn dpad_up\|dpad_down\|dpad_left\|dpad_right ...` | the left controller's d-pad |
| `btn view ...` | the left controller's view button |

With Touch controllers these are refused with an error in the acknowledgement.

**Controller models**

Set `BVR_XRSIM_CONTROLLER_MODEL` to a `.glb` file before the launch, and the simulator offers
`XR_EXT_interaction_render_model` with that file as both controllers, at the grip pose. SteamVR ships some under
`SteamVR\resources\rendermodels\vr_glove\`. The log line `xr: controller model ready` says the mod read it.

**Pacing**

| Command | Effect |
|---|---|
| `pace free [hz]` | free-run; without `hz` the rate stays as it is. A run starts at `xrsim-launch.ps1 -Hz` (`BVR_XRSIM_HZ`), else 90 |
| `pace step` / `step [n]` | `xrWaitFrame` blocks until n frames are granted |
| `pace turbo` | never block |
| `step timeout <ms>` / `step onstarve advance\|hold` | starvation policy (default: advance) |
| `refresh <hz>` | display period and free-run rate |
| `idle on <ms>` / `idle off` / `idle max <ms>` | headset-idle stall, hard-capped at 20 s |

**Session state and hazards**

| Command | Effect |
|---|---|
| `state ready\|synchronized\|visible\|focused\|stopping\|exiting\|idle` | force a transition |
| `focus lose [ms]` / `focus regain` | the session-33 reproduction |
| `focus policy vdxr\|permissive` / `focus frames <n>` | whether regaining FOCUSED requires submitted frames |
| `hazard nosystem on\|off` | `xrGetSystem` returns FORM_FACTOR_UNAVAILABLE |
| `hazard waitfail\|beginfail\|endfail [n]` | next n calls return SESSION_LOST |
| `hazard swapchainfail\|attachfail on\|off` | creation / attach failures |
| `hazard clear` | all off |
| `instanceloss` | queue INSTANCE_LOSS_PENDING |

**Optics and capture**

| Command | Effect |
|---|---|
| `ipd <mm>` | default 63 |
| `fov <halfH> <halfV>` | symmetric-outer shorthand; `fov 54 55` gives the mod's log line `h=54.0 v=55.0`. The sim DEFAULTS are pinned to these measured VDXR values since session 37 (they were the published-figure guess h=55 v=48 before - wide and short, while the real eye is square) |
| `fov eye <h> <l> <r> <u> <d>` | full asymmetric, degrees |
| `fov quest3` | the built-in measured Quest 3 FOV |
| `fov profile` | the boot headset profile's FOV (2.2b), or the Quest 3 one without a profile |
| `worldscale <s>` | scale head/hand translations |
| `shot [name]` | capture the next frame |
| `capture next <n>` / `every <n>` / `off` | capture scheduling |
| `capture size <w> <h>` | per-eye pixels (default 1032x1104) |
| `capture marks on\|off` | also write `<name>_marked.png` (side by side) with every quad layer outlined, at least 16 px: yellow head-locked, magenta thin (laser dots and beam pieces), cyan every other quad (HUD and menu panels, but also the menu sign and the controller models). A laser dot is only a few pixels across at the default size, so this is how to find it by eye. Every shot JSON carries each quad's `footprintL`/`footprintR` (projected eye pixels) whatever this says |
| `capture sources on\|off` | also write `<name>_src<i>.png`: quad layer `i`'s source subimage as the app released it, alpha kept. Answers "is it already wrong in the app's image, or in the compositing" |
| `compose always\|oncapture` | whether to composite on non-capture frames (default oncapture, so idle cost is zero) |
| `preview on\|off\|both\|left\|right` | the headset view window and which eyes it shows (2.11) |
| `input on\|off`, `input injected on\|off`, `keymap reload` | the mouse-and-keyboard rig; let synthetic input drive it; re-read `keymap.ini` (2.11) |

**Misc**: `reset`, `status`, `log <text>` (a marker line, to correlate with the
mod log), `runtimename <s>`, `systemname <s>`, `profile touch|simple`.

### 2.5 `state.json`

Written to `%LOCALAPPDATA%\BioshockVR\xrsim\state.json`, atomically replaced, at
20 Hz free-running and every frame under `pace step`. Key fields:

| Field | Meaning |
|---|---|
| `runtime` | Must start with `bvr-xrsim`. Anything else and you are on the real runtime |
| `frame`, `waitFrames`, `beginFrames`, `endFrames` | The frame gate. `waited - begun` and `begun - ended` expose the mod's 1:1 discipline |
| `framesDiscarded`, `endsOutOfOrder` | Protocol violations, counted rather than fatal |
| `beginsWithoutWait`, `waitsNotBegun`, `imageOrderErrors`, `layersRejected`, `lastLayerError` | Call-order and submission checks. A begin with no wait before it, an acquire/wait/release out of order and a layer a runtime cannot composite (never-released swapchain, `imageArrayIndex` past the array, `imageRect` outside the swapchain, a projection without two views) return the error a real runtime returns; a wait before the previous one is begun is only counted |
| `sessionState`, `sessionRunning`, `actionsAttached` | Session status |
| `hapticRejects` | xrApplyHapticFeedback calls a conformant runtime refuses: wrong action type, action set not attached, amplitude outside 0..1, negative duration. A pulse while not FOCUSED returns XR_SESSION_NOT_FOCUSED and is not counted |
| `paceMode`, `refreshHz`, `stepsPending`, `idleBlockMs` | Pacing |
| `layersLastFrame`, `projectionViews`, `quadLayers` | The live layer census, updated every frame |
| `eyeAgeL/R`, `eyeAgeMaxL/R`, `eyeReleasedOnFrameL/R` | Per-eye freshness of the last projection submit, in frames, **every frame** (not only when `hash` is armed): 0/0 is a healthy pair, 1+ is an eye showing a held image. Max since `reset`. Complements `eyeHash` (WHAT each eye showed) with how OLD it was |
| `eyeSameSwapchain`, `projSubmits`, `projMonoSubmits`, `projStaleSubmits` | Both views on one swapchain (the mono path), and the cumulative classification of every projection submit |
| `endPhaseMs` | xrEndFrame time minus its displayTime (negative = closed before its slot) |
| `capNonBlackL/R`, `quadAlphaPct` | The last CAPTURE's per-eye non-black percent, and the first quad layer's alpha coverage - assertable (`@assert capNonBlackL ge 50`) |
| `gaze` | `yp` and `jitter` in degrees, `on` while the eyes are seen, `enabled` when the app turned the extension on |
| `controllersAsleep` | True after `controllers sleep`, until `controllers wake` |
| `head`, `handL`, `handR`, `controls` | The committed rig. Each hand carries `valid` and `tracked` (false after `hand <h> tracking lost`) |
| `cmdSeq`, `lastCmd`, `lastCmdError`, `errors` | The ack channel |
| `captureSeq`, `lastCapture` | Capture bookkeeping |

### 2.6 Capture output

Per capture, in `%LOCALAPPDATA%\BioshockVR\xrsim\capture\`:
`<name>_left.png`, `<name>_right.png`, `<name>_sbs.png`, `<name>.json`.

The JSON is the point. Beyond the poses and controls it carries:

- `layers[]` - every submitted layer with type, reference space, size, pose and
  premultiplied flag. This is how you tell a head-locked HUD (`space: view`) from
  a world-locked laser dot (`space: local`).
- `derived.eyeSeparationM` - assert this equals the IPD, and stereo is real.
- `derived.claimRatioH` - the game's claimed horizontal tangent over the EYE's
  actual one (claim/eye - NOT claim/render). **1.0 means the render is
  eye-matched with an honest claim.** A mod that deliberately over-renders with
  an honest claim reads ABOVE 1.0 by design - BS2's 16:9 FOV fill reads ~1.8 and
  is correct. The real per-config assertion (session 37) is
  `measured == tan(law(option, aspect)/2) / eyeTanH`; note the sim's default eye
  is ASYMMETRIC (outer 54 / inner 44), so eyeTanH averages the two - send
  `fov 54 55 54` for a symmetric eye when you want clean tan(54) math. Session
  28's yaw warp was a 1.84x claim/RENDER mismatch - that class shows up here as
  a measured value that disagrees with the law-derived expectation.
- `stats.meanLumaL/R`, `stats.nonBlackPctL/R` - is anything actually rendered.
- `stats.bboxL/R`, `stats.bboxPctL/R` - the non-black bounding box of each eye;
  equal boxes in both eyes is the mono gate.
- `layers[].src` - each layer's SOURCE image (the swapchain image the app last
  released) read back on the capture frame: size, image index, the frame it was
  released on, non-black and alpha percent, bbox. A black eye is then named in
  `xrsim.log` as a **COMPOSITOR fault** (the source had content: a NaN pose or a
  crossed fov - `xrEndFrame` also logs those as `BAD POSE` / `BAD FOV`) or an
  **APP fault** (the source was black too).

**Quad placement was fixed 2026-10-07** (`xrsim_math.h` `mat4_view_from_pose`,
plus `D3DCOMPILE_PACK_MATRIX_ROW_MAJOR`): the view matrix used the inverse
rotation's axes and HLSL read the matrix transposed, so a head-locked quad swung
by twice the head yaw in captures. Measured and fixed first in the Dishonored VR
mod's copy of this simulator; here the view math is pinned by a host test
(`.\tools\host-test.ps1 xrsim-math`: a point ahead of the eye lands on -Z within
1e-6 m over 275 poses, and the pre-fix basis fails the same test by metres). The
shader-packing half is not host-testable. Quad screen positions in captures taken
before that date are not comparable with later ones.

### 2.7 Scripted sequences

`tools\xrsim\*.xrs`. Directives:

| Directive | Effect |
|---|---|
| `<cmd>; <cmd>` | sim commands grouped with `;` go as ONE batch, applied on the same frame - a head and a hand that must move together |
| `@wait <ms>` | sleep |
| `@frames <n>` | wait for the sim's frame counter to advance n |
| `@key <name> [n] [ms]` | press a key in the game window (`game-key.ps1`) |
| `@mark` | forget the mod log written so far; `@log`/`@nolog` look only after the mark |
| `@log <regex> [<n>s]` | wait up to n s (default 5) for a MOD log line since the mark to match; the match moves the mark, so consecutive `@log` lines assert an ORDER |
| `@nolog <regex>` | fail if a mod log line since the mark matches (something that must NOT happen) |
| `@shot <name>` | capture; the result object is collected and returned |
| `@mod <seam command>` | route to the MOD's `command.txt` via `game-cmd.ps1` |
| `@assert <k> <op> <v>` | assert on `state.json` (`eq ne gt ge lt le`) |
| `@fps <min> [secs]` | measure frames/s and fail below `min`. **The session-33 oracle** - that symptom was a frame-rate collapse, which no state field records |

Shipped: `smoke`, `stereo`, `headlook`, `laser`, `unfocused-pacing`,
`world-6dof`, `coupling-viewmodel`, `coupling-hand`.

**Interpolated motion (`head to`, `hand <h> to`) runs on the frame's DISPLAY time**
since 2026-10-07, not `GetTickCount64`: the tick clock steps in ~15.6 ms, so a mod that
differences successive hand poses (the wrench swing) saw a hand hold still for a frame
and then jump, and the wall clock drifts against `predictedDisplayTime` after a hitch
(the Dishonored mod measured a slow reach reading 3.1 m/s). A pose and the display time
it is stamped with now describe the same instant.

**`xrLocateSpace` and `xrLocateViews` answer for the requested time** (issue #186).
A time equal to a frame's `predictedDisplayTime` returns exactly that frame's poses, so a still rig and the mod's normal calls answer as before.
A time between two recent frames interpolates the head and both hands (lerp for position, slerp for orientation).
A time past the newest frame, or before the oldest, extrapolates the motion of the two nearest frames, as a real runtime predicts.
The extrapolation stops 100 ms past the newest frame (or before the oldest), the order of a real runtime's prediction limit; further than that the pose holds.
Tracking flags (`head valid`, `hand <h> tracking lost`, the unfocused zero) are unchanged.
`xrsim-selftest.ps1` checks it through `xr_hello32 --predict`: a still head locates equal one frame ahead, a head yawing at 360 deg/s lands one frame of motion further on.

**`@mod` waits a poll period on purpose.** The mod reads its own `command.txt` at 1 Hz on mtime
change, so two `@mod` lines in a row overwrite each other and the first is silently lost. Group them
with `;` to land in one poll: `@mod vrhands on; vraim on; vraim laser on`. This is not theoretical -
it swallowed a `vraim on` and made a coupling test "pass" while measuring the wrong thing.

### 2.8 The coupling tests: is X moving with Y, or glued to the world?

This is the class of question that used to require the headset, and it is what the sim is best at.
All three sequences work the same way: **hold one thing perfectly still, move the other by a known
amount, and compare the same screen region.** A human cannot hold their head still; the sim can.

| Sequence | Question | Oracle |
|---|---|---|
| `world-6dof` | Does the world stay rigid and square under 6DOF head movement? Any warp or swim? | `ClaimRatioH` must stay ~1.0 at **every** yaw and pitch, not just at zero. `EyeSeparationM` constant. Left-vs-right parallax must concentrate on NEAR geometry |
| `coupling-viewmodel` | Is the viewmodel glued to the VIEW or left behind in the WORLD? | `img-diff -Grid 16` between a yaw-0 and yaw-20 capture. **View-locked**: the viewmodel's block of the coverage map stays quiet while the world is loud. **World-locked**: its block is as loud as the world. Repeat with pure translation (`head pos`), which is where a wrongly-parented viewmodel usually shows itself |
| `coupling-hand` | Does the weapon/hand model follow the controller, and does the aim stay in sync with it? | Head static, controller swept. Model tracking = a large **localised** image change (`-Grid 16`, read the `bbox`). Aim sync = `$s.AimRayMaxDev` stays constant across every controller position |

`derived.aimRayMaxDevDeg` is the aim-vs-model number: the worst angular deviation of the aim-laser
dots from the ray leaving the hand. A **constant** value across controller positions means aim and
model move together. A value that **grows as the controller swings out** means they have drifted
apart - the gun points somewhere other than where it shoots.

**Three traps these sequences exist to avoid, all hit for real:**

1. **Arm every subsystem the question needs.** `vrhands` drives the MODEL; `vraim` drives the RAY.
   A run with only `vraim` armed showed almost no image change and looked like a pass - because
   nothing was moving the model at all.
2. **`mean-abs-diff` LIES IN A DARK SCENE.** This one cost real time. BioShock's opening corridor
   has a mean luma around 3 out of 255. A dark sleeve sweeping the full width of the frame there
   moves absolute pixel values by 0.25 - below the 0.4 "standing still" floor - so the headline
   number said "nothing happened" while the model had in fact crossed the screen. The floors in
   section 4 were calibrated on a normally lit scene and **do not transfer to dark interiors.**
   In a dark scene read, in this order:
   - `-Grid 12` **coverage and bbox** - position of the change, which survives low contrast;
   - `pct-channels-changed`, not the mean;
   - the **PNG itself**. It takes one look.
3. **Cross-check against the mod's own numbers before believing any image verdict.**
   `game-cmd "vrhands status"` prints `last write loc=(x y z)`. Sweep the controller and that
   location must track it - roughly 100 UU per metre on BS1. Confirmed 2026-08-02: a 1.1 m sweep
   moved it 110 UU in X, a 0.4 m drop moved it 40 UU in Z. That is the ground truth for
   "is the model following the controller"; the picture is the confirmation, not the proof.

**BS2 delta (session 40, RESOLVED session 41): the legacy `aimRayMaxDevDeg` ASSUMES ONE
LASER.** BS2 renders a beam and a dot per hand (native dual-wield), and the legacy field
folds the second hand's dots in as deviation from the first hand's ray - it reads 47-75 deg
dual-beam and that is NOT a regression. Session 41 added **`aimRayMaxDevDegL` /
`aimRayMaxDevDegR`** (each quad assigned to the hand whose ray it deviates least from, with
`aimRayDotsL/R` counts): the dual-beam acceptance now reads the per-hand fields - session-41
reference at the save, both beams live, zero trims: **L 0.0000 / R 0.0000**. The legacy
field keeps its old semantics for recorded-baseline comparability; ignore it dual-beam.
Note the metric measures against the SIM'S RAW aim pose, so a tuned aim trim shows up as
exactly the trim (5/3 deg trim -> 5.829): zero the trims for the coupling number, or expect
the trim value.

Two BS2-native instruments cover what it cannot:

- **`vrbones axes [idx]`** - the MESH orientation read the coupling metric never was (the
  session-39 misalignment survived to the headset because nothing measured the mesh).
  SESSION-41 CORRECTION: the `cur` quat samples the LIVE BANK, which mid-frame races
  between the engine's restamp and the drive's recompose - two same-pose samples read 79
  deg apart in boot A. Use the **`written q` / `anim q`** line instead (race-free): with
  `vrhands anim off` the written quat must be BITWISE stable across reads (rigid
  composition; the session-40 0.21-deg rest oracle lives in this mode); with anim ON the
  written quat oscillates at idle-sway amplitude (~1.7 deg measured) and `anim q` tracks
  the engine pose - that oscillation IS the adoption-liveness signal, not a defect.
- **per-hand `vrhands status` write-loc** - each cluster reports its own last write, so
  moving one controller and watching both numbers proves decoupling directly (session 40:
  35.0 UU on the moved hand, 0.0 on the other; 120.0 UU separation for 1.2 m apart;
  re-measured exact under the session-41 animation-preserving drive).

**BS2 deltas (session 39, first BS2 coupling run):** the same commands and oracles apply
(`-Game bs2`; `vraim handray on` + `vraim laser on` + `vrhands on` is the arm set). Drive
the stations manually with `xrsim-cmd` + `xrsim-shot -Out` (the `.xrs` `@shot` naming wart).
Reference pass at the user's save: aimRayMaxDevDeg **0/0/0/0.02/0** across the five
stations; write-loc tracked at **exactly 100 UU/m** (0.25 m -> 25.0 UU); the Adonis scene is
DEEP in trap-2 territory (meanLuma ~2), so the model verdict came from write-loc + a
lasers-OFF station diff (localized drill-region cells moving), never from mean-abs. BS2's
melee drill never traverses the fire seam on air swings - use a gun (F9 GiveAll, digit-key
switch) for any seam-counter oracle.

### 2.8b The BS1 hands on the palette (s87/s88)

All four expect gameplay on the sim with the wrench out; `tools\sim-load-save.ps1 -Row 10` loads
the Aug 03 11:01 save through the menu (NEVER Continue - it lands on a hands-less save).

| Question | Command | Read |
|---|---|---|
| Does the hand stay on the controller at every orientation? | `.\tools\pivot-sweep.ps1 [-Hand l -Point "-0.10 1.45 -0.45"]` | worst palm-vs-grip < 1 cm; the captures hold the fist at one screen point |
| Does an attack hand the hand to the clip and back? | `.\tools\handback-test.ps1 [-Swing] [-Force both]` | the verdict line, the weight ends, the TRACE (drawn palm vs controller vs the game's palm) |
| Do the IK arms reach and bend right? | `.\tools\arm-sweep.ps1` | reach % per side, slide; the seven captures |
| Is it stable? | `.\tools\hands-soak.ps1 -Seconds 150` | SOAK PASS: alive, 0 faults, composes climbing |

`game-cmd` REPLACES `command.txt` and the game reads it from CalcView: send several commands in
ONE call, and never fire presses into the intro (sim-load-save waits for each press's echo).
The sim TELEPORTS a controller between poses; the physical-swing detector reads that as a swing,
so sweeps fire SWING attacks (classified correctly, kept tracked) - harmless, but expected.

### 2.9 Measured baselines (BS1, 2026-08-01, in gameplay)

> **SESSION-38 SCALE BREAK for pixel statistics.** The sim's capture composite
> used to store sRGB-decoded LINEAR values, crushing everything dark ~13x; it is
> sRGB-correct since 2026-08-05. Geometric numbers (claimRatioH, eyeSeparationM,
> layer counts, poses) are unaffected - BS1 re-measured claimRatioH 1.018 on the
> fixed sim, identical to its session-37 value. Pixel stats in the table below
> are PRE-FIX scale; the post-fix BS1 stereo left-vs-right mean-abs-diff
> re-baseline is **11.53** (was 3.16), smoke-quad meanLuma 11.7 / nonBlack
> 49.6 %. Do not compare captures across the fix.

Numbers from a real acceptance run, so a future regression has something to
compare against rather than a guess:

| Check | Measured |
|---|---|
| `stereo.xrs` left eye vs right eye | mean-abs-diff **3.16** (noise floor 0.4) |
| `headlook.xrs` vs the 0-degree baseline | 10 deg -> **2.24**, 25 deg -> **2.79**, 45 deg -> **3.37** (monotonic) |
| `laser.xrs` quad layers on / off | **7 / 1** - six laser dots, invisible to `game-shot` |
| `derived.claimRatioH` with stereo armed | **0.98** (1.0 is a perfect FOV claim) |
| frames/s FOCUSED, VISIBLE, refocused | **90 / 91.7 / 89.7** - no collapse across a focus loss |
| `step 5` / `step 20` | exactly 5 / exactly 20 frames |

### 2.10 Presentation-lane reads (BS2, session 42)

- **HUD-panel-vs-eye oracle, proven on BS2**: `vrhud status` first line must read
  `redirects` climbing with `leaks=0` and the routes line `stranded=0` per reason;
  the capture JSON then shows the HUD quad as an EXTRA layer with `space: view`
  (BS2 dual-beam baseline 11 layers -> 12 with the panel) whose pose z equals
  `-hudQuadDistM`. `vrhud force on` arms the redirect without live SR stereo -
  the flat A/B lever. The window keeps its HUD via the composite (game-shot).
- **`vrcine status` is a verification read**: `barDraw`/`pixelWatch` side by side
  (bars hidden => `barDraw=1 pixelWatch=0` is the DESIGN), the measured bar vertex
  count, `effectsInFrame`, the postfx rule + square flag, and `dumparm` state.
  A counter is not evidence until you know which population it counts; pair every
  zero with a positive control (BS1 session-30 lesson, carried).
- **`[flick] min=N ...` once per minute** (BS2): per-site restamp-catch deltas +
  write->catch latency maxima + cadence baseline. Ambient sim baseline at the
  save: pe1 ~1900/min hands + ~950/min wskel, everything else 0, dmax 16 ms.
  Read any 12+ min play log for the ~10-min flicker onset correlation.
- **`[pair] min=N ...` once per minute** (BS2, s62 - issue #31 widening): the
  present-pairing layer [flick] cannot see. Healthy minute: `pairs ~= cap L ~=
  cap R` (one pair per game tick), `ab=0`, `stale=0/0`, `age<=` under ~20 ms,
  `acqF/waitF/untag=0`, `skip` small, `ring` pushed==popped, `skew=0`, `reb=0`.
  The defect signatures: `stale=N/0` with a large `age<=` left value = the LEFT
  eye re-showed an old frame (the reporter's double image); `lft` counts
  lone-left pair breaks (a pass-2 skip after the left tag - see `skip`
  silent/stall/foreign for WHY); `reb>0` marks the mid-session resolution
  change the reporter performed. `mirror` prints the vrmirror pin state so a
  `vrmirror off` A/B is legible in the same log line. s74 correction: a
  lone-left break parks the RIGHT eye, not the left - read `stale` BOTH ways.
  s74 adds `deep=` (tag-ring pops that found a full pair queued - a sustained
  nonzero is the phase-offset tell no other counter sees).
- **`vrbones diag31 on` -> `[pairEdge]` / `[hudgate]` event-edge lines** (BS2,
  s74): timestamped one-shots at each pairing break (lone-left,
  untagged-close, untag-capture, acquire/wait-fail, hold-expired,
  unheld-right) and at each per-eye HUD-burn interval (`burn eye=... `,
  `leaderMiss eye=...`). A tester's "I saw it at 12:03" is answered by
  grepping the minute around 12:03 for these. Known good signal: every BS2
  pause open/close fires 3 leaderMiss + 6 burn + 1 unheld-right (the menu
  flicker mechanism, 5/5 in sim).
- **xrsim `hash every <n>` + `tools\eye-seq-diff.ps1`** (s74): the temporal
  per-eye oracle. One TSV row per Nth submitted frame with an FNV hash of
  each eye's SOURCE projection texture, per-eye release age and luma
  (`capture\eyehash.tsv`, latest row mirrored in state.json `eyeHash`). The
  differ flags left-stale / right-stale / eye-swap / age-spike / one-eye
  luma-pop; exit 0 clean, 2 anomalies. Trap it exists to close: eye-check
  legs 1-5 pass with identical eye images, and the PNG capture path cannot
  see a repeated frame. Sim baseline at the save: 1651 projection rows, zero
  anomalies - while the pose-snap flicker was VISIBLY firing, which is the
  proof that artifact lives in frame content, not frame identity.
- **BS2 pause menu**: seam commands and the pad are BOTH dead while paused (the
  PE-tail service lane starves - ENGINE_NOTES s42 #4); an unfocused-paused game
  writes nothing and false-positives log-age wedge checks. `game-key Space` wakes
  a healthy game instantly; the real wedge needs a restart.

### 2.11 Playing it by hand: the headset view and the mouse-and-keyboard rig

Issue #183.
`.\tools\xrsim-launch.ps1 -Game bs1 -Interactive` opens a second window, "xrsim headset view", and turns the mouse and keyboard into the headset and both Touch controllers.
`-Preview` opens the window without the rig.
Both also work on a running game: `xrsim-cmd "preview on"`, `xrsim-cmd "input on"`.

**The window** shows both eyes after composition, the same pictures `xrsim-shot` writes: the projection layer in each eye's optics plus every quad layer (aim laser, HUD panel) and the cube room.
The game's own window shows one eye and no quad layer, so this window is the one to watch.
It is drawn at most 60 times a second from the capture targets (`capture size` sets its resolution) and never waits, so it cannot pace the game.
It never takes focus and is owned by the game window, so `Process.MainWindowHandle` still finds the game and the game does not pause.
F9 (or `preview both|left|right`) cycles both eyes, the left eye and the right eye.
F11 (or `preview full|window`, or `xrsim-launch.ps1 -Fullscreen`) puts it full screen on the game's monitor at the view's aspect, borderless and still owned, so the game keeps the focus.
A legend of the controls, read from the loaded keymap, sits in the view's top-left corner: a separate click-through window owned by the preview, so it is never in the eye images or a capture.
F1 (or `preview legend [off]`) shows and hides it; it is on by default.
Closing it hides it; `preview on` brings it back.

**The rig.**
Keep the GAME window focused and play there: the game pauses while unfocused.
Low-level hooks read the input first and keep what they use from the game, so a bound key or the mouse does not also move the player the flat way.
Unbound keys still reach the game (Esc, F10 for the mod's overlay, the numpad tools), and nothing is taken while another program is in front.
F8 turns the rig off and on; while it is off the mouse and keyboard are the game's again.
The window title says whether the rig is on and what the mouse is driving.

| Input | Default | Quest 3 control |
|---|---|---|
| W A S D | left stick | move |
| arrow keys | right stick | turn |
| left / right mouse button | right / left trigger | |
| Z or mouse 4, C or mouse 5 | left / right grip | |
| Space, F, R, T | A, B, X, Y | |
| M | menu | |
| Left Shift, V | left / right stick click | |
| mouse | head look; the yaw turns the body, so a placed hand turns with it | |
| hold Q / E + mouse | turn the left / right hand; the wheel pushes it forward or back | |
| hold Q / E + Left Ctrl + mouse | move the hand in the plane facing the body | |
| hold Q / E + G + mouse | roll the hand | |
| I J K L, O / U | walk the body in the room, up / down | |
| F7, F6 | recenter, put the head and hands back | |
| F11 | headset view full screen / windowed | |
| F1 | controls legend on / off | |

A hand starts hooked to the head, as in every script.
Grabbing it unhooks it at the pose it showed, and from then on it stays in the room like a real controller; F6 or `hands reset` hooks it back.
Keys and mouse speeds live in `%LOCALAPPDATA%\BioshockVR\xrsim\keymap.ini`, written with the defaults on the first run; edit it and send `keymap reload`.
Mouse look uses the cursor's motion, so Windows pointer acceleration applies; set `look_deg_per_count` to taste.

**Scripts and the rig together.**
A key writes its control only when the key changes, so a held key does not overwrite a scripted `btn a press`, and a script does not undo a key until the key changes.
The mouse adds to the head and hand poses instead of setting them, so a mouse look and a `head to` in flight compose.
Synthetic input (`game-key`, `game-click`) passes through the hooks untouched, so the harness works with the rig on; `input injected on` makes the rig take it instead, which is how `.\tools\xrsim-manual-check.ps1` drives the real hook path end to end.
`state.json` reports `preview`, `previewEyes` and `manualInput`.

Checked with `xrsim-manual-check.ps1` in all three games (BS1 in a save, BS2 and Infinite in their menus): every check passes, and the game window stays the process's main window, so the harness still finds it.

**What still differs from the headset** (issue #183).
- The view is a flat window: no lens, no per-eye focus, and the window's refresh rate, not the 72-120 Hz panel. Judder, comfort and world scale still need the headset.
- The compositor is the sim's own: layer placement, alpha and the tangent maths match OpenXR, but not VDXR's encoder or the Quest's timewarp, so reprojection artifacts do not show.
- Hand poses come from the mouse, so they have no tremor and no tracking noise; `hand <h> tracking lost` is the only way a hand drops out.

---

## 3. The end-to-end agent workflow

```powershell
# 0. Is the SIM healthy? Answer this before blaming the mod.
.\tools\xrsim-selftest.ps1

# 1. Build and install.
.\tools\build.ps1 -Install -Game bs1

# 2. Launch against the simulator. Throws unless the runtime really is the sim.
$g = .\tools\xrsim-launch.ps1 -Game bs1

# 3. Reach gameplay. -Attach is mandatory: without it Steam starts a 2nd game.
powershell -ExecutionPolicy Bypass -File .\tools\boot.ps1 -Attach

# 4. Arm what you are testing, through the mod's own seam.
.\tools\game-cmd.ps1 "vrstereo on"
.\tools\xrsim-state.ps1 -For "frame+60"

# 5. Drive the rig and capture.
.\tools\xrsim-cmd.ps1 "reset" "head rot 0 0 0"
$a = .\tools\xrsim-shot.ps1 -Out "$env:TEMP\bvr\head_0"
.\tools\xrsim-cmd.ps1 "head rot 35 0 0"
$b = .\tools\xrsim-shot.ps1 -Out "$env:TEMP\bvr\head_35"

# 6. Assert with numbers, not eyes.
$a.ProjViews         -eq 2      # stereo projection submitted
$a.EyeSeparationM    -eq 0.063  # the eyes really are apart
$a.NonBlackPctL      -gt 50     # something was rendered
[math]::Abs($a.ClaimRatioH - 1.0) -lt 0.05
.\tools\img-diff.ps1 -A $a.Left -B $a.Right    # stereo: >> 0.4
.\tools\img-diff.ps1 -A $a.Left -B $b.Left     # head look moved the camera
```

---

## 4. Numeric thresholds

| Metric | Source | Expected | Fail |
|---|---|---|---|
| mean-abs-diff, same scene twice | `img-diff` | ~0.4 standing still | >2 with no change = the scene is moving; use a loaded save |
| **any mean-abs-diff in a DARK scene** | `img-diff` + `stats.meanLumaL` | **do not use** below meanLuma ~10 | A full-width model sweep read 0.25 in a meanLuma-3 corridor. Use coverage/bbox and the PNG instead - see 2.8 trap 2 |
| mean-abs-diff, real FOV change | `img-diff` | 4-7 | <1 = the change did not land |
| mean-abs-diff, left vs right with stereo | `img-diff` | well above 0.4 | at the noise floor = both eyes are the same image |
| `nonBlackPctL` | capture JSON | >50 in gameplay | ~0 = black frame; check `sessionState` and `layersLastFrame` first |
| frames/s while FOCUSED | `state.frame` delta | near `refreshHz` | a collapse to ~10/s is the session-33 pacing bug |
| `layersLastFrame` | state.json | 1 projection + quads | 0 = nothing submitted; the mod is not in camera mode |
| `eyeSeparationM` | capture JSON | == configured IPD | 0 = mono submitted as stereo |
| `claimRatioH` | capture JSON | the law-derived expected value for the config (== 1.0 only when render is eye-matched; BS2's 16:9 fill legitimately reads ~1.8 - see 2.6) | disagreement with the EXPECTED value = a dishonest claim = magnification/warp in the headset |
| `errors`, `endsOutOfOrder`, `layersRejected` | state.json | 0 | any = read `lastCmdError` or `lastLayerError` before trusting a capture |

---

## 5. Failure modes and gotchas

1. **The loader silently picked VDXR.** Elevated shell, bad manifest path, BOM,
   or a 64-bit DLL. Everything "works" but nothing renders and the session never
   focuses. `xrsim-launch.ps1` throws on any runtime name that does not
   start with `bvr-xrsim`. Never skip it.
2. **A second game instance.** `boot.ps1` without `-Attach` launches through
   Steam, which does not know about a directly launched process. Two
   `BioshockHD.exe` fighting over the GPU is the worst version of the standing
   one-game-at-a-time rule.
3. **Stale command files, twice over.** On BS2 the mod's own `command.txt` re-applies at
   boot, and so would the sim's. `xrsim-install.ps1` clears both, and BS1, Infinite and the sim
   discard a `command.txt` written before they started. A leftover
   `head rot 90 0 0` looks exactly like a camera bug.
4. **A capture before the session is live is black by construction.**
   `xrsim-shot.ps1` throws on the session state and on a non-advancing frame
   counter rather than saving a black PNG that later gets diffed against
   something real.
5. **Step mode does not freeze the game if you walk away.** `xrWaitFrame` blocks,
   but the mod's present thread abandons the wait after 200 ms and carries on,
   and the sim grants a frame after 30 s of starvation anyway. Step mode gates XR
   submission, not the game simulation - so it gives deterministic frame
   boundaries and poses, not a deterministic world. For repeatability, load the
   same save.
6. **Always `step off` at the end.** `xrsim-run.ps1` does it in a `finally`.
7. **Relative `library_path` in the manifest does not work for the game.** It
   resolves against the loading process's working directory, not the manifest's.
   `xrsim-install.ps1` always writes an absolute path.
8. **Focus is not the hazard here that it is in a real session.** The `-NoFocus`
   rule and "use the F10 overlay, not commands" exist because a real XR session
   drops FOCUSED on alt-tab. Under the sim, session state is a command, so
   foregrounding is harmless. **Do not generalise that back to headset sessions.**
9. **Quad layers still never appear in `game-shot.ps1`.** That is not a bug; the
   window is the projection source, not the compositor output. The difference
   between the two captures is itself a useful diagnostic.
10. **`refresh <hz>` is a real timestep change.** Raising it speeds up boots but
    can change engine-tick-dependent behaviour. Do not compare captures taken at
    different refresh rates.
11. **A direct launch still needs the Steam client running**, even though the exe
    has no DRM. If the process exits within 5 s, that is the first suspect.
12. **Captures are game-derived content.** They live under `%LOCALAPPDATA%` and
    are never committed - same rule as frame dumps and crash dumps.
13. **LOCAL starts at the FLOOR for the first 300 ms after FOCUSED** (2.1), as VDXR's stale start does.
    The sim then moves it onto the head by itself, so a quad-pose capture needs no `recenter` first.
    Under `-Runtime steamvr` LOCAL stays at the floor, as the shim's standing space does.
14. **`idle on <ms>` is persistent** - every xrWaitFrame blocks `<ms>` until
    `idle off`. It is not a one-shot window; a forgotten `idle off` reads as a
    ~0.3 fps XR lane with a healthy 90 fps window.
15. **After `step N` exhausts, a pending `pace free`/`step off` cannot commit
    until the 30 s starve grant** - sim commands apply at wait boundaries, and
    with zero credits no wait completes. Send `pace free` while credits remain,
    or expect the stall.
16. **`xrsim-launch`, `launch-game` and `xrsim-run` take `-Game bsi`**
    (session 38). Infinite auto-pauses on window-focus loss and auto-resumes on
    focus regain: foreground the game before any capture that must show
    gameplay pixels, and NEVER leave its menu unattended (attract-hang,
    TESTING.md).
17. **Fixed (issue #195): a sim `recenter` with the head yawed turned the projection layer away.**
    The compositor read each projection view pose as a world pose instead of a pose in the layer's space.
    It did not show while LOCAL stayed at the world origin; since the VDXR start-up anchor (#190) moved
    LOCAL on every launch, a yawed recenter left the view mostly black. Recenter at any yaw now.
18. **PowerShell 5.1 turns cmake's stderr deprecation warning into a failure** when
    `build.ps1` re-runs the configure step (any CMakeLists edit): the tool reports
    NativeCommandError / exit 1 while the build actually succeeded (tail says
    "Installed"). Run the build via `powershell -NoProfile -Command ... 2>&1` from
    bash, or read the tail before believing the exit code. (Session 40.)
19. **`game-shot -Out` uses the name verbatim** - no `.png` is appended (unlike
    `xrsim-shot`, which writes `<name>_left.png` etc.). Pass the extensionless file
    to `img-diff` or include the extension yourself; `img-diff` against
    `<name>.png` fails with a Resolve-Path error. (Session 40.)
20. **At attract movie transitions the game-thread pump can lag 30+ seconds**,
    and one-command-per-write means a faster sender OVERWRITES undispatched
    commands (each write replaces command.txt). A fixed sleep between writes is
    not enough: send one command, then CONFIRM its `[cmd] command.txt changed`
    dispatch line in the log before writing the next. The same stall window is
    where the pre-existing unattended-attract FREEZE lives (ENGINE_NOTES s37,
    hit twice more in s41 - it hits unmodified builds too): if `Responding` goes
    False and the log stays silent for minutes, force-kill and relaunch; the mod
    logs zero faults across it. (Session 41.)
21. **A bare `xrsim-shot -Out <name>` also copies the capture files into the
    CURRENT DIRECTORY.** Run from the repo root that means game-derived PNGs and
    JSON sitting in the worktree - never committable (hard rule). Pass an
    absolute `-Out` outside the repo, or delete the copies before `git add`.
    (Session 41 - they showed up in `git status` next to a real commit.)
22. **The Flash menus IGNORE synthetic mouse clicks. Use the keyboard or the
    pad.** `game-click.ps1` reports `clicked window(x,y)` and the menu does not
    move - the click is delivered and swallowed, so it looks like a bad
    coordinate and is not. This is the same gameswf behaviour that
    `game-key.ps1` was written for (session 24: "synthetic clicks and Enter
    presses were largely IGNORED"). **Arrow keys via `game-key.ps1`, or
    `vrinput test press DU|DD|A` via `game-cmd.ps1`, both work** - the latter is
    what `boot.ps1` already uses to walk the title screen. Reach for one of
    those first and never spend a screenshot confirming a click landed.
23. **`boot.ps1` presses Continue - it loads the NEWEST save, not the one you
    want.** It is a "reach gameplay" tool, not a "reach a scenario" tool, and
    the save it lands on may have no weapon equipped at all, which silently
    disables anything holdable-gated (`wskel`/`wscale rigid` log nothing at
    `wscale 1.0` or with no holdable - absence of those lines is NOT evidence the
    lane is broken; check `vrhands status` for `weapon actor=00000000` first).
    To reach a specific save, boot with `boot.ps1 -Attach`, then Escape ->
    arrow keys -> LOAD, per gotcha 22. (Session 65, chasing the wrench-scale
    regression on a save that had no wrench.)

---

## 6. What still needs a human in a headset

Comfort and judder. Lens-edge warp. Whether world scale and IPD feel right.
Whether the viewmodel swims. Anything the F10 overlay exists to judge - per
`docs/bioshock2/TESTING.md`, anything judged by eye must be an overlay control,
because alt-tabbing to type destabilises a real XR session.

The simulator moves the **evidence gathering** off the user. It does not move the
**verdict** on perceptual questions.
