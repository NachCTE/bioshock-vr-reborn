# Architecture

## Overview

```
BioshockHD.exe (32-bit, D3D11)
 └─ loads xinput1_3.dll  ................ our thin proxy shim (src/proxy)
     ├─ forwards 8 XInput exports (+ ordinal 100) to C:\Windows\SysWOW64\xinput1_3.dll
     ├─ exposes an input-override seam (synthetic gamepad from motion controllers)
     └─ LoadLibrary("bioshockvr.dll") ... the actual mod (src/core + src/game)
         ├─ core/framework  deferred init (init thread, never on loader lock)
         ├─ core/util       logger → %LOCALAPPDATA%\BioshockVR\bioshockvr.log, minidumps, config
         ├─ core/hooks      MinHook wrappers, kiero-style D3D11 vtable discovery,
         │                  pattern scanner + FName-chain scan (generic, parameterized)
         ├─ core/gfx        Present/ResizeBuffers hooks, device grab, RT cache, copies, mirror
         ├─ core/vr         IVrRuntime → OpenXrRuntime: session on the game's ID3D11Device,
         │                  xrWaitFrame pacing, per-eye + quad swapchains, action sets, haptics
         ├─ core/stereo     IStereoPolicy: MonoScreen / MonoTracked / AlternateEye /
         │                  SequentialReentry (primary) / DepthReproject (fallback)
         ├─ core/input      InputMapper: XR actions → game actions; synthetic XINPUT_STATE
         │                  composer; radial-menu state machine
         ├─ core/ui         ImGui overlay, reticle, HUD-capture manager, laser→virtual mouse
         └─ game/           IGameAdapter + per-game adapters
             └─ bioshock1r/ patterns.cpp (ALL signatures), engine.cpp (FName/UObject/console),
                            camera.cpp (PlayerCalcView), aim.cpp, hands.cpp
```

## The core/adapter contract

`src/game/igame_adapter.h` is the load-bearing seam. Capability-based so partial adapters still
run (progressive enhancement - this is how the BioShock 2 port stays cheap and how an Infinite
adapter could start tiny):

```cpp
struct IGameAdapter {
    virtual uint32_t capabilities() = 0;   // CAP_CAMERA_OVERRIDE | CAP_FOV_WRITE |
                                           // CAP_CONSOLE_EXEC | CAP_AIM_OVERRIDE |
                                           // CAP_HANDS_ATTACH | CAP_SCENE_REENTRY | CAP_HUD_CAPTURE
    virtual bool init(ProcessImage&) = 0;          // run pattern scans, resolve addresses
    virtual void onCalcView(CameraOverride&) = 0;  // called from the PlayerCalcView hook
    virtual void setFov(float hfovDeg) = 0;
    virtual bool execConsole(const char* cmd) = 0;
    virtual void setAimOverride(const Pose* aim) = 0;   // null = revert to view-aim
    virtual void setHandsPose(Hand h, const Pose&) = 0;
    virtual bool renderSceneReentrant(const EyeRenderParams&) = 0;
    virtual GameState queryState() = 0;    // in-menu? paused? weapon/plasmid inventory
    virtual bool handleCommand(const char*, const char*) { return false; } // command seam (s35)
};
```

Rules that keep the seam clean:

- **No raw addresses outside `game/<title>/patterns.cpp`.** Every resolved address flows through
  a named symbol table, logged at startup and mirrored in ENGINE_NOTES.md.
- Core never touches UObject/FName - core speaks poses, meters, and D3D11. Adapters own all
  engine semantics, including units (meters ↔ Unreal units, FRotator 65536/turn ↔ radians;
  `worldScale` config-overridable).
- **Adapter -> core state travels as SELF-EXPIRING PUBLISHES, never as a query.** Core cannot call
  into the adapter mid-frame (wrong thread, wrong lifetime, and it would invert the dependency), so
  the adapter pushes a bool or a float from its CalcView tail and core reads a timestamped slot:
  `publish_vr_gameplay` (the stick-pitch-kill gate), `publish_pitch_error` (the pitch servo),
  `swing::publish_gate` (is the wrench equipped). All three share one discipline - a 500 ms
  staleness budget, and the stale state is the SAFE one, so a publisher that stops disarms the
  feature rather than freezing it on its last value. New cross-layer state should copy this shape
  rather than inventing a fourth.

