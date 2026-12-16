# BS1 engine notes - Arm IK

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Session 71 (2026-08-30) - THE OFF-HAND SWIVEL: the rig actor's DrawScale multiplies bone translations

**SOLVED, headset-confirmed.** The reported bug: *"Rotating the right hand causes
the left one to move as well. Turning the pistol left causes the left hand to
swivel towards the right hand... it doesnt apply rotation to the left hand, but
it just moves it positionally in a swivel depending on right hand rotation
horizontally."*

### The mechanism

`AHands` (the rig actor) ships with **DrawScale = 0.8000**, and the foreground
rig path **multiplies every bone TRANSLATION we write by it**. So a component-
space position `p` that we write renders at `k*p`, with `k = 0.8`.

The free hand's target is built to cancel the actor exactly:

```
ptc   = inv(A) * (want - actorLoc)          <- what we write
world = actorLoc + A * (k * ptc)            <- what the engine renders
      = k*want + (1-k)*actorLoc
```

With `k != 1` a share `(1-k)` of **actorLoc** leaks into the free hand's world
position - and `actorLoc` is the HELD hand's position plus its placement offsets
rotated into the held hand's own basis. Rotate that wrist and `actorLoc` swings
through an arc; 20% of that arc lands on the off hand. Measured this session: the
actor's location swung **103 UU in x and 96 UU in y** across a 344 deg sweep, so
the leak is ~20 UU - a plainly visible swivel.

Every part of the symptom falls out of that one term:

| Observation | Why |
|---|---|
| position moves, orientation clean | a scalar on translations cannot touch a quaternion |
| tracks the HELD hand's rotation | `actorLoc` carries the held hand's rotated offsets |
| magnitude grows with distance from the actor | the leak is `(1-k) * actorLoc`, and the cancellation error scales with `\|want - actorLoc\|` |
| **only the OFF hand, never the held one** | the held hand's anchor sits essentially ON the actor, so `\|want - actorLoc\| ~ 0` and the leak lands on the same point. The free hand is an arm's length away. **This asymmetry is the tell** - nothing else in the subsystem predicts "only the other hand moves" |

### The fix

`drive_free_hand()` divides its component-space target by the rig actor's
DrawScale before writing (`bones.cpp`, grep `FREESCALE`):

```cpp
float k = 1.0f;
if (ds_read(handsActor, &k) && k > 0.01f && fabsf(k - 1.0f) > 0.001f) {
    ptc[0] /= k; ptc[1] /= k; ptc[2] /= k;
}
```

Read live rather than hardcoded: 0.8 is what the shipped rig authors, not a
constant of the engine, and a rig that ever authored something else would
silently reintroduce the bug.

**BRVR had this from the start** and we had the measurement and did not use it.
`FreeHandModelPos()` in `Camera/CameraHook.cpp` divides by `handsScale` with the
reason in one line: *"DrawScale scales the whole mesh, skeleton included, so a
bone moved by N model units renders as N * scale centimetres."*

### Why it took a whole session, and the lesson

