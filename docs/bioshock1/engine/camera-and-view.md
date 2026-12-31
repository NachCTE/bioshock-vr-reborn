# BS1 engine notes - Camera and view

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Body facing / control rotation (M7.5 session 17, 2026-07-27)

**THE PLAYERCONTROLLER'S ROTATION IS AT `PC + 0x1E4`, it is the view rotation
the camera comes from, an ADDITIVE YAW WRITE TO IT STICKS, and it reaches
locomotion.** Nine-step live probe on the wall save, one boot, all positive -
the `vrbody probe` telemetry line plus the `vrbody poke <deg>` one-shot write
(both in `body.cpp`). This closes the session-11 open question and overturns
the ARCHITECTURE decision-log entry that rejected writing the controller
rotation.

- **It is the AActor layout, inherited.** `AController` derives from `AActor`,
  so `kActorViewDirOffset` (0x1E4, already used on AHands and the pawn) is the
  controller's `Rotation` too. Live: `PC.rot=(144 116 0)` vs
  `pawn.rot=(0 116 0)` - **same yaw, and the PC carries a NON-ZERO PITCH while
  the pawn's is 0**. That is the discriminator: session 11's inference
  ("pawns keep pitch 0, so the pitched view rotation lives on the
  PlayerController") was right, and this is the field. Yaw is the second
  int32, i.e. `PC+0x1E8`.
- **An additive write LANDS and HOLDS.** `vrbody poke 40` wrote yaw
  116 -> 7398; the camera swung 40 deg and the value held across 11 telemetry
  samples over 5.5 s. Nothing recomputes it from another authority.
- **The pawn follows for free.** `pawn.yaw` tracked to 7398 on the next sample
  (the engine's own FaceRotation propagation), so a **PC-only write is
  sufficient** - no pawn write, and therefore no risk of desyncing a colliding
  actor's rotation. `vrbody field pawn|both` exists but is not needed.
- **The engine's own turn COMPOSES on our value.** A synthetic right-stick
  turn took 7398 -> 13324, continuing from the written value rather than
  snapping to a stick-derived absolute. The rotation update is incremental
  (`Rotation.Yaw += delta`), which is what makes an additive transfer safe
  alongside normal player turning.
- **It reaches locomotion.** With the body poked to yaw 13324 (73.19 deg), a
  synthetic left-stick-forward burst walked 780 UU along heading **72.79 deg**
  - a 0.4 deg match to the written facing, and ~73 deg away from the original
  one. So `PlayerWalking` composes movement against this rotation (directly or
  through the pawn copy).
- Pitch is deliberately never written: the engine applies a signed clamp to it
  and the pawn is kept at pitch 0 by design. Yaw only, masked `& 0xFFFF` (the
  engine keeps components in [0, 65535]; the live read of 55599 and 13324 are
  both in range).

**A failed probe is not permanent (issue #155).**
At a headset load, three probes in a row did not land, probably because the world was still frozen while CalcView ran.
The transfer then stayed off for the whole session.
The pawn kept its old facing, the walk stick was turned to follow the view, and the game walks at `BackwardsPct` (0.65) when that direction is behind the pawn.
The player felt it as some stick directions walking slower than others.
The transfer now probes again every 2 s, and each failed probe takes its write back from the field.
To force a failure in a test: `vrbody field pawn`, turn the head, then `vrbody field pc`.

**Walk speed from the left stick.**
`User.ini` binds each stick axis with `DeadZone=0.225`.
`GamepadPlayerInput` squares the magnitude of the two axes and writes `Pawn.GroundSpeed` from it.
In the simulator a full forward push walks at about 450 UU/s, a 90% push at 334, and a full 45 degree push at 350.
The mod compensates the per-axis deadzone on every walking frame (`publish_walking`), so a diagonal gets the cardinal speed.
Menus keep the raw stick.

**THE YAW-TRANSFER INVARIANT (why this cannot re-couple the hand).** The final
camera and BOTH halves of the XR-controller-to-world mapping are functions of
one composite:

```
camera yaw = gameYaw + (headYaw - recenterYaw)
hand rot   = (gameYaw - recenterYaw) + controller yaw
hand pos   = base + R(gameYaw - recenterYaw) * xr_to_ue(pos - recenterP) * scale
```

So adding T to the body while adding exactly T to the recenter reference
leaves the camera and the mapping unchanged - only the body/head-look SPLIT
relabels. Done in integer rotator units it is exact:
`rot->yaw' = (gameYaw + T) + (residual - T) = gameYaw + residual`. That is why
`camera.cpp` keeps the recenter yaw as `int32_t g_recenterYawUnits` (also
wrap_rot-bounded, so it cannot accumulate into ulps larger than a rotation
unit) and why `body::on_calcview` RETURNS the units actually committed rather
than the units requested - the two absorbed quantities are the same integer.

**Flat-measured, wall save, one boot (session 17):**

- Composite `gameYaw - recenterYaw` = **1.27742 rad at every head angle**
  (0/30/45/90/-45, transfer on and off) - five decimal places, unchanged.
- True A/B at head 45: transfer OFF vs ON, the hand's world pose from the
  `[tlm] xrmap` fixed-pose probe read `rot.yaw=13323` in **both** and
  `camYaw=21516` in **both**, while gameYaw and recenterYaw each moved
  +0.78540 rad. Position differed by 0.001 UU (float rounding; the gate was
  0.05).
- `[tlm] yawstep max=+0 units, nbig=0` across the arm transient and steady
  state at ~1650 frames/s - the camera does not move at all when the transfer
  arms, not merely "within tolerance".
- Walk direction, transfer **OFF**: 116.49 deg and 116.67 deg at two head
  angles **90 deg apart** - the walk tracked the body (118.19) and ignored the
  head. That is the reported defect as a number.
- Walk direction, transfer **ON**: at head +45, walk 163.19 / body 163.19 /
  camera 163.19; at head -45, walk 73.20 / body 73.19 / camera 73.19. Walk ==
  body == camera to 0.01 deg, and the pair spans 89.99 deg for a 90 deg head
  change. Both bursts >800 UU with 0.25% straightness.

**Instrument caveat recorded the hard way:** a walk burst that slides along
collision geometry yields a plausible-looking heading that is pure geometry
(one burst read 105.65 deg with 16% perpendicular deviation). Gate every burst
on straightness <= 5% of path length and treat a failure as VOID, not as a
result.

**THE RENDER LOCK'S CORRECTION GOES FLAT UNDER HEAD-LOOK - the transfer's
second, unplanned payoff.** Parked hand, `simhead` swept +-30 deg about a
45 deg base, `[tlm] lock` read at every step. The predicted world NDC (`tgt`)
and `df` came out **identical at every step in both conditions** (the hand is
world-parked and the camera is unchanged, exactly as the invariant requires),
and `targetYaw` held at 16500 throughout. What changed was the correction:

| head delta | predicted ndcX | `lat` OFF | `lat` ON | actorYaw OFF | actorYaw ON |
|---|---|---|---|---|---|
| -30 | +0.088 | 1.04 | 4.50 | 16500 | 19231 |
| -15 | -0.073 | 2.67 | 4.50 | 16500 | 21961 |
| 0   | -0.245 | 6.12 | 4.58 | 16500 | 24692 |
| +15 | -0.458 | 9.16 | 4.73 | 16500 | 27423 |
| +30 | -0.779 | 11.59 | 4.96 | 16500 | 30153 |

With the transfer OFF the lateral correction swings **10.5 UU** across the
sweep (it scales with the camera-vs-actor split, which is what the lock exists
to cancel); with it ON the correction is **flat within 0.46 UU** and actorYaw
tracks the camera in exact 2731-unit (15 deg) steps. `depth` behaves the same
way: a 6.1 UU swing becomes 1.0. Because the lock is applied at gain 0.9, a
swinging correction leaves a swinging residual - the "gun drifts as you look
around" percept - while a constant one leaves a constant, trimmable offset.

**And the ON value lands on the calibrated one: `lat` 4.58 at head 45 with the
transfer on vs 4.57 at head 0 with it off** - i.e. the transfer restores, at
every head angle, the exact zero-split configuration that session 16
calibrated and the user verified in the headset.

**The rendered viewmodel DOES move between the two states, and that is the
mechanism working, not a regression.** At head 45 the world region of the
frame is pixel-identical off vs on (mean abs diff 0.048, against a 0.3
same-condition floor) while the gun+arm region reads 23.4 - and crop-and-look
shows the gun is not merely shifted but **viewed from a different angle**. The
renderer orients the foreground rig by the ACTOR fields, so with the transfer
on the rig is viewed from the camera's own orientation instead of from a
45-deg-stale body facing. The lock corrects POSITION, never viewing angle,
which is why it could never fully paper this over. Removing the split at its
source is what the ENGINE_NOTES session-12 finding ("the user saw the gun move
REVERSED... actor-frame rendering composed against the camera frame") was
always pointing at.

**Instrument that failed, recorded so it is not retried blind:** tracking the
gun across the sweep with an NCC template - even re-localised every step and
re-cut from the previous step's match - produced correlations of 0.56-0.79 at
every step but the trivial self-match. The composition changes too much per
15 deg for template chaining to survive, so every pixel number from it is
VOID. The `[tlm] lock` telemetry above is the template-free instrument that
answers the same question, and it should be preferred.

**Nuance the flat sweep exposed - the cull is direction-dependent.** `simpose`
parks the synthetic hand in the RECENTER frame, i.e. it models "the head turns
but the hand stays put in the world". In that case the transfer *increases*
hand-vs-body (0 -> -45 deg at head 45, measured: actor yaw 21516 vs target yaw
13323). The reported symptom is the other case - the user physically swivels,
so head AND hand rotate together in the world while the in-game body does not
- and there the transfer drives hand-vs-body to ~0. Both are real; the
residual/cull sweep is the instrument that quantifies where the boundary sits
in each direction.

**The sweep, measured 2026-12-30 (#57): there is no cull angle.**
The instrument is one `dumpframe` per head pose, counting the draws of the hands and gun by index count: 26178 (4 draws), 14595 (2) and 7704 (2).
They are absent from the dump when the player has no hands, which is the control.
The head yaw went through 360 degrees in 15-degree steps, in the four combinations of these two:

- the controllers following the head (the whole body turns), or parked in the world 0.45 m ahead of the starting view (a head-only glance);
- `vrbody on` or `vrbody off`.

All 96 frames drew the same 8 draws, including with the parked hands fully behind the view.
So the engine does not cull the rig by the angle between the hands, the body and the view.
A hand that leaves the picture in a glance has left the frustum, not been culled.
Measured on VRTest in the simulator with the pistol.
Not covered: head pitch, other weapons, and a hand a few units from the camera (the near-anchor case in `rendering-and-lenses.md`).

## The recenter reference and the runtime's own moves of LOCAL (2026-12-27)

`g_recenterPose` is a head pose in the LOCAL space, so it is only good for the space it was taken in.
Virtual Desktop starts a session with LOCAL on the floor and moves it onto the head 0.4-0.8 s later, and again at each system recenter (`docs/VERIFICATION.md`, issue #190).
In an ordinary start that is over before play begins.
When the headset connects during play, the first recenter fell before the move, and the camera stayed the head's height, about 1.6 m, too low: under the floor or the water, with only the HUD in sight.
`HeadPose::space` counts the moves (`core/vr/local_moves.h`), and the first pose in a new space becomes the reference, height included, also in standing play (`recenter_plan.h`).
SteamVR sends no such event and does not move LOCAL.

## Session 65 (2026-08-23) - the world FOV is overridden BELOW CalcView

### The bathysphere renders 80 deg while CalcView reports 100

The "black square" on a bathysphere was never the cinematic quad. Falsified
directly: `vrcine off` kills `g_cineActive` outright and the box survived it.

What actually happens, measured on the frame the player presses A:

```
19:48:40.950  scripted: forced move BEGAN  (ctl+0x9E0 = 1)
19:48:40.957  fov watch: WORLD tanH=0.839100 (hfov 80.00 deg, 12/12 votes)
19:48:40.966  rendered-fov mismatch ON (rendered 80.0 deg vs option 100.0)
19:48:40.969  xr: claim substituted from the live WORLD lens (hfov 80.00 deg)
```

**CalcView reports `fov=100.0` for the entire ride** - every sample, boarding to
landing. The narrowing therefore happens DOWNSTREAM of CalcView, which is why
nothing in the camera path could see it and why the fov watch is the only
instrument that catches it.

The mod's response was correct and was itself the visible defect: it re-claims
the OpenXR layer at the measured 80 deg, so the image fills 80 deg of a wider
headset - a correct, full-resolution picture sitting in a box with black around
it. Reported as "renders in a square, but the resolution is the same".

### The two fields, and they were already in this file

`PC+0x45C` is the world lens and `PC+0x648` its mirror. **Both were already
derived here for another purpose**: the foreground scene-node ctor is passed
`float PC+0x45C` (default 75.0) beside `PC+0x460`, and the note on `PC+0x65C`
records the "75/75/60 fov floats" at `PC+0x648..0x650`. Session 65 only needed
to WRITE them.

BRVR reached the same two fields independently (`ClampWorldFov`, its
`WorldFovOffset`/`WorldFovOffset2`) and measured the narrow side as 75.0 -> 60.0.
**The numbers do not transfer** - this build reads 100 -> 80 - but the offsets
agreeing with a derivation already in this tree is the corroboration that
matters.

### Why the guard is gated, and why the gate is not `bathysphere()`

The window is `forced_move() || bathysphere()`. The narrowing lands **1.2 s
before** the ride flag, on the forced-move frame, so gating on the ride alone
misses the start - which is precisely the moment the player sees the box appear.

Two things depend on the guard staying narrow:

1. **It would blind the cutscene detector.** One leg of `wantCine` fires when the
   game renders a different fov than it claims. Clamping globally deletes exactly
   that evidence - BRVR's own `CONSOLIDATION.md` names this as integration hazard
   number one for this port.
2. **Weapon zoom uses the same field.** `Hands::FadeFOV` drives it downward when
   you scope. A global floor would fight it; you cannot scope on a bathysphere,
   so the gate removes the conflict rather than special-casing it.

The restored value is SAMPLED, not hardcoded: whatever the lens read while no
scene owned the camera. That accounts for the user's own FOV option for free.

## Session 65 (2026-08-23) - the turn jitter, and the wall that looks like a pause menu

### The turn jitter: measured, NOT solved, and the attempt is reverted

Reported as: walking a circle is smooth while the turn stick is barely over, and
past an exact repeatable threshold it goes jittery. Predates every turn change
this repo has made. **Six headset runs. The anomaly is real and located; whether
it is what the player FEELS was never established, and the fix was reverted.**

What is measured and can be relied on:

- **It is not our input.** The composed pad the game actually consumed reads flat
  to three decimals (`composedRx -0.428..-0.428`) across whole windows in which
  the engine's yaw rate swings from 5 to 349 deg/s.
- **It is not the body transfer.** `resid` stayed at 0.00-0.02 deg throughout,
  the 180 deg/s slew cap never engaged, and the movement stick was never rotated
  (0 STRADDLE events in 570 samples).
- **It never stalls.** Zero frames where the yaw failed to advance, in any run.
- **The engine advances its own yaw unevenly**: about seven normal steps then one
  of ~2.5x, repeating every **125 ms (8 Hz)**. Confirmed across two different
  clocks and two frame rates - 8 counted frames at 64/s and 15 at 120/s are both
  125 ms - so it is time-periodic, not frame-counted.
- **Frame time amplifies it**, at a fixed stick: 1.98x at 8 ms/frame, 2.11x at 9,
  2.57x at 10, 3.67x at 12, **5.29x at 13**. So the lag spikes and the turn
  jitter are the same subject; fixing pacing would reduce the jitter.
- **There is a separate, real deadzone cliff**: mean turn rate jumps ~5x from
  3.5 to 16.7 deg/s across |rx| 0.20 -> 0.25, straddling the game's 0.225
  per-axis deadzone, and the response is nearly flat above it (16.7 at 0.25 to
  24.6 at 0.45). Worth fixing on its own merits.

**THREE PROBE REVISIONS WERE SPENT MEASURING THE INSTRUMENT.** Recorded because
the next person will reach for the same clock:

1. `GetTickCount64` has **15.625 ms** resolution and this path runs at ~245/s, so
   most calls read `dt == 0`. Worse, the sampler updated `prevYaw` before the
   `dt > 0` guard, so those frames' yaw was DISCARDED. The residue produced a
   convincing "double step every 8 frames" - which is exactly 8 x 15.625 ms.
   **Use QueryPerformanceCounter for anything sub-frame.**
2. A 20 Hz sampler against a ~120 Hz frame cadence aliases: `dt` alternated
   59/68 ms with the rate alternating against it, which is indistinguishable
   from a real oscillation. **Accumulate every call; throttle only the summary.**
3. A summary that resets its accumulators before reading them logs nothing. One
   whole run produced 38 windows and zero sequences.

**The attempted fix, and why it was abandoned rather than turned off.** A
view-only spike clipper: clamp the excess of a step over its local average out of
the yaw CalcView returns (through `yaw_adjust_units()`), and bleed it back over
the next few frames. Deliberately NOT a field write, which is what kept
graveyard entries 12, 13 and 16 out of scope entirely rather than merely handled.
It built and shipped behind an F10 toggle; the player still felt the jitter, and
the session ended before establishing whether the yaw anomaly is the percept at
all. **The turn probe could never have answered that** - it reads the engine's
yaw FIELD, and a view-only correction only changes CalcView's out-parameter, so
the probe is blind to it by construction.

**The open question, and it is the first thing to settle before any more work:**
is the jitter the VIEW rotating unevenly, or the DIRECTION OF TRAVEL stepping?
Everything above measures the view. Graveyard entry 14 is the movement-side
candidate and is untested for this symptom.

### Walking into a wall drops the view to the cinematic quad

**The bug**: walk into a wall and the world renders in an anchored square exactly
like the pause menu; the hand renders but cannot be moved; the game keeps
running. It toggles on and off as the player walks into and away from the wall,
and it persists if they quit while it is active. Several walls in one area.

**The cause is a hard-coded draw-count threshold**, `hud_capture.cpp`:

```
ID3D11Resource* scene_leader() {
    ...
    // A handful of DSV-bound draws is not a scene (the fg rig pass has ~14);
    // the world pass has hundreds. 32 is comfortably between.
    return (best && best->n >= 32) ? best->res : nullptr;
}
```

A view filled by one near wall draws too little geometry, the winning render
target falls under 32 DSV-bound draws, `scene_leader()` returns null, and the
screen-only verdict trips:

```
screenOnly = scene_leader() == nullptr && g_swfDrawsThisInterval >= 20
```

`screenOnly` is an unconditional term in core's `wantCine`, so the projection
layer drops to the M2 quad - the same path menus use, which is why it looks like
the pause menu and why the anchored placement is identical.

**Measured 2026-08-23, 19 transitions in one run:**

```
22:19:19.661 screen-only interval off (swf draws 145, world pass present)
22:19:19.710 screen-only interval ON  (swf draws 145, world pass absent)
22:19:19.723 xr: cinematic quad ON (strict=1 stale=0 fovMismatch=0 screenOnly=1 uiPaused=0)
```

**THE SWF HALF OF THE PREDICATE IS DEAD.** `swf draws 145` is identical on both
sides of every transition - ordinary gameplay is always far above the 20-draw
floor, so the guard that was meant to stop single stray draws tripping the
verdict contributes nothing. In practice `screenOnly == (scene_leader() == null)`.

**`strict=1` throughout**, which is the useful discriminator: the strict gameplay
verdict held the whole time the quad was up. A momentary world-pass loss while
the gameplay verdict is TRUE is not a loading screen, and gating on that looks
more promising than tuning 32 - a threshold has no correct value here, because
"how much geometry is on screen" is a property of the level, not of the mode.

The 3-interval hysteresis already present (`g_screenOnlyStreak >= 3`) is not
enough: a wall is not momentary, it lasts as long as the player faces it.

### NOT A BUG: the interact prompt aims with the HEAD, not the controller

Reported 2026-08-23 as a soft lock - the flying turret wedged in the first
Medical Pavilion door offered no hack prompt while vending machines, lootables
and money on the ground all did. It was aim, not a defect: the player was not
looking down far enough at it.

Worth writing down because the false alarm is a good one. The use/interact trace
is the ENGINE's, so it aims along the engine's view pitch - and in VR that value
is driven only indirectly, by the session-30 pitch servo steering it toward the
head through the game's own input path. **Pointing a controller at something
does nothing for the prompt; you have to physically look at it.** Objects with
generous use volumes (money, loot, a vending machine you walk into) hide this;
a small device low in a doorway does not.

If a prompt ever genuinely will not appear, the F10 input section's "Kill
right-stick pitch under VR" is the A/B: unchecked, the right stick's Y goes back
to the game as an ordinary look axis and can pitch the engine's view directly.
If the prompt appears that way and not otherwise, the servo has stalled - it
fails open to the plain kill, and a frozen engine pitch is invisible until
something the engine owns aims with it.


## Head-motion bobbing in sequential stereo, measured in the simulator (2026-12-30, #62)

Setup: 1-Medical by `-loadmap`, "both eyes every frame", DLSS off, simulated Quest 3 at 72 Hz, `worldScale` 96, IPD 63 mm.
A temporary log line recorded the final camera of each eye and the pose submitted with each eye image, every frame.
No defect was found, and nothing was changed.

- Still head, standing: the camera of each eye is identical from frame to frame (range 0.000 UU).
- Still head, walking on flat ground: the camera height is constant (range 0.000 UU), so no game view bob reaches it.
- Walking over a floor rise of 12 UU: the pawn's eye point jumps by up to 6.6 UU in one frame, and the camera rises by at most 0.88 UU per frame (`step_smooth.h`).
- Walking into a wall: the pawn's eye point moves in steps of 0.25 UU over a 0.75 UU range, and the camera stays within 0.1 UU.
- After stopping: the camera settles once by 0.44 UU (4.6 mm).
- Eyes: 6.046 UU apart (63 mm at 96 UU/m), with the same rotation and height, and 0.3 m of head movement moved the camera 28.8 UU.
- Pose tag: with the head still, yawing at 60 deg/s and moving, the submitted pose matched the pose the left eye was rendered with (position within 0.007 mm, rotation within the log's precision of 0.17 deg, where one generation at 60 deg/s is 0.83 deg).
- While walking, CalcView runs more than once per tick and the first call can still return the previous position; the left eye's build always used the last call, which is the one the right eye replays (0 mismatches in 308 frames).

Not covered: a real staircase, and anything the headset adds.
The simulator has no prediction error and no reprojection, so it cannot show how the runtime handles head translation when the image is one frame old.

## The player's Head actor and the Big Daddy helmet (2026-12-21, #154)

The pawn's `Head` property is an actor the game moves each tick through `Head.UpdateLocationAndRotation`, which takes its pose from `PlayerController.CalcFirstPersonView`.
That is the flat view: the pawn's eye and the control rotation, with no headset pose in it.
Whatever is attached to `Head` rides that flat pose; in the Proving Grounds that is the Big Daddy suit's helmet overlay, class `Sci_Poverlay`, based on `Head` about 1 UU in front of it.
In the headset the helmet therefore hung where the flat face would be, so turning or leaning the head looked out of it.
`SetLocation` returns false on both `Head` and the helmet (measured in 7-Gauntlet), so `camera.cpp` `place_head` writes the riders' `Location` and `Rotation` in place after the tick and before the render.
Each rider keeps the offset from `Head` it had when first seen, moved 9 UU back, laid on the headset's centre eye; the game writes the flat pose back on its next tick.
The 9 UU was set in the headset with `vrhelmet <forward> <right> <up>`; at the flat offset the visor sat too close to the eye.
The riders are found once a second by their `Base`, through the level's actor list.
Checked in the stereo simulator on 7-Gauntlet: the visor stays centred with the head turned 25 degrees, pitched 35 degrees and moved 20 cm forward.