## Per-frame orchestration

The game owns its loop; VR pacing is grafted on (REFramework-style):

1. **Present-hook head** (frame N prepares N+1): `xrWaitFrame` → `xrBeginFrame` →
   `xrLocateViews` at predicted display time → store per-eye poses.
2. **PlayerCalcView hook** fires during the game's update: adapter injects the HMD pose
   (position in UU + FRotator incl. roll) and per-eye offsets per the active IStereoPolicy.
3. **Scene render** (once for mono/AER, twice for SequentialReentry), each eye copied into its
   XR swapchain image.
4. **Present-hook tail**: compose layers (projection L/R + HUD quad + ImGui quad + wheels) →
   `xrEndFrame`; draw mirror + ImGui into the real backbuffer for the desktop window.

## Stereo strategy: the ladder

Every rung is shippable; each de-risks the next.

1. **MonoScreen** - game frame on a quad ("cinema screen"). Validates all OpenXR plumbing with
   zero engine knowledge.
2. **MonoTracked** - same image to both eyes of a projection layer, camera driven by HMD 6DOF
   via CalcView, FOV forced to headset FOV. Already a big experience win; validates camera math,
   world scale, prediction timing.
3. **AlternateEye** - camera alternates ±IPD/2 per game frame, each frame submitted to one eye
   (stale image held for the other). Judders; not shippable; proves geometric stereo correctness
   in ~a day of code before the big bet.
4. **SequentialReentry (primary bet)** - hook the scene-draw entry (found via RenderDoc callstack
   on a world draw call), then per frame: set left camera+FOV → call original → copy backbuffer →
   set right camera → call original → copy. The engine computes every view-dependent effect
   natively per eye, so the per-shader fix long tail mostly evaporates. The renderer is
   single-threaded by default (`UseMultithreadedRendering=False`) - one linear call graph.
5. **DepthReproject (fallback)** - vorpX-Z3D-style synthesis of the second eye from color+depth.
   Full framerate, edge artifacts, flat-ish. Ships if re-entry hits an intractable wall.

Rejected as primary: 3Dmigoto-style draw-call duplication + vertex-shader stereo displacement -
confirmed long tail of per-shader fixes (shadows/fog/reflections/post) maintained by hand, and
almost zero carry-over to BioShock 2. (HelixMod veterans report the remaster's shaders are
unfixed and nobody has invested the effort; geo-11 is closed-source.)

Known hard parts of re-entry and their mitigations:

- **Engine statefulness** (temporal effects, occlusion queries, per-frame counters): disable
  problem post-effects via ini/console first; gate specific subsystems to once-per-frame via a
  re-entry flag; DR-5 tests double-draw before we build on it.