**Session 16 measured this exact behaviour and recorded it** (see "Rig-actor
DrawScale + drive positions pre-divided by s" above): *"bone positions round-trip
through the scale - written p renders at s\*p"*, and *"the fg rig path consumes
actor DrawScale for bone translations but NOT for skin/attached-mesh size."*

The headline that survived into the code was **"the rig actor's DrawScale does
not size geometry"** - true about mesh SIZE, and it buried the half that mattered.
The finding was never wrong; the summary of it was lossy, and the lossy version
is what every later session read. **When a measurement has two halves, the
summary must carry both, because the summary is what gets reused.**

### The probes that read clean, and why they all could

FREEPROBE, FREETARGET, FREEHOLD and ACTORWATCH all read clean or constant while
the bug was live, because **every one of them measures the input or component
space**. The multiply happens AFTER, in the engine's bone->world step, which
nothing had ever measured. A probe that cannot see the stage where the defect
lives will always report health.

Four instruments read zero in this session for four different reasons - zero by
algebra (measuring through the transform it had just cancelled), zero by timing
(a window that closes before the engine acts), zero by an unchecked read (a
failed read seeded from the value it was compared against), and zero by masking
(`reapply()` restoring the value before the comparison). **Before believing a
silent probe, ask what it would print if the defect were present** - and check
that the stage it samples is the stage the defect lives in.

### Corrections this session leaves behind

- **ACTORWATCH is not a defect meter.** With the head and both controllers held
  still it reads a CONSTANT (84 of 88 samples bit-identical at
  `pitch +42.0 yaw +24.7 roll +2.1`). It is the standing difference between the
  rotation we write (the controller's) and the one the engine writes (the view's),
  so it can never be zero while the mod deliberately writes a different rotation.
  Do not chase it to zero.
- **There is no actor race.** The actor holds our value at CalcView (0.1 deg) and
  through scenedraw (FREEPROBE, 115 samples, bit-identical). Cancelling the
  engine's actor instead of ours is a measured no-op.
- **The rig actor's DrawScale is NOT inert.** It does not size geometry; it does
  scale bone translations. Both halves are true and both matter.

### The off hand needed the SAME two-knob split as the weapon (2026-08-30)

Reported immediately after the DrawScale fix landed: *"they are decoupled, but now
the offhand is having the pivot problem the weapons had when I adjust the
position/rotation with the numpad."*

`g_offHandPosCm` is applied along the TARGET's own axes - `ptc += qtc * o`, i.e.
INSIDE the hand's own rotation - so in world the anchor sits at `want + T*o`. As
the free hand's own rotation `T` changes, the anchor orbits `want` at radius
`|o|`. **The knob is a pivot**, and tuning it to move the hand displaces the point
the hand turns about. That is the weapon's grip-offset defect exactly, inherited
by a hand that was written later:

> *"The grip offset IS the pivot - and that is why tuning it could never work...
> Using it to correct the gun's HEIGHT displaces the pivot by the same amount,
> which becomes an orbit the moment the wrist rotates."* (15 cm bought an 8 inch
> orbit.)

The weapon's answer was **two knobs, two jobs: grip = where it pivots, view =
where it sits**, with placement applied in the VIEW frame after the model
transform where it cannot create a lever. The off hand now has the same pair:

| knob | frame | job |
|---|---|---|
| `off_hand_cm` (`offHand*Cm*`) | the hand's own axes, inside the rotation | where it **pivots** |
| `off_hand_view_cm` (`offHandView*Cm*`) | the camera basis, on the WORLD target before the push into component space | where it **sits** |