- **Asymmetric frusta**: phase 1 renders a symmetric FOV circumscribing the per-eye asymmetric
  frustum and submits matching symmetric XrFovf (slight pixel waste, correct output); phase 2
  patches the projection constant buffer for exact frusta.
  BS1 has an option in between, default off: each eye's camera turned to the middle of its own fov
  (`docs/bioshock1/engine/rendering-and-lenses.md`, issue #135).
- **32-bit memory**: check/patch the LAA flag (tools/check-laa.ps1, deploy backup). Two eye
  swapchains at Quest-3-ish res ≈ 36 MB; total added GPU-visible ≈ well under 150 MB.
  `renderScale` config knob from day one.
- **Render target strategy**: per-eye separate XR swapchains; the game renders each eye
  sequentially into its normal eye-resolution backbuffer, copied out after each pass. No
  side-by-side target (would break viewport/scissor/fullscreen-pass assumptions).

## Input

- **Lane 1 - synthetic XInput** (early, permanent fallback): OpenXR actions composed into
  XINPUT_STATE inside our proxy. Sticks = locomotion, trigger = fire. Zero engine hooks; full
  playability and menu navigation from M5.
  *As-built (M5 session 9): the "zero hooks" premise half-survived contact with reality - we
  still never hook the game, but the Steam overlay eats calls routed through the proxy export
  and the remaster never calls its own pad-read path in windowed mode, so the shipped shape is
  core/input/xinput_bridge (compose + merge + game-IAT wrapper) + core/vr/openxr_input (action
  set) + game/bioshock1r/input_drive (drives UWindowsViewport::UpdateInput and the engine's own
  SetUseController). Details: ENGINE_NOTES "Gamepad architecture".*

### Controller mapping (Quest 3 Touch -> Xbox 360 pad, M5; face buttons re-routed session 19)

The game's own layout (User.ini XENON_*, ENGINE_NOTES session 19) is A=Use,
B=Heal, X=Reload/Hack/EVE, Y=Jump - so the XR layer re-routes the face buttons
to VR conventions (jump on the lower-right button) instead of passing through.

| Touch input | XInput output | BioShock meaning |
|---|---|---|
| Left thumbstick | LS | move |
| Right thumbstick | RS | look (Y zeroed during VR gameplay - the HMD owns pitch; `vrinput pitchkill off` restores) |
| Right stick, CLICK HELD + push up/down/left | DPAD_UP / DOWN / LEFT pulse | ammo-slot select (each dpad direction selects its slot; turning suppressed while held; grips suppress it - the radials read the stick) |
| Right stick click alone | (nothing) | zoom is REMOVED in VR (user's call - an HMD FOV zoom is a comfort hazard; RS click never reaches the game) |
| (while a grip/bumper is held) | RS Y passes through | the radial wheels read stick Y for selection - the pitch kill lifts for the hold, and the game side snapshots/restores the PC pitch around it so wheel-time look drift cannot stick |
| Right trigger | RT | fire weapon |
| Left trigger | LT | fire plasmid |
| Right grip (squeeze, 0.70/0.55 hysteresis) | RB | next weapon / weapon radial on hold |
| Left grip (same) | LB | next plasmid / plasmid radial on hold |
| A | A | use / interact / menu confirm (headset verdict: A stays use) |
| B | Y | jump |
| X | X | reload / hack / inject EVE |
| Y | B | first-aid (med hypo) |
| Left stick click | LS click | crouch |
| Left menu, short press (<500 ms, pulsed on release) | START | pause menu |
| Left menu, hold (>=500 ms) | BACK | map/objectives |
### Motion gestures: the pattern (session 31, `core/input/swing.{h,cpp}`)

Swing-to-attack is the first gesture that turns physical motion into a game input, and it is
built as a reusable shape rather than a one-off. Anything else of that kind - a shove, a
throw, a reload flick, a two-handed brace - should follow it.

**Layering.** The detector is CORE (`core/input/`), not the XR layer, and not the adapter:

| piece | where | why there |
|---|---|---|
| pose sample in, once per XR frame | `core/vr/openxr_input.cpp`, one call | it is the only place that has the frame's poses and its predicted display time |
| threshold / hysteresis / cooldown / pulse | `core/input/swing.cpp` | the only layer that runs with AND without a headset, so the whole decision path is testable flat |
| "would this input be legitimate right now" | the game adapter, published per CalcView | only the adapter knows what is equipped and what view is up |
| the synthetic input itself | `core/input/xinput_bridge.cpp`, one line in `compose_synthetic` | gestures are just another producer over the same merge |

The temptation is to put the detector where its data is born, in the XR layer. Do not: that
file compiles only under `BVR_WITH_OPENXR` and its per-frame entry point never runs without a
headset, so a detector there cannot be tested at all until someone puts a headset on.

**Four rules the first one established.**

1. **Read poses through the funnel** (`input_get_hand_pose`), never off the slot behind it. The
   funnel is what the session-20 recorder's sim overlay injects onto, so a replayed session
   drives the gesture exactly as it drives the ray, the viewmodel and the laser. Runtime
   velocity (`XrSpaceVelocity`) would be marginally more accurate and invisible to every replay
   tool we own; finite-differencing the funnel poses is worth more than the accuracy.
2. **Gate on IDENTITY, not plausibility.** A synthetic input means whatever the game currently
   binds it to - the swing composes RT, and RT with a gun in hand is a *shot*. The gate is
   therefore "the equipped holdable's class name is X", reusing an identity the mod already
   maintains, never a heuristic like "that motion looked like melee". Every gate fails CLOSED
   and expires on a staleness budget, so a publisher that stops (world unload, drive off)
   disarms the gesture rather than latching it open.
3. **Hysteresis AND a cooldown, because they catch different things.** One motion accelerates
   and decelerates through the threshold, so without a re-arm latch a single gesture fires
   twice; the cooldown bounds a shake. Report one verdict per GESTURE, not per sample - the
   first build logged 106 identical "blocked" lines for one simulated swing.
4. **Ship a `sim` command that drives the real decision core**, and give it a repetition count.
   One synthetic gesture crosses the threshold once, and the command seam polls at 1 Hz, so no
   pair of commands can ever land inside a sub-second cooldown: without repetitions the
   cooldown is untestable flat. With it, every threshold, gate, latch and cooldown was verified
   before the feature ever reached a headset, and only the tuning constants needed a human.

**Tuning constants are the only thing a headset is required for.** Ship them as named
constants, expose them as commands + persisted preset keys + overlay sliders, and have `status`
report the PEAK measured value since the last call - that is the number that replaces the
guess. Swing-to-attack shipped to its first headset run at 2.2 m/s and came back at 3.6.

- **Lane 2 - engine-level**: console-exec dispatcher for discrete actions (weapon/plasmid
  switch, ToggleHUD, SetFOV - one high-value hook makes dozens of features one-liners); direct
  hooks for continuous aim.
- **Decoupled aim**: UE2.5 fire traces derive from player view rotation, so camera hooks aren't
  enough - hook the aim source used by fire logic and return the controller aim there while
  CalcView keeps returning the HMD pose. Right hand = weapons, left hand = plasmids.
  *As-built (M6 session 10): there is no single "GetPlayerViewPoint". Attacks are ABILITIES, and
  each fire path asks its own `GetPerfectFireStart` (AWeapon for guns and melee, UAttackAbility
  for plasmids) for where the shot starts, after which the engine applies its own spread. Those
  two C++ implementations are the seam (`game/bioshock1r/aim.cpp`, command-gated `vraim`) -
  hooked at the implementation, not the UnrealScript exec thunk, because native callers bypass
  thunks entirely. Hand attribution is object identity seeded by the trigger the bridge itself
  composes, so switching weapon or plasmid re-learns for free. The plasmid path's trace
  DIRECTION lives one layer deeper (the damage factory) and is the open piece; addresses and
  live findings in ENGINE_NOTES "Fire flow / aim".*
- **Menus (gameswf Flash)**: menu mode = whole frame on a quad + controller laser → virtual
  mouse into whichever input path the menus actually read (DR-6 determines: DirectInput vs
  window messages vs cursor pos). In-game HUD later via draw-call capture → floating quad (M9).

## VR runtime

OpenXR-only (`XR_KHR_D3D11_enable`), session created on the game's own device - serves VDXR
(Virtual Desktop) and SteamVR (Steam Link) with one backend. The `IVrRuntime` interface leaves
room for: an OpenVR backend (if ever needed) and the **DR-1 fallback**: a 64-bit companion
compositor process owning the OpenXR session, fed eye textures via D3D11 shared handles and
poses via shared memory - only built if 32-bit OpenXR clients turn out unsupported by a needed
runtime.

## Decision log

One file per decision in [`decisions/`](decisions/), named `YYYY-MM-DD-<slug>.md`; `ls docs/decisions/` lists them by date.
A code comment that cites "the ARCHITECTURE decision log" with a date means the file there with that date.
See [`decisions/README.md`](decisions/README.md) for how to add one.