The numpad's free-hand position mode drives the VIEW knob (help text: `FREE-HAND
PLACE`), because "move the hand" is what a tester means when they reach for it;
the pivot knob stays reachable through `hands.ini`. Roll is dropped from the
camera basis for the same reason the weapon drops it - the camera's own roll must
not tip placement.

**The general rule, now paid for twice:** an offset applied inside a rotation is a
pivot, not a placement. Any new knob that nudges a driven mesh has to say which of
the two it is, or it will be tuned as one and behave as the other.

## Session 72 (2026-08-30) - THE OFF HAND'S ARM: eight couplings, and the shape they share

**SOLVED, headset-confirmed: the off-hand arm is fully decoupled from the held
hand.** This is the long half of the off-hand work and it is worth reading before
touching either arm, because the same mistake recurs in eight different places
and one of them will be made again otherwise.

### The shape every one of them shares

> **A quantity that is not fully determined by the solve takes the frame it is
> written into, and that frame is the ACTOR - which is the held hand.**

The free hand's bones live in component space, which is relative to the `AHands`
actor, and this mod writes that actor from the HELD controller every frame. So
component space *spins and translates with the held hand*. Anything that is not
pinned to a world-anchored reference is therefore pinned to the other hand.

s70i had already written this down for the shoulder - *"the entire space the arm
lives in spins with your wrist... there is no bone write that can fix that"* -
and the lesson did not get carried to the other seven cases.

### The eight, in the order they were found

| # | symptom | cause |
|---|---|---|
| 1 | off-hand IK worked in some runs, not others | `g_armRefValid` was set ONLY in `drive()`'s settle window, indexed by the HELD hand. The free hand had an arm reference only if that hand had previously been the driven one - **equip-history dependent, not build dependent** |
| 2 | "the right hand drives the left arm's rotation" | when it did fire, it solved the free arm from `g_armRef`/`g_armW0` captured in the HELD role, and read `g_ref` (the held bank) for scale |
| 3 | hiding the driven arm silently killed the off arm's IK | `g_collapse` was one global doing two jobs for two hands: hiding the driven sleeve AND gating `solve_arm()` for both |
| 4 | bicep and elbow roll with the held hand | `quat_from_to` returns the MINIMAL rotation - **zero component about the axis** - so the arm's roll was never set by the solve. A free DOF takes the actor |
| 5 | forearm still rolls after 4 | the twist HELPERS (22/23) were built from the bare swing, so their axial DOF was free and the hand twist rode on top of it |
| 6 | elbow orbits the arm axis | the pole is a blend, and its `poleRig` half is `aSEn` - a capture-frame COMPONENT-space direction. At the shipped `ElbowFollowWrist=0.4` that was 40% of the pole spinning with the actor |
| 7 | shoulder shifts forward/back as the weapon pitches | the rig DrawScale (0.8) multiplies bone translations; the wrist target was divided by it and **the arm was not**, so the shoulder rendered at `0.8*sWorld + 0.2*actorLoc` - a fifth of the actor, on a 44 cm lever (`posFwdCmR`). Then, with S and W divided but the bone LENGTHS not, the triangle was closed with sides 1.25x short of its own hypotenuse and the elbow slid |
| 8 | "the two forearms are perfectly synced" | **`g_elbowPrev` held last frame's elbow in COMPONENT space.** Smoothing this frame's elbow against it while the actor had travelled in between dragged the elbow after the actor. The wrist is not smoothed, which is why it was immune - and a fixed wrist with a dragging elbow pivots the forearm |

### What each DOF is pinned to now (free arm)

| bone | roll pinned to |
|---|---|
| clavicle | authored; shoulder is head-relative (s70i) |
| upper arm | the pole |
| elbow / forearm | the pole |
| twist helper 22 | pole + 0.5 x hand twist |
| twist helper 23 | pole + 1.0 x hand twist |

The twist angle is measured about the forearm axis against the hand's
**actor-cancelled** orientation (`qtc`), which is what makes it independent of the
held hand rather than a correction applied afterwards.

### Fallout 4's FRIK named the fix

`rollingrock/Fallout-4-VR-Body`, `src/skeleton/Skeleton.cpp` (`setArms` /
`solveArmToHandWorldTarget`, algorithm credited to SkyrimVR's VRIK):

> *"For non-power armor, `forearm2` and `forearm3` receive opposing rotations
> based on computed wrist twist."* - the arm's roll is driven EXPLICITLY from the
> hand, never left free.
>
> *"Hand rotation is decoupled from arm solving."*
>
> *"Each arm solves independently via the `isLeft` parameter, with no cross-arm
> coupling in the solver logic."*

BS1 has the same bones: `patterns.h` records the sleeve as *"3 clavicle,
4 upperarm, 5 elbow, **22/23 forearm twist helpers**"*. This tree was writing
22/23 with the forearm's own swing and no wrist twist at all.

**Not yet ported, and worth having:** FRIK's shoulder reach offset
(`norm(shoulderToHand) * adjust * armLength * 0.08` - ours anchors the shoulder
rigidly) and its elbow constraints (law of cosines with hand-behind-body,
chest-crossing and arm-lift limits).

### MEASURED NEGATIVE: there is no script-level IK surface

`HavokSkeletalSystem.uc` is a **4-line stub** and the only IK class in the
decompiled tree is `AnimNotify_FootIK`. There is no skeletal controller to hook
from UnrealScript. **The bone array is the only lever** - do not go looking again.

### The two probes that did the work, and what skipping them cost

- **ARMHOLD** - reads the free arm's five bones back after the write. All five
  held to **0.0 UU / 0.1 deg across 41 samples** while the held hand was twisted
  every way, which killed the entire "something re-evaluates the arm" class in one
  run and sent the search back into the solve's own inputs, where the faults were.
- **FOREARM** - lifts the free elbow and wrist into WORLD. With the off hand held
  still: **wrist steady to 0.4 UU, elbow swinging 25 UU.** Every geometric input
  to the elbow was fixed, so the culprit had to be the only STATEFUL term - the
  smoothing. Found #8 in one run.

**Three whole-arm corrections were tried before the first probe was written and
all three made the coupling worse:** `inv(A_now) * A_capture`, its inverse, and
rebuilding the orientation in world. Three DIFFERENT shapes failing the same way
is not three wrong signs - it means the correction is aimed at the wrong thing.
Stop at the second and measure.

### Standing rules for this subsystem

1. **Anything derived per frame must be anchored in world or in the head frame,
   never left in component space.** That includes smoothed and remembered values -
   #8 was pure state, not geometry.
2. **Every rotational DOF must be explicitly pinned.** `quat_from_to` leaves the
   axial one free; a free DOF is a coupling waiting to be reported.
3. **The DrawScale divide applies to EVERYTHING written as a bone translation**,
   and to any length compared against one.
4. **Per-hand state must be per hand, and per-role state must be per role.** #1
   and #2 were one bank serving two roles.
5. **Measure before the third attempt.** Both probes above answered in a single
   run what several code changes could not.

## Session 73 (2026-08-30) - MAKING THE FREE ARM ROTATE: frames, gradients, and the hinge

Continues session 72, which decoupled the free arm's POSITION. This is the half
that made it rotate correctly, and it is signed off in the headset: *"it looks and
feels amazing"*.

### THE ONE-LINE SUMMARY

> **The held arm is CARRIED by the actor. The free arm is not, so everything the
> actor was doing for it implicitly has to be reconstructed explicitly - and each
> thing that was not reconstructed showed up as a coupling, a lock, or a pinch.**

Every fault below is one more thing the actor had been doing for free.

### THREE FRAMES, AND USING THE WRONG ONE COST THREE REGRESSIONS

This is the single most expensive lesson of the two sessions. "Not the actor" was
never the answer; there are THREE candidate frames and most of this subsystem
wants the third.

| frame | moves with the HELD hand | moves with the PLAYER | use it for |
|---|---|---|---|
| component (actor) | **yes** | yes | nothing that must stay put |
| world | no | **no** | nothing that must follow the player |
| **body** (`base[XYZ]` + body yaw) | no | yes | almost everything |

Measured failures, one per wrong choice:

- **elbow smoothing in COMPONENT space** -> the elbow dragged after the held hand;
  the forearm pivoted about a fixed wrist and the two forearms read as "perfectly
  synced" (s72u).
- **elbow smoothing in WORLD** -> running forward left the elbow behind while the
  shoulder and wrist travelled with the body, and the arm STRETCHED (s72w).
- **rig pole fixed in WORLD while its blend partner was body-relative** -> the
  elbow oscillated in lockstep with the right stick: *"it feels like right stick
  controls the placement"* (s72x).

s70i had already chosen the body frame for the shoulder and written down why. The
rule generalises: **anything derived per frame, including remembered and smoothed
values, belongs in the body frame unless there is a reason it does not.**

### A QUANTITY CANNOT BE MEASURED AGAINST SOMETHING THAT MOVES WITH IT

Two separate faults, same shape:

- `ElbowFollowWrist`'s follow half was the AUTHORED bend - a fixed direction - so
  it never followed a wrist at all. Rotating the off hand moved the hand and left
  the elbow, pinching the mesh between them. It now takes the free hand's own
  orientation (`qtc`), which is actor-cancelled (s73b).
- ...but the SAME vector was also the reference the segments' roll is pinned to,
  and the twist is the residual between that pinned forearm and the hand. Once
  the pole followed the wrist the residual collapsed and the forearm stopped
  rolling: *"the elbow pivots out, but it doesn't seem to rotate at all"*. The
  roll pin keeps a body-relative pole; the elbow position keeps the blended one.
  **Two jobs, two poles** (s73d).

### THE ELBOW IS A HINGE, SO IT CANNOT HOLD A TWIST STEP

The first twist gradient was 0.25 bicep / 0.50 forearm - a 0.25 STEP across the
elbow, up to 45 degrees of twist discontinuity at a joint with no twist axis. The
skin spanning it absorbs the whole step, which is the hourglass. Raising the
bicep alone would only have moved the pinch.

**Segments either side of a hinge must carry the same roll**, and the gradient
belongs inside the forearm, where the twist helpers exist because that is where a
real forearm pronates - radius over ulna, between elbow and wrist.

### UNWRAP BEFORE YOU SCALE

`atan2` returns `(-pi, pi]`, so the twist jumps 2pi at one point in the wrist's
travel. A full turn is INVISIBLE on a bone given the whole angle - which is why
the wrist end never flickered - but the gradient multiplies it by a FRACTION, and
a fraction of 2pi is not a full turn: the forearm snapped 180 degrees and the
bicep 90. ARMIK logged it flipping `+179.9 / -179.9`, which is how it was found.

**Any angle that will be scaled, blended or interpolated must be made continuous
first.** Carry it across frames by the shortest step and accumulate. That is
continuity, NOT smoothing - there is no lag - and the comment says so, because
the two look alike in a diff.

### EASE DERIVED JOINTS. NEVER EASE A JOINT THAT MUST MEET SOMETHING UNSMOOTHED

The twist was eased on the elbow's lane, copying FRIK. Wrong here: the twist
exists to make the forearm MEET THE HAND, and the hand tracks the controller
live. Easing one side of a junction guarantees a visible mismatch for the length
of every wrist movement - exactly when a wrist is looked at.

FRIK eases because its twist is an `asin` of a dot product, noisy near the poles.
Ours is an `atan2` of an already-stable orientation, so there is nothing to
denoise. The ELBOW keeps its easing: it is a derived joint with no counterpart to
match, which is the case easing is for.

### TWO BONES DO NOT SHARE AN AXIS CONVENTION

The twist was the raw angle between the forearm's local up and the hand's, and a
hand's local axes are not its forearm's. That difference baked in as a constant,
so the wrist never quite met the hand - small, identical on both hands, present
with NO trim dialled.

The helpers want the CHANGE in twist since the authored pose, so the same angle
is measured between the AUTHORED forearm and AUTHORED wrist and subtracted. It is
derived from capture data, so it is automatically right per weapon and per
plasmid with no constant to tune.

**And a trim must never be used to hide it.** A mirrored right-hand rotation
trim was seeded on the theory that the plasmid off hand needed the left's -206
roll; the tester reported the rotation already matched their controller untuned,
which meant the fault was downstream and the trim was masking it. Reverted. A
trim that compensates for a real fault is how the next session is lost - the same
way `ElbowFollowWrist` sat as a slider over a frame bug for three sessions.

### THE SCALE ARITHMETIC, WRITTEN OUT ONCE

A component-space vector `v` renders at `k*v`, where `k` is the rig actor's
DrawScale (0.8 on the shipped rig).

- A POINT that must land at a given world position is written `p/k`.
- A LENGTH compared against a distance between two such points is written
  **unchanged** - the authored segment renders at `k*|a|`, which in the divided
  space is `k*|a|/k = |a|`.

Dividing the lengths as well stretched every segment by 1/0.8, the forearm
overshot the hand, and the skin between the last helper and the wrist stretched
to cover it: *"like you have a super long wrist"*.

### THE SHARE IS 1.0 BECAUSE THAT IS WHAT THE HELD ARM DOES

The held arm gets no explicit twist at all - the twist block and `pinRoll` are
both `freeBank`-gated, and the held call site passes `handQ = nullptr`. Its whole
roll comes from the actor, which rotates fully with the held controller. So every
held-arm segment rotates 1:1 with that wrist: share = 1.0, no gradient.

`g_armTwistShare` therefore ships at 1.0 - a deliberate match, not a guess - with
`vrbones armtwist <0..1>` live for anyone who wants the bicep to roll less than
the wrist, which is what a real humerus does.

### STANDING RULES (extending session 72's five)

6. **Pick the frame deliberately: component, world, or body.** Body is usually
   right. Three regressions came from moving something out of a wrong frame into
   another wrong one.
7. **Never measure a quantity against a reference that moves with it.** If a pole
   both places a joint and defines the zero of an angle, it needs to be two poles.
8. **Segments either side of a hinge carry the same roll.** Gradients belong
   inside a segment, not across a joint that cannot twist.
9. **Unwrap any angle before scaling, blending or interpolating it.** A 2pi jump
   is invisible at weight 1.0 and a disaster at every other weight.
10. **Ease derived joints only.** Anything that must meet an unsmoothed thing must
    itself be unsmoothed.

### STILL OPEN: the two arms should be ONE implementation

`solve_arm()` is already shared - both hands call it - but its behaviour forks
internally on `freeBank` in six places: the twist gradient, the roll pins, the
smoothing frame, the reference bank, the shoulder mirror, and the DrawScale
divide. So the arms are one function and two behaviours, and every fix this
session had to be written for one of them.

That fork exists for a reason - the held arm is carried by the actor and the free
arm is not - but it is no longer a NECESSARY reason. Now that the free path
solves an arm explicitly and correctly from nothing but that hand's own
controller, it should reproduce the held arm too: the actor would still carry the
rig, but the bones get overwritten either way, so the result should be identical
while the code becomes one path.

**Do it as its own change with its own headset pass.** The held arm is the
signed-off, headset-accepted baseline, and unifying is exactly the kind of change
that trades a known-good half for elegance. The gate is: with `freeBank` forced
true for both hands, the held arm must be indistinguishable from today.

## Sessions 75-76 (2026-08-31 / 09-01) - THE FOREARM'S TWIST: a rest pose, and a second joint

Recorded 2026-10-07 from the code and the commit trail; the sessions themselves
ended without a handoff. Everything here is `solve_arm()`, free arm only - the
held arm's twist is carried by the actor and never derived (`handQ` is null).

### The accumulator must carry the TRUE angle (s75b)

s75 (`d03ac49`) bounded the unwrapped twist at +-85 deg and stored the CLAMPED
value back as the unwrap's previous angle. Measured at a collapse point, arm
completely still and every other quantity healthy (swingDot -0.51, fp 1.0000,
poleTilt 2 deg): raw read +250 deg frame after frame, clamped to +85 - a 165 deg
error held rock steady.

Why: the unwrap takes the shortest step FROM THE LAST TRUE ANGLE. Pin that at the
limit and, with a true measurement near -110, the shortest step from +85 wraps to
+165, lands on +250, clamps back to +85, and re-derives the same wrong branch
next frame. A stable fixed point in the wrong place, at a different pose per
direction because the branch depends on the side it was approached from.

**Rule: clamp what drives the bones, never the state an unwrap steps from.**

### Joint limits are about the joint's REST pose, not zero (s75c)

The measured twist is between the forearm's local up and the hand's, and those
two bones do not share an axis convention; s72z subtracts an authored constant
for that and under-corrects. Measured: the free arm's twist at rest has a median
of -59 deg (92% of samples negative, 163 past -85 against 5 past +85; -59.9 at
the captured neutral). A limit centred on zero therefore gave ~26 deg of travel
one way and ~144 the other - the reported "collapses one way, works the other".

So the rest angle is captured as the first measurement after a reference drop
(the settle gate - the arm is at rest there by definition), dropped wherever the
reference is (`free_ref_drop`, `on_world_change`), and both the limit and the
applied rotation are about it. Splitting the ABSOLUTE angle while clamping the
travel left a permanent ~60 deg twist at rest; the applied twist is travel.

### The excess belongs to the humerus (s76)

Every single-joint bound failed, each in its own way:

| form | measured failure |
|---|---|
| unbounded accumulation | a 360 deg roll took the angle -11 -> +349 and pinned it |
| store the clamped value | latched 165 deg off (above) |
| clamp the wrapped angle | snaps ~170 deg at the far side |

The controller is held by a real arm, so every orientation that arrives was made
by a valid pose; the roll past the forearm's range is a real rotation of a joint
the solve was not driving. A hand reaches nearly 360 deg of roll from ~175 deg of
forearm because the humerus rotates at the shoulder for the rest (internal
rotation with pronation, external with supination).

So the travel is split: the forearm takes up to `armTwistLimitDeg` (85), the
humerus the remainder up to `humerusTwistLimitDeg` (90), and `fore + hum ==
travel` by construction up to the combined limit. The humeral part rides both
segments either side of the elbow (a hinge holds no step - session 73 rule 8);
only the forearm carries the 0 -> 1 gradient to the wrist. The accumulator is
bounded at the combined limit instead of an arbitrary 170.

Clamping BEFORE the split made it meaningless: theta capped at neutral+85, the
humerus only ever saw the leftover 37.7 and the sum stalled at 122.7 while the
true angle ran on to 300. There is no output clamp ahead of the split now.

`humerusTwistLimitDeg` is in `hands.ini`, the F10 bones panel and has a getter;
0 turns the split off (the s75 forearm-only clamp) and A/Bs it.

### ARMDIAG - always on, 2 Hz per arm and role

One line per arm: twist raw/clamped/neutral/travel, the fore/hum split, swingDot
(approaching -1 = `quat_from_to` is near its arbitrary-axis branch, the 180 flip),
poleTilt (how far `elbowFollowWrist` swung the pole), and the pre-normalisation
lengths of both twist references (`fp` under 0.2 = the forearm's +Z is along its
own axis and the angle is noise). Deliberately NOT behind `probes_on()`: the run
before it came back with 504 ungated SHOULDER lines and nothing else, because the
rest needed a checkbox nobody ticked.

**Status: built and iterated against headset logs; the final split has not been
signed off in the headset.**

## Session 77 (2026-09-01) - THE HELD ARM WAS SOLVED THROUGH THE WRONG ACTOR

Recorded 2026-10-07 from the code and the 2026-09-07 log. Reported in the headset:
rolling the main hand's wrist far enough swivels the shoulder out of position.

### Two actors in one frame

`drive()` pushes the held cluster into component space through the actor as READ
at its top. The held arm then re-derived its actor from
`hands::last_actor_write()` - which `hands.cpp` stores only AFTER both arm solves
have run, so it returned the PREVIOUS frame's write. Hand and arm divided out two
different transforms, and the shoulder sits 40-70 UU from the actor origin, so
the residual showed up there as an orbit. The actor's rotation is the main hand's
wrist - exactly the reported trigger. s71b had found and fixed this identical
defect for the FREE hand; the held path was never brought along.

### The live read is the WORSE choice - measured with SHOULDERLAND

The first fix made the arm use the same live read as the cluster. SHOULDERLAND
(below) then measured it, held arm, player still, rolling the main wrist, 84
samples: the requested shoulder was bit-identical on every sample - the body-frame
anchor is perfect and never was the defect - while where it LANDED matched on 76
frames and was 8.75 / 20.0 / 21.0 / 24.6 / 27.5 / 31.4 / 32.3 UU away on the
other 8.

ACTORWATCH gave the cause: the engine changes the rotation we wrote by a
SUSTAINED pitch -23.9 yaw +31.6 roll -41.1 deg (four consecutive samples within
0.5 deg), and `late_write()` puts ours back for the draw. A live read returns the
engine's actor, not ours; converting through one and rendering through the other
puts that angle on the shoulder's lever. The control was in the same run - the
free arm, already handed the intended transform:

| | worst SHOULDERLAND gap |
|---|---|
| held arm, live read | 32.27 UU |
| free arm, intended write | 3.26 UU |

So `drive()` now takes `actorWriteLoc`, the location `hands.cpp` is ABOUT to
write, paired with `gp.rot` (which is the rotation it writes in mode 3). Null in
mode 2, where the actor stays engine-placed and the live read is the only
truthful source. **Never solve against a read of an actor the mod also writes.**

### SHOULDERLAND - the probe, and what it has said since

Carries last frame's pair (the world point asked for, the component point
written) and re-lifts the component point through THIS frame's actor; the gap is
the displacement the actor put on the shoulder between conversion and draw.
Always on, 2 Hz per arm and role, flagged above 5 UU. The comment in `solve_arm()`
writes down what each hypothesis would print before any run.

**OPEN.** The only log since the fix (2026-09-07, 26 s, not a deliberate wrist-roll
test) reads, per arm: held median 3.75 / p90 4.87 / max 20.55 UU, free median 3.59
/ p90 4.87 / max 20.57 UU. The held arm's worst case fell from 32.3 to 20.6 and the
two arms now agree, but neither is at the ~0 the fix predicts. The next run should
be the probe's own protocol: both hands still, roll the main wrist slowly.

## Session 81 (2026-10-08) - the arm on the Dishonored solver, and what the rig weights say

Offline, from the Havok reference skeleton and skin weights that `tools\bsmesh-export.ps1`
reads out of `0-Lighthouse` (docs/bioshock1/HAVOK_AND_PACKAGES.md). No game was launched.

- **The arm chain is Biped:** `Clavicle -> UpperArm (43.3 UU) -> Forearm (30.0 UU) -> Hand`.
  Every limb bone has +X along the limb. `ForeTwist` hangs off `UpperArm` at the elbow;
  `ForeTwist1` is its child, halfway down the forearm (15.0 UU). The runtime sleeve
  indices `{3,4,5,22,23}` / `{24,25,26,45,46}` are these bones in the same order: the
  engine's bone array is the Havok skeleton's order (47 bones, `R_grip` 43,
  `IKbindLhandDummy` 44, as measured live).
- **What carries skin** (summed weight per arm): `ForeTwist1` 371, `Hand` 306, `Forearm`
  238, `UpperArm` 188, **`Clavicle` 0, `ForeTwist` 0**. Whatever is written to the clavicle
  or the elbow helper is invisible. The forearm's shape is the blend of `Forearm` and
  `ForeTwist1`: that pair is where a twist gap pinches.
- **The Havok reference pose has the arms reaching forward** along -Z, with the spine
  along +X and the right arm on +Y (forward -Z, right +Y, up +X: Unreal's handedness).
- **New capture:** the settle bank now also keeps the reference wrist's ROTATION
  (`g_freeArmW0Q`), which the v2 solver measures the forearm roll against.

The solver, its integration and its validation are in `docs/bioshock1/ARM_IK.md`.

## 2026-10-21 - THE STRETCHED ARM, found: the arm solve's reference wrist (the 10:26 recording)

Replayed (`pose_capture.py --record ... --from 125 --render`), the shotgun's first reload frame after the
last pump shows it exactly: the left hand drawn on the gun, the left forearm swung down to the waist, the
wrist's skin stretched between them. The arm IK takes a REFERENCE arm from the evaluated pose - clavicle,
upper arm, forearm and wrist - and turns each segment from its reference to the solved one. Its sleeve bones
came from the game's reload clip (the arm reaching for the pouch) while its wrist came from the substituted
pose (the free hand kept on the gun), so the reference forearm ran a foot from the pouch to the gun and the
solve turned the drawn forearm by that bogus segment. Every change that kept the hand on the gun more
firmly made it worse. The reference wrist (and the reach measure) is now the game's own (`A0`), consistent
with the sleeves it came with; the solved arm still ends at the drawn wrist.

The Tommy Gun's held spare, the same day: attached to a hands bone it was also picked up by the effect
follow (fx_actor_follow), which rewrites every hand-bone attachment to the drawn palm each frame - 25-30 uu
off and swivelling. It is excluded, and the spare's relative pose is the engine's attachment model
(`bones::attach_relative`: component = evaluated bone + rotate(bone, rel)), written to the attachment's
fields. And it is a PhysicalReactiveActor (its defaults do not block players): as a NonPhysicalReactiveActor
held in the hand it stood under the player, and a jump launched him into the ceiling.
- **After the arm fix (12:00 run):** the reload slide of the front hand (a workaround for the stretch) and the
  "kept angle" through a reload both go. The kept angle held the two-handed turn of the moment the hold ended -
  the front hand already leaving - for the whole reload: the 12:02 capture's shotgun turned ~90 deg off a
  controller pointed straight ahead ("the wrist turn when empty", worse on an ammunition switch). With the free
  hand kept on the gun while the grip holds, a reload no longer ends the hold by itself; let go, the gun is the
  gun hand's. The Tommy Gun's spare in the hand takes the reload clip's own fingers at 0.30 s
  (`grip_tommy_drum.h`, the hold its placement already comes from), not the grip pose.

