# BS1 engine notes - Hands and viewmodel

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Viewmodel / AHands (M7 session 11, 2026-07-25)

**The first-person hands + weapon are ONE actor whose Location/Rotation the
engine copies from the camera every tick, and writing those fields from the
CalcView detour wins.** That is the whole M7 mechanism; there was no ordering
fight to lose.

- **Finding the actor**: heap scan for the fixed-RVA `AHands` vtable
  (**0xD8A28C**), the same technique as the `UShockUserSettings` lookup and now
  a shared helper (`patterns::scan_for_vtable_object`). In a loaded world the
  scan reports **3 vtable matches: exactly ONE live actor**, plus two false
  positives in a stack region whose fields are all `0xCCCCCCCC` (MSVC debug
  fill - they print as loc `-107374176.0` and rot `-858993460`). The
  plausibility filter that separates them is distance to the camera: the live
  viewmodel is always within arm's reach of the view, the debris is ~1.9e8 UU
  away. One instance confirms the user's description - a single mesh carrying
  both hands plus a short forearm stub, so the visible arm moves rigidly with
  the weapon (articulated arms are the post-v1 IK item).
- **The fields are the placement.** The live actor reads
  `+0x1D8` Location == camera location and `+0x1E4` Rotation == camera rotation,
  exactly, every frame (live: loc `(-6729.6 2188.7 2627.3)` / rot `(144 116 0)`
  against an identical camera heartbeat, distance to camera 0.0 UU).
- **Our write lands, flat-verified by screenshot.** Pushing the actor 60 UU
  along the view moved the visible pistol from the lower right into the centre
  and enlarged it; injected yaw of +30 deg swung the gun out of frame to the
  right and -30 deg swung it to the left. The engine places the viewmodel during
  its own tick and the CalcView detour runs afterwards, so the last write of the
  frame is ours - no placement hook was needed.
- **Firing is unaffected.** With the write active, four synthetic trigger pulls
  fired normally (ammo decremented, bullet decals landed where the M6 aim seam
  asked), no faults, no dumps. The transform and the animation state are
  independent.
- **Caveat worth knowing when tuning**: at LARGE displacements part of the mesh
  stretches - the forearm/sleeve geometry appears anchored near the view while
  the hand follows the actor, so a 60 UU push produces a visibly stretched arm.
  Realistic offsets (a few centimetres, which is what the tuning sliders cover)
  stay well inside the range where this is invisible.

**Session-11 evening addendum - the first in-headset run failed, and chasing it
rewrote much of the mechanism knowledge (each item live-proven):**

- **The engine's own placement, decompiled** (`Hands.UpdateLocation`, summary
  only): `NewRotation = PawnOwner.GetViewRotation(); offset = (widescreen ?
  PlayerViewOffsetWidescreen : PlayerViewOffset) >> NewRotation; offset.Z +=
  EyeHeight; SetLocation(Pawn.Location + offset + ViewLocationOffset());
  SetRotation(NewRotation)` - via the INDEXED natives (SetLocation = 267,
  SetRotation = 299), i.e. script-driven per tick. The AHands origin is the EYE
  ANCHOR, and the whole visible mesh hangs off it.
  In VR its view rotation carries the head's yaw but no pitch and no lean, so the hands stood in the world while the head looked around.
  The game's sleeves also end open at the elbow, which its own flat view never shows and a headset does.
  So a hand whose controller is off is drawn as a tracked one, from a resting pose low in front of the head (`resting_hand` in `frame_context.h`, 2026-12-28).
  Its shoulder hangs on the head too (`before_head`): on the body, the sleeve's open shoulder end came into view when the head looked down.
  While no controller is tracked the hand reload stands aside and the game plays its own.
  The headset's own menu takes the controllers away too, but there the world is held and the hands stand still: at the controllers' last poses (`HeldPose`), or at the last resting pose.
- **The eye->gun offset, measured live**: the equipped pistol's actor sits at
  ~(+49 fwd, +27 right, -20 down) UU from the camera, with its own slightly
  canted rotation. That is the LEVER ARM: rotating the AHands actor swings the
  visible gun on a ~1.2 m radius, which is exactly the "slight pivot that
  breaks everything" the headset test reported. (It also says the viewmodel is
  authored pushed-out and oversized - the flat-screen weapon-FOV trick - which
  is why the gun reads huge in VR.)
- **The weapon is its own actor ATTACHED to AHands, and the renderer draws
  attached actors from the attach matrix, IGNORING their Location/Rotation
  fields.** Full-frame-rate writes to the live pistol actor's transform moved
  nothing on screen. The attachment linkage: weapon `+0x450` = Base -> the
  AHands actor (adjacent to Owner at `+0x454`, the classic UE2 Owner/Base
  pair; another AHands backref sits at `+0xB0`). A detach experiment (null the
  Base) is the open path to a free-flying gun-only viewmodel.
- **Frustum culling kills the pivot-correction shortcut**: writing the AHands
  origin behind the camera (the placement that would put the mesh's GUN at the
  controller) makes the ENTIRE rig vanish - the engine culls by actor origin.
  Forward offset is therefore bounded by roughly the controller's distance
  from the face.
- **Actor-field corrections** (the session-11 morning "DrawScale +0x16C" claim
  was WRONG): `+0x16C` (default 0.0) is a hide/cull-style field - 0.5 AND 0.8
  both make the mesh vanish (the "0.8 shrank it" reading was a misread);
  `+0x168` (default 1.0, right after the mesh pointer at `+0x164`) looked like
  DrawScale but poking 0.5 changed nothing visible. A true DrawScale has NOT
  been located; gun-size control is open.
- **Harness gotcha: the lowered/equip pose.** After a save load, until the
  first trigger pull raises the weapon (`SwitchAndFire*`), the rig idles in a
  lowered pose with the pistol pulled in near the camera axis - which reads as
  a "giant centered gun" in screenshots and is easy to mistake for a bug. Pull
  the trigger twice before judging any viewmodel screenshot.

**Viewmodel inspection results (2026-07-25/26, camera-orbit + rig-spin tests).**
Method: pin the rig with `vrhands simpose` (fixed synthetic pose), then move the
CAMERA around it with the `offset` command. This works because the camera drive
publishes the pre-offset camera into the frame context, so the rig stays put in
the world while the camera flies - a free orbit rig for inspecting anything we
place. Findings:

- **The rig renders as a normal WORLD-SPACE object.** The camera orbits it and
  it holds still. It is not screen-pasted, so it can be inspected from any
  angle in principle - which means "cannot see the far side of the gun" is a
  reachability problem, not a rendering lock.
- **The geometry is COMPLETE on every side.** Spun through 0/90/180/270 the
  pistol shows a full right side, muzzle, cylinder, frame and a hand correctly
  wrapped on the grip. No deleted hidden faces, no hollow shell. Whatever
  viewmodel scheme we build, the art will hold up to close inspection.
- **Both arms are always present in the mesh** (two sleeves visible at every
  spin angle), even while only one is on screen.
- **BioShock 1 shows ONE hand at a time**: gun = right hand only, plasmid =
  left hand only, never both (own captures: Electro Bolt frames contain no gun
  at all). Dual-wield is a state-machine change, not a rendering one - and,
  usefully, it means a single matrix applied to the whole rig only ever has one
  visible arm to move.
- **Rigid roll is the visible failure mode**: rolling the rig 90 deg about the
  eye anchor throws BOTH forearms out horizontal. The gun and the hand gripping
  it stay correct RELATIVE to each other; everything from the wrist back breaks.
  Pivot choice is what governs how bad this looks.

**The load-bearing principle for the next approach - WHERE you write decides
whether attachments follow:**
- **Engine-side writes** (actor transform, bone matrices) are read by the
  engine itself, so attached objects and effects are recomputed from them and
  follow for free.
- **Render-side writes** (patching a world matrix in a constant buffer at draw
  time) are invisible to the engine, so anything drawn as a SEPARATE object -
  the plasmid's hand FX above all - stays behind at the old position.

This is the single biggest design input for M7's rebuild: prefer engine-side
(bone) writes for anything with attachments, and reserve render-side patching
for what has no engine-side handle (scale, projection).

## Skeleton / bone internals (M7-v2 session 12, 2026-07-26)

**The evaluated skeleton is directly writable, component-space, per-bone, and
the equipped weapon renders from it - all live-proven at the wall save.**
Derivation: native-table impl walks (capstone on the disk image; entry points
resolved exactly like the M6 aim natives) + one hexdump/poke session. All
constants in `patterns.h` under "M7-v2 skeleton internals".

**The native table has the full bone API** (`nativemap.py` scratchpad tool:
registration string -> 12-byte .data entry -> the `mov [entry+4], imm32`
static-init write). Kept from stock UE2: `AActor::execGetBoneCoords` 0x545090,
`execGetBoneLocation` 0x5414D0, `execGetBoneRotation` 0x541580,
`execAttachToBone` 0x541650, `execDetachFromBone` 0x541A20, `execSetBase`
0x545410, `execUpdateAttachmentLocations` 0x541A70, `execLinkMesh` 0x540C60.
Vengeance-specific: `execGetLow/HighBone{IndexFromName,NameFromIndex,Parent,
Descendants}` (dual LOW/HIGH skeleton sets - Havok Animation underneath:
hkaSkeleton/hkaSkeletonMapper RTTI present), `execSkeletonInstanceFreeze`
0x542AD0 / `Unfreeze` 0x542B00 / `IsFrozen` 0x542B30. REMOVED vs UT2004: no
SetBoneScale/SetBoneRotation/SetBoneDirection - direct array writes are the
only bone mechanism. Bonus: `execSetDrawScale` 0x5454B0 -> AActor::SetDrawScale
0x375830 (see DrawScale below).

**Object chain** (walks of exec impls; class names via MSVC RTTI):
- `actor +0x128` -> `USkeletalMeshInstance` (map at +0xE8 FName->script index
  via 0x1FA700, remap array at +0xF4 8-byte stride, validity object at +0x30).
- `instance +0x29C` -> `SharedSkeletonData` (vtable RVA 0xE1B8A8; the
  RefSkeleton equivalent; map at +0xAC = FName -> SkeletonInstance array index,
  lookup fn 0x5F6500).
- `actor +0x3FC` -> **`SkeletonInstance`** (vtable RVA 0xE19ACC, 0x9C bytes,
  factory 0x595750, ctor 0x595820): +0x04 actor backref, +0x08
  SharedSkeletonData, **+0x20 freeze flag** (int; Freeze native sets 1),
  **+0x48 bone array A ptr / +0x4C count** (by-index reads via virtual +0xB8;
  what the renderer + the weapon attachment consume - proven by poke), **+0x54
  array B ptr / +0x58 count** (the lazily-filled by-NAME path, virtual +0xBC;
  all zeros until someone asks by name), +0x80/+0x84 per-array
  time-of-last-evaluate floats (freeze only holds once > epsilon), **+0x88
  evaluate-if-dirty flag** (byte; gate virtual +0xA0, real evaluator virtual
  +0x9C), refresher for array B 0x598970 (thread-checked against the game/
  render tid globals 0x13784E0/0x13784E4).
- `actor +0x164` is NOT the UMesh - it is a wrapper synced from the instance
  (helper 0x371EF0: creates via 0x700500, links wrapper+0x44=instance,
  +0x48=actor).

**Bone format: Havok hkQsTransform, 48 bytes** - pos float3 + w (engine-owned
junk/aux - one live bone held 35.02 there; DO NOT write it), quat xyzw, scale
float3 + w. COMPONENT space (actor-local): the AHands rig live-dumped as a
coherent skeleton around the eye-anchor origin. Live pokes (freeze on):
- bone pos +30 UU on the wrist -> the hand mesh moved the same frame and the
  pose HELD (freeze blocks re-evaluation); fingers did NOT follow (per-bone
  independence - component space, no child recompute).
- bone pos +30 UU on the weapon-attach helper -> **THE ENTIRE GUN rendered at
  the new spot, undistorted** - the attached weapon's render transform is
  derived from this array. The engine-side lever M7-v2 needed.

**The AHands rig (47 bones, indices measured at the wall save, pistol raised):**
right hand cluster is CONTIGUOUS 27-44 (27 wrist, 28-30 thumb, 31-42 finger
chains, **43 weapon-attach helper** - same quat as the wrist, the gun rides it -
44 muzzle-ish tip at x=+71). Right sleeve: 24 clavicle, 25 upperarm, 26 elbow,
45/46 forearm twist helpers. The lowered LEFT arm occupies 4-23 (wrist/finger
split still to be measured with a plasmid equipped). Bones 0-2 near origin
(root/head), 3 left-of-center.

**Attachments** (AActor::AttachToBone 0x379EF0): stores the bone FName ON the
attached actor at **+0xF0/+0xF4**, then calls the attached actor's `SetBase`
(vtable +0x1A0, args newBase + floor vec3{0,0,1} + bool) and notifies the
instance (0x3FA1E0). Script side (`Hands.uc` summaries): the weapon attach is
EQUIP-TIME ONLY - `OnEquippingStarted(holdable)` -> `AttachToBone(holdable,
holdable.AttachBone)` (AttachBone = per-weapon name property); the per-tick
path (`UpdateHandValues`) only runs UpdateLocation + hand-bob parameters, so
nothing re-asserts attachment against a per-frame bone write.

**DrawScale, finally**: float at **actor +0x2AC**, written by
AActor::SetDrawScale (0x375830) together with a dirty protocol - `[actor+0xD0]
|= 0x10`, `[actor+0x3F4]++` (the render-revision counter that
execUpdateRenderRevision 0x37A370 bumps), `[actor+0x3E4] = 0` - plus
level-hash re-registration when actor flag +0x304 bit 0 is set. The session-11
"+0x168/+0x16C" probes were the wrong fields, and a raw field poke without the
revision bump is invisible anyway. Untested live so far: the AHands actor read
0.0 there.

**Write protocol used by the bone drive** (`bones.cpp`): write from the
CalcView detour (after the engine tick), then CLEAR the dirty flag so a
render-side evaluate-if-dirty cannot rebuild the pose the same frame; detect
engine re-evaluation by comparing the anchor bone against the last write
(changed = fresh engine pose -> recapture the reference); on disable set dirty
so the engine restores itself. Freeze (+0x20) is kept as a diagnostic lever,
not used by the drive - it also stops the rig's own animations, and whether it
starves the anim notifies that drive firing is UNTESTED.

## Session 67 - the viewmodel drive ARCHITECTURE, and the Hands state machine

### The desync was never an offset

The BS1 viewmodel tracked the controller but swung on an oval as the wrist
rolled: zero error at 0 deg, worst at 180, closed again at 360. Two sessions of
offset, pose and trim tuning never touched it, and every stage measured clean -
because the fault was structural.

**The two mods drive the rig in opposite directions.** BRVR moves the ACTOR and
leaves the skeleton alone: the hand cluster is replayed verbatim (frozen), bone
43 takes position but not rotation, and the actor transform carries the whole
assembly to the controller, so the rig's internal pose is always exactly as
authored. Named by BRVR's own log rather than by reasoning:

```
>>> WEAPONHAND: freezing the RIGHT cluster, bones 27-44.
>>> WEAPONHAND: pose settled after 359 ms (rig went still) -- freezing from here.
>>> B43: attach rotation drift 1.29 deg (cluster frozen; this bone is still the engine's)
```

This tree did the inverse - actor left where `Hands.UpdateLocation` pins it (on
the camera, every frame), cluster 27-44 retargeted inside it, bone 43 included,
about a reference that is itself a snapshot of an animated pose. Source: BRVR
`Camera/CameraHook.cpp` `DriveHands` and `Hands/ArmHide.cpp`.

`vrhands mode brvr` (mode 3) is that architecture and is now the shipped
default: position from the GRIP pose, rotation from the AIM pose, grip offset
SUBTRACTED along the model axes, cluster frozen, bone 43 position-only.

### The grip offset IS the pivot - and that is why tuning it could never work

A body point renders at `gp.loc + R(theta) * (G - gripOffset)`, so the offset
decides which mesh point stays still. Using it to correct the gun's HEIGHT
displaces the pivot by the same amount, which becomes an orbit the moment the
wrist rotates. Measured this session: a 15 cm height correction bought an 8 inch
orbit (tester: +4 in at 0 deg, -12 in at 180 - midpoint -4, amplitude 8).

So placement was split onto its own knob, applied in the VIEW frame after the
model transform, where it cannot create a lever. **Two knobs, two jobs: grip =
where it pivots, view = where it sits.** Anyone tempted to fix a height problem
with the grip offset should read this paragraph first.

### The idle animation is a WEIGHTED RANDOM draw

`Holdable.uc`:

```uc
var config travel array<name>  IdlingHandsAnim;
var config travel array<float> IdlingHandsAnimWeight;
```

`GetIdlingHandsAnim()` returns a weighted-random entry. `Hands.uc`'s
`WeaponIdling` loops it, and skips the loop entirely when the name is `'None'`.
Every return to idle can therefore settle the rig somewhere different - which is
the "crosshair moves randomly between shots" report, and the randomness is the
game's rather than the mod's. BRVR's `IdleAnimMode=1` exists for exactly this;
its own config echo reads "(all entries -> entry[0], kills the wrench slap)".

Neighbouring `config travel` properties on `Holdable`, all settable by name
through the engine SET seam (no offsets needed, so they survive Epic and GOG):
`EquippingHandsAnim` (the cycle on equip), `AdditiveHandBobAnim`,
`UnEquippingHandsAnim`, `IdlingAnim`, `AttachBone`.

### Every plasmid has its own idle FIDGET, and that is what a late capture samples

`Hands.uc`'s `AbilityIdling` (:1556) starts the idle animation through
`PlayAnimationOnChannelInstantEaseIn(0, CurrentAbility.GetIdlingAnim(), 4)`, and
`Ability::GetIdlingAnim()` draws a WEIGHTED RANDOM entry from
`IdlingAnimationName[]` - the same shape as `Holdable::GetIdlingHandsAnim()` for
weapons. What each ability declares differs:

| ability | `IdlingAnimationName` | source |
|---|---|---|
| `ElectricBoltAbility` | `ElectrokineticBolt_Fidget` (100), `..._Accent_A` (10) | its own defaults |
| **`TelekinesisAbility`** | **none - inherits `Generic_Fidget`** | `Ability.uc:165` |
| (no EVE) | `NoEve_Fidget` via `AbilityGenericIdling` (:1606, ease rate 8) | `Hands.uc:1834` |

**Consequence for the viewmodel drive.** Any reference capture that samples the
rig AFTER `Idling` begins is sampling a frame of that fidget, and each plasmid's
fidget puts the hand somewhere different. A fixed post-equip window therefore
lands correctly for one plasmid and wrongly for another with nothing configurable
between them - measured 2026-08-27 as `Tele -> Weapon -> Tele` reliably wrong while
`Electro -> Weapon -> Electro` was reliably fine.

**The equip-END pose is the `Idling` EDGE**, the last frame before any fidget.
Capture there and stop adopting; sampling later samples deeper into the fidget.
Continuing to adopt through that window is also, exactly, what plays "one cycle of
the idle animation" into the rig on every equip - one mechanism, both defects.

A plasmid rig also never goes STILL: the fidget animates it continuously. Measured
2156 ms to reach 1.24 deg against a +-1.2 deg idle envelope, so any "wait for the
pose to settle" test crosses its threshold at random. Do not build one.

### Hands state machine - DERIVED, not hardcoded

`ShockGame.Hands` is a UnrealScript state machine; gameplay code keys off
`GetHands().GetStateName()`. UE2 keeps the current state in the object's
`FStateFrame`, and the offsets differ per build.

`hands_state.cpp` derives both by sweeping candidate pointers off the Hands
actor and accepting only the pair whose `UState` name resolves, through GNames,
to a state `Hands.uc` actually declares. A wrong offset cannot pass that test,
so no number is carried between builds or storefronts. Uses the UObject layout
already recorded here: name index `+0x28`, class `+0x30`.

The states, from `Hands.uc`: `HandsOffscreen` (auto), `WeaponEquipping`,
`WeaponIdling`, `WeaponFiring`, `PostWeaponFiring`, `WeaponReloading`,
`ProceduralWeaponReloading`, `WeaponUnEquipping`, the zoom quartet, the ability
equivalents, `InjectingEve`, `UsingGathererTool`, `ExorcisingGatherer`,
`PlayingScriptedHandAnimation`.

**2026-10-14 - how a reload plays (the corpus: `Hands.uc`, `Weapon.uc`, `PlayerWeapon.uc`).**
`ReloadWeapon()` is `ExecuteStateTransition('ReloadWeapon')`. `WeaponReloading` (Hands.uc:1242)
calls `PlayerWeapon.PlayReloadingAnimations()` and then `FinishAnimation` on BOTH the hands'
and the weapon's handle before it transitions, so **unlike `WeaponFiring` it lasts the whole
clip** - the state is a sound gate for the reload's start and end. `PlayReloadingAnimations`
goes through `PlayWeaponAnimations(handsAnim, weaponAnim, holderAnim, altFireAttachmentAnim,
strictlySuperiorAttachmentAnim, rate, , easeIn)`: one clip on the Hands actor (channel 0), its
partner on the weapon actor's own skeleton (the magazine, the drum, the bolt) and one on the
third-person holder; each picked per reload rate (`GetAnimationForRate`, the reload upgrades),
empty vs not-empty. **Three-part reloads** (`ShouldUseThreePartReloading`, the shell-fed guns)
play start, a loop per round, then finish INSIDE the one `PlayReloadingAnimations` call, so the
Hands state stays `WeaponReloading` from the first shell to the last: one hand-back, no gap.
`ProceduralWeaponReloading` (:1269) is the same reload entered with the weapon hidden (it unhides
it and plays with ease-in 0). The hand bob is a separate ADDITIVE clip on channel 2
(`kHandBobAnimationChannel`, Hands.uc:314), weighted by the pawn's speed, so it rides on top of a
reload. The clips are authored in the camera's frame: both hands and the gun move together in
front of the face, which is why the reload is played at the gun in VR (handback.h).

**Session 68 - where the states EXIT, which is the part the policy got wrong.**
`WeaponFiring` (Hands.uc:1184) runs `PlayWeaponFiringAnimations()` and then
`TransitionToNextStateInSequence()`; `PostWeaponFiring` (:1210) is a single
`PostFired()` call and another transition. Neither waits for the gun to come back
down, so **the state leaves the adopt mask at the TOP of the recoil, not at its
end.** s67's policy merely ceased adopting there, which left the reference at the
apex and froze the pistol until a weapon switch - and `Firing -> Reloading` is the
same exit, which is why the ammo-out freeze and the shotgun's first reload had the
same shape.

`WeaponIdling` (:1147) is the counterpart and the only state that means "the
animation is over": it re-reads the active holdable, plays the idling anim and
LOOPS (`goto J0xBE`), redrawing `GetIdlingHandsAnim()` each time round - which is
the weighted-random draw recorded above, and why the loop's pose cannot be trusted
as a reference more than once.

s68 uses both facts: capture ONE canonical rest during `WeaponIdling` per holdable
and ease back to it when an adopted state exits. Design rationale in
`ARCHITECTURE.md`, decision log 2026-08-27.

**Session 68c - `Idling` is where the idle animation STARTS.** Both `WeaponIdling`
(:1147) and `AbilityIdling` (:1556) begin the idle through an EASE-IN
(`PlayAnimationOnChannelFlatEaseIn` / `...InstantEaseIn`), so on the first `Idling`
frame the rig is still blending out of the equip pose. Anything captured there is
a partial blend. The ease RATE differs per path - `AbilityIdling` at 4,
`AbilityGenericIdling` at 8 - so a fixed capture instant lands correctly for one
plasmid and wrong for another with nothing configurable between them. Capture when
the pose STOPS MOVING, not on the state edge.

### ROLLCHECK's "drift" is not an angle while an animation is blending

`ROLLCHECK` reports `2*acos(|w|)` of the delta between our write and what is
there now, plus the delta's imaginary parts. During a plasmid animation it reads:

```
drifted 16.64 deg (local x +0.00 y +0.00 z -0.00)
```

**Those cannot both be true of a unit quaternion.** With x=y=z=0 a unit quat has
w=+-1 and the angle is zero. w = cos(8.32 deg) = 0.9895 with zero imaginary parts
means the delta is not unit - the rotation is UNCHANGED and only the MAGNITUDE
differs, by about 1%.

That is `PlayAnimationOnChannelInstantEaseIn` leaving a non-normalised blend
quaternion in the bank while it eases, which is ordinary for an nlerp. **The
engine is not overwriting our bone write during an animation.** Read the
imaginary parts before believing the angle; a large `drifted` with a zero
component split is a denormalisation, not a fight.

Recorded because it was read as a fight twice and produced a fix for a
non-problem - and then, worse, because the same fact was known and NOT applied
one commit later.

**Anything that consumes a bone quat must normalise it.** `conj()` is only the
inverse of a UNIT quaternion; for a non-unit one the inverse is `conj(q)/|q|^2`.
Build a correction out of `conj()` on a mid-blend quat and it comes out non-unit,
after which `qts_rotate()` scales every offset it touches by `|q|^2` and
`quat_mul()` compounds the error into every bone downstream. The rig is skinned
on the assumption these are rotations, so the visible result is stretched
geometry - spikes shooting out of the hand - rather than anything that reads as a
wrong angle. Normalise the correction, and normalise the per-bone product.

**And that rule binds the INSTRUMENTS, not just the drive path.** The drive path
was normalised in `825ced6`; the two always-on probes that read the same bank
were not, and were still lying afterwards:

- `quat_angle_deg()` took a raw dot product of two bank quats. That dot is
  `|a||b|cos(theta/2)`, so it errs in both directions: magnitudes above 1 inflate
  it, the `dot > 1` clamp fires, and it reports **0 deg while the bones genuinely
  differ**; magnitudes below 1 deflate it and it **invents an angle** out of a
  pure magnitude difference. The second case is the `ROLLCHECK` lie in another
  form.
- `ROLLCHECK` itself built `d = conj(qLastWritten) * cur` and read `d[3]` as
  `cos(theta/2)` without normalising `d` - which is precisely how it produced
  `drifted 16.64 deg (local x +0.00 y +0.00 z -0.00)`. Both readings cannot be
  true of a rotation, and the rotation was in fact unchanged.

The `quat_angle_deg()` case is the sharper one, because the `ANIMPIN` telemetry
**gates** on its result (`angOff > 2.0`): a lying angle decides whether the line
prints at all, and an instrument that chooses its own visibility cannot be
checked against its own silence. A test whose only readout is a gated log line is
worth nothing until the gate is trustworthy.

**The general lesson: when a fix establishes an invariant, grep for every
consumer of the thing the invariant is about - the diagnostics included.** The
probes are what the next session reasons from, so a lying probe outlives the bug
it was pointed at.

## Session 71: the free hand retargets where the held hand replays

Source: BRVR's `DriveFreeHand` (CameraHook.cpp:2537) -> `ArmHide_DriveFreeHand`
(ArmHide.cpp:1565) -> `WriteCluster`. Cited here because BS1 had no off-hand
concept at all; the other cluster was collapsed to zero scale and parked 5000
units below the actor.

**One WriteCluster, two shapes, and the difference is the whole design.**

| | held hand | free hand |
|---|---|---|
| cluster | replayed VERBATIM (fed its own wrist, so the delta is identity) | RETARGETED to a controller-derived target |
| carried by | the ACTOR | nothing - the actor is already carrying the held hand |

So the free hand's bones are written as `inv(R_actor) * (worldTarget -
actorLoc)`, which divides the actor out exactly.

**That cancellation makes the free hand a far better INSTRUMENT than the held
hand.** The held hand goes wherever the actor points and therefore cannot reveal
an actor error - any mismatch just moves the whole rig, which reads as vague
desync. The free hand is computed against a SPECIFIC actor, so a mismatch shows
as an orbit about the actor position, with a magnitude of `|worldTarget -
actorLoc| x mismatch`: at arm's length (50-100 UU) even 10 deg is 10-17 UU of
visible swing. Rotation stays correct while position swings, because orientation
is written per bone and lands, while position is what gets rotated.

Two details from BRVR worth keeping:

- **Grip pose, not aim.** *"The aim pose is where a weapon would shoot; on most controllers it is tilted tens of degrees off the hand. A bare hand wants the pose that describes the hand."*
- **The actor transform is PASSED IN, never read.** `DriveFreeHand` takes `want` and `wx/wy/wz` as arguments, and its call site says why it runs last: *"Deliberately LAST, because it consumes `want` and wx/wy/wz - the actor rotation and location this function has just decided."*

**The free hand needs its OWN authored reference bank.** `g_ref` is refreshed
wholesale from the live bone array whenever the held hand adopts - and by then
that array contains what we wrote to the free hand on the previous frame.
Retargeting against it is retargeting against our own output. BRVR states the
same rule for its grab point: *"latch it only on frames the ENGINE owns the
cluster... CaptureClusterRef early-outs while driven and hands back OUR pose."*
This is the same feedback loop that made the s70h graded arm blend a silent
no-op, and it fails quietly rather than erroring.

**Falsified here, do not re-try:** using this frame's intended actor transform in
place of `last_actor_write()`'s frame-old one does NOT fix the free-hand orbit
(`2cdab5e`; symptom bit-identical afterwards). Note also that `last_actor_write()`
is the RIGHT answer for the arm solve (s70q) and the WRONG one for the free hand -
same accessor, opposite requirement, so "use the intended transform" is not a
general rule.

## Session 70: BRVR's viewmodel chain, traced end to end

Source: the BRVR mirror - `Hands/HandsProbe.cpp`, `Hands/ArmHide.cpp`,
`Camera/CameraHook.cpp`, `Core/Config.{h,cpp}`. Every number below is BRVR's own.

### The chain

**Offsets are ONE LIVE SET, swapped on switch.** `handsGrip[3]`, `handsRot[3]`
and `cursorRot[3]` are the live values and the drive path reads nothing else.
`UpdateWeaponGrip` saves the live set back to whichever table the outgoing item
came from and loads the incoming one - `gripBySlot[9]` for weapons (slot 8 = any
ability), `plasmidGrip[12]` for plasmids, indexed by `ResolvePlasmidId`. There is
no per-hand split; which controller drives is a separate decision,
`AbilityMode() ? HAND_LEFT : HAND_RIGHT`.

**The ACTOR carries everything.** `handsRot` composes onto the controller's aim
quat for the actor rotation; `handsGrip` is subtracted along the actor's own
forward/right/up basis for its location. The skeleton is never posed by offsets.
`WriteCluster` is fed the reference's OWN wrist, so the delta collapses to
identity and the cluster replays verbatim.

**Animation is a size threshold plus a hold window, and nothing else.**
`CaptureClusterRef`, when already driving: exact `memcmp` of the live cluster
against what we last wrote (bit-identical = our own pose, nothing happened);
otherwise measure the wrist's rotation delta; `deg >= HandAnimMinDeg (5)` stamps
`lastBig`; `playing = (now - lastBig) < HandAnimHoldMs (1200)`; while playing,
adopt the whole live cluster as the new reference.

**The hold window IS the settle mechanism.** Adoption keeps tracking for 1.2 s
past the animation's last big frame, so the reference lands on the SETTLED pose
by construction. Idle breathing (1-5 deg) never clears 5 deg, so idle is rejected
BY SIZE - no state machine is involved anywhere.

**Equip: release, wait for stillness, re-capture.** On a pose-key change BRVR
releases the cluster, lets the equip play, and captures once the rig settles:

| Guard | BRVR value | What it answers |
|---|---|---|
| `WeaponKeyDebounceMs` | 150 ms | The engine parks `CurrentHoldable` at NULL for a frame during fire/pump. MEASURED: the raw key fired **11 times in a 3-minute session with 2 real switches** |
| `kSettleStillUnits` | 0.05 UU/frame | Stillness is measured on the wrist's POSITION, not any angle |
| `kSettleStillMs` | 150 ms | How long that stillness must hold |
| `kSettleMinMs` | 350 ms | A FLOOR - many draw animations pause part-way, and quiet inside a pause is not the end |
| `WeaponSwitchSettleMs` | 600 ms | A CEILING, not a duration |

### A LOOPING IDLE NEVER GOES STILL - and the mean is the answer

BRVR: *"there is no single authored pose to latch and 'the last frame before we
take the cluster' is an arbitrary phase of the loop... accumulate while settling
and, if the rig never stills, latch the MEAN - the centre of the loop rather than
a point on its circumference."*

**s68 measured the identical fact** on a plasmid rig - 2156 ms to reach 1.24 deg
against a +-1.2 deg idle envelope - and concluded *"a stillness test cannot work
here"*, then abandoned the approach after nine builds. BRVR reached the same
observation and answered it with the mean instead of abandoning it. That fallback
is the piece all nine attempts were missing.

### Where this tree had diverged

1. **The per-state animation mask was the root of s67-s69.** It adopted only
   `Firing`/`PostFiring`; `Hands.uc` leaves `WeaponFiring` at the TOP of the
   recoil, so adoption was cut at the apex and the reference stuck there. The
   canonical rest, its eased restore, the anchor pin and the quaternion
   normalisation for that pin were all built to undo that one substitution. The
   threshold+hold mechanism it overrode was already present in this file.

2. **The freeze was anchored on bone 43, the WEAPON ATTACH.** BRVR's cluster spec
   is `{27, 44, wrist 27}` and it anchors on the wrist; 43 is precisely the one
   bone it leaves the engine still animating (*"cluster frozen; this bone is
   still the engine's"*, 1-5 deg idle drift, peaks of 41-135). Anchoring a frozen
   cluster on a moving bone writes every other bone relative to a moving point.
   The left cluster here already anchored on its wrist (6); s68 recorded the
   asymmetry as "not a defect".

   **The anchor is also the point the cluster is SCALED about** (`g_scale` =
   0.80), so moving it from 43 to 27 shifts the whole hand by `0.2 x (p43 -
   p27)`. The per-weapon placement offsets were tuned against the old anchor
   and will need a re-tune. Judge the anchor A/B on whether the hand STAYS
   PUT through an animation, not on where it sits.

3. **The adoption probe sampled bone 43 too**, so "has the pose changed?" was
   asked of a bone that moves on its own. This is what made s67 raise the adopt
   threshold from BRVR's 5 deg to 25 - the shotgun's idle "crossing 5" was bone
   43's own drift, not the hand. 25 deg is above some weapons' entire per-shot
   wrist movement, which is BRVR's recorded Tommy-gun failure and was reported
   here as well.

4. **No key debounce at all** - the `(holdable, ability)` pair was compared raw
   every frame.

### One deliberate deviation from BRVR

The crosshair is GLOBAL here, by the tester's direction. BRVR keys `cursorRot`
per slot AND per plasmid; s67 tried global in this tree and recorded that it does
not serve every gun. It is global **per hand**, because the seeded table puts the
weapons at 0.83/-9.20 and the plasmid at -11.00/37.00 - 46 deg of yaw apart,
which is two model frames rather than two opinions about one number.

### Open question the first headset run must answer

The settle block runs only when the engine RE-EVALUATED the bone array, and s68
measured that at roughly 1 frame in 19. A 600 ms ceiling may therefore hold only
a handful of samples, and BRVR's millisecond constants may not transfer. The
settle log prints the sample count for exactly this reason; if it reads 2 or 3,
the ceiling wants raising (F10, no rebuild).

### An adopted animation moves the anchor, and in FREEZE-ONLY that moves the hand

Mode 3 (BRVR's shape) sets `freeze_only`, which writes the cluster AS the
reference pose - `p[i] = pa + (g_ref[i].p - pa) * s`, with `pa = g_ref[anchor].p` -
and lets the ACTOR carry it to the controller.

That holds while the reference is frozen. Once an animation is ADOPTED, `g_ref`
tracks it, so `pa` moves and the entire cluster moves with it - while the actor
placement, computed from the target, knows nothing about it. **The hand walks off
the controller for the length of the animation**, which is what the plasmid firing
screenshots show, and why `animOn=0` made Telekinesis sit still: no adoption, no
drift.

The fix is a rigid transform of the cluster back onto the captured rest anchor -
**both position AND rotation**. `qFix = q_rest[anchor] * conj(q_ref[anchor])`
applied to every bone's quat, and to every bone's offset from the anchor, with the
anchor translated onto `g_rest[anchor].p`.

Position alone is only half of it, and the half it leaves out is the one that
shows. The actor's ROTATION is set from the controller on the assumption that the
anchor still carries its captured orientation; when the animation turns the
anchor, the whole hand turns with it and points somewhere else - reported as "the
position stays put now but the direction of it is still incorrect even though it
hits the same spot". The aim ray is computed separately, which is exactly why the
shot still lands correctly while the model points wrong: **a hand that aims wrong
while the bullet goes right is a viewmodel-frame problem, never an aim one.**

What survives the pin is everything INSIDE the cluster - finger curl, splay, the
shape of the animation. What is removed is the anchor's own motion, which is the
only part the actor cannot absorb.

This is a consequence of BRVR's architecture rather than a porting error - "the
actor carries the assembly" only holds if the assembly's anchor stays put.

### The engine's tick overwrites a bone write, but only while it is ANIMATING

`ROLLCHECK` measures whether our bone write survives to the next frame. The two
regimes are far apart, measured 2026-08-27 on an Electro Bolt:

```
idle    our bone write drifted  0.27 deg   engineEval=0   (write held)
firing  our bone write drifted 15.73 deg   engineEval=0   <-- OUR WRITE IS BEING CHANGED
firing  our bone write drifted 15.16 deg   engineEval=1   (local x -5.36 y -2.40 z +10.17)
```

At idle the engine barely re-evaluates the hands bone array (see the ~5%-of-frames
note above) so our write simply stands. **The moment an animation is adopted the
engine evaluates every frame, its tick lands AFTER ours, and it wins.** The
rendered pose is then the animation's, so a rig pinned to the controller walks off
it for the length of the animation - visible as the plasmid hand translating away
from the controller while firing.

This is BRVR's S59/S60 finding in a second place: BRVR measured the tick resetting
the hands ROTATOR and fixed it by writing again later in the frame, past the tick.
The same is required of the BONE cluster.

`hands::late_write()` (called from scenedraw's build detour, game thread, after
CalcView) is where that second write lives. **It must replay the cluster in mode 3
as well as mode 2.** Mode 3 is "BRVR shape, both halves" - it writes the ACTOR to
carry the rig and the CLUSTER to keep the rig rigid beneath it - so it needs the
bone replay exactly as mode 2 does. It only replayed the actor rotator until s69d,
which is why any adopted animation on the left hand walked off the controller.

Weapons hid it because their anchor is the weapon-attach bone (43), which the
engine's attachment path re-derives anyway.

### The left cluster's anchor is already correct

Bone names, dumped live: `6 = Bip01_L_Hand`, then `7-21` are nothing but finger
joints (`kBone_L_Thumb/Index/Middle/Ring/Pinky`, three each). Bone 6 IS the palm,
so `kBoneLWrist` is the right anchor and there is no better bone to move it to.
The right cluster's anchor at 43 is a different kind of thing - the point a WEAPON
hangs from - and the asymmetry between the two is not a defect. Ruled out
2026-08-27 as a cause of the plasmid animation walk; the cause was the late write
above.

### Plasmids need their OWN numbers - one shared set cannot work

Upgrade tiers are separate engine classes, so the ability class name has to be
folded before it can key anything: `ElectricBoltAbility`, `ElectricBoltTwoAbility`,
`ElectricBoltThreeAbility`, `ElectricBoltZeroAbility` are one plasmid, as are
`TelekinesisAbility` / `TelekinesisTwoAbility`. Strip the trailing `Ability` and
then a trailing `Zero`/`Two`/`Three` and eleven plasmids remain, which is what the
game ships.

**They are not interchangeable.** BRVR's shipped config, with `PerPlasmidTuning=1`,
carries rotations that differ by tens of degrees between them:

```
PlasmidGrip0=45.50,-14.90,-12.30   PlasmidRot0=-111.00,-64.00,22.00
PlasmidGrip1=49.50,-12.90,-12.30   PlasmidRot1=-35.00,-20.00,22.00
PlasmidGrip2=45.50,-10.90,-6.30    PlasmidRot2=-111.00,-16.00,22.00
```

The authored poses genuinely differ, so **no single grip/rotation serves two
plasmids** and no reference-capture instant can be found that makes one set work
for both. Nine attempts in session 68 searched for that instant; the search was
unsound, not merely unlucky. Per-plasmid values absorb the difference, which is
why BRVR never had the defect.

Per-plasmid values also require a **per-plasmid reference capture**: the identity
must be the pair `(CurrentHoldable, CurrentAbility)`, or the offsets sit on
whichever pose was captured last.

Identity resolves through the ordinary UObject path - `object_class_name()` on the
`CurrentAbility` INSTANCE - so no pawn scan and no new offsets are needed. (BRVR
does scan the pawn for `AvailableAbilities` and match `ActiveAbility` into it for
an index; that is its route, not a requirement.)

### Hands.CurrentAbility is where plasmids live - `+0x454`

`Hands.uc` declares them in separate slots:

```
var private travel ShockPawn PawnOwner;       // +0x450  kHandsBaseOffset
var private transient Ability CurrentAbility; // +0x454  kHandsCurrentAbilityOffset
var private transient Ability OldAbility;     // +0x458
var private Holdable CurrentHoldable;         // +0x45C  kHandsCurrentHoldableOffset
```

**`CurrentHoldable` is NULL while a plasmid is equipped** - the plasmid is in
`CurrentAbility`. Confirmed in the log: every plasmid switch prints bones'
`wscale rigid: released (holdable gone)`, whose test is literally `!hold`.

Consequences for anything keying off "what is in your hands":

- A plasmid looks like EMPTY HANDS to `CurrentHoldable` alone. That is what left
  the last weapon's whole profile applied - trims, placement, and the animation
  gate - while a plasmid was up.
- Every plasmid looks like EVERY OTHER plasmid, because they are all null there.
  Switching plasmid A for plasmid B is invisible, so B inherits A's captured
  reference pose and renders at A's position with no setting able to touch it.
- **Identity is the PAIR** `(CurrentHoldable, CurrentAbility)`. Watch both.

The offset was already derived and documented here (bracketed by `kHandsBaseOffset`
and `kHandsCurrentHoldableOffset`, four consecutive pointer fields with ours at
each end) and used only by `hands::armed()` for a cosmetic crosshair gate. The
viewmodel drive had never read it.

### Falsified this session, with the measurement that killed each

| Theory | Killed by |
|---|---|
| Aim-vs-grip pose choice for the model | headset A/B: no change. The aim pose is also a deliberate s11 fix so barrel, laser and bullet are one ray |
| Bone 43's rotation applied twice | writing position-only stops the gun rotating ENTIRELY. BRVR gets away with it only because its ACTOR carries the rotation |
| A rigid lever arm | three-axis offset tuning across two sessions never nulled it, and the required value changed between sessions |
| The game erasing our roll | BRVR measured 5-102 deg on its ACTOR rotator (its S59) and fixed it from Present (S60); this tree's BONE write holds to 0.13 deg drift, measured by `ROLLCHECK` |
| The foreground lens match not reaching the renderer | `FOVPROBE`: field holds 117.46 and the engine does not restamp it. The first write is 83.6 only because the backbuffer dims are not known yet - a real, minor, self-correcting bug |

`[hud] fov watch` reporting `1 lens(es)` / `FG tanH=0.000000` every run is a
BLIND INSTRUMENT, not evidence that the foreground pass is missing. It cost a
hypothesis; do not read it as a finding.

## Session 61 (2026-08-14) - viewmodel scale SOLVED: the untested cell + the weapon's own skeleton

**BS1 now has working hand AND weapon scale sliders. Two lanes, both flat-proven
in the simulator with A-B-A round trips; no new engine offsets were needed.**

### 1. The s16 "chain scale is fatal" verdict was CONFOUNDED - the working cluster lever

The s16 dead-end test (part 2 above) scaled bones 27-42 and still WROTE bone
43's `.s` at its authored value. BS2's later live bisection (its ENGINE_NOTES
"the inverse-scaled ammo canister") localised the identical blowup to the
attach pivot's own scale CHANNEL being inverse-decomposed by the attachment
math - and BS1 never tested "scale the chain, never touch the pivot's channel".
That cell is the lever:

- **Recipe (bones.cpp drive loop): anchor-relative translations scale by s for
  EVERY cluster bone** (attach 43 + muzzle 44 MOVE with the shrunk hand; the
  right anchor IS bone 43, so the hand scales about the grip), **and the
  hkQsTransform `.s` channel is written only for bones 27-42 (right) / 6-21
  (left), NEVER for 43/44** - their channel stays engine-owned in every mode.
- **Flat proof (sim, vrstereo on, drive on, pistol equipped)**: at
  `vrhands scale r 0.5` the hand halves and the ATTACHED PISTOL IS UNCHANGED
  (img-diff strong cells localised to the hand region; weapon silhouette
  intact, zoomed crop crisp). Monotonic the other way at 2.0 (giant hand,
  authored pistol). Left cluster (plasmid hand) same result.
- **Anchor pinned**: `vrhands status` last write loc identical to 0.00 UU
  across 1.0/0.5/1.0 - scale is about the anchor, aim/laser untouched (the
  muzzle ray normalises bones 43-44, whose relative direction survives
  uniform position scaling).
- **A-B-A exact**: round-trip diff 0.21% channels changed vs a 0.75% ambient
  floor (animated light shafts), zero strong cells.
- **The engine does NOT restamp the scale channel** (counter in
  `vrbones status`: 0 across every run - BS2 behaviour, not Infinite's), so
  the drive PINS the scale rows of scale-written bones at reference
  recapture (never re-adopts its own write; adopting would compound
  refS * s^n) and hands the authored `.s` back explicitly on the off edge
  (scale->1.0, mode change, release, hide) - the sleeve-collapse lesson.
- Probe-mode bisection machinery stays in the tree (`vrbones scalemode 0..3`:
  cluster-sans-43/44 / fingers-only / wrist-only / translation-only) - mode 0
  is the ship mode; 1-3 were never needed since mode 0 passed outright.

### 2. Uniform weapon scale: drive the holdable's OWN SkeletonInstance (wskel lane)

BS2 session-41's shipped design ports cleanly because BS1 weapons have carried
their own skeleton all along (s20 - it is how the muzzle bone was found):

- **Resolution**: `hands::current_holdable()` (raw class-agnostic +0x45C read;
  vtable-gating pins a stale weapon across switches - the s21p3 class trap,
  re-confirmed live this session when `weapon_actor()` kept reporting the
  holstered pistol while the wrench was equipped) -> existing `resolve_skel()`
  at the SAME `+0x3FC` slot as the rig (pistol: 8 bones - R_Grip at the
  component origin, pistol_body, hammer, Trigger, Barrel, over, DrumParent,
  drum). No vtable scan needed, unlike BS2's +0x430 hunt.
- **Compose, per frame**: translations *= ws (uniform about the component
  origin = the grip), quats ADOPTED from the engine (32-byte compare per bone;
  drum/recoil animations keep playing while scaled - 1.7 adopts/drive
  measured), `.s` = captured reference * ws (pinned, never adopted). Dirty
  flag cleared after the write, replayed on the stereo second pass from
  `reapply()`.
- **At ws == 1.0 the lane drops entirely**: captured pose written back,
  dirty flag handed back, zero interference at the default. Same explicit
  restore on weapon switch, world change, and rig release (cinematics) -
  the engine never restamps scale, so "just stop writing" would leave the
  gun scaled forever.
- **Flat proof**: `vrhands wscale 0.5` halves the pistol uniformly about the
  grip - body, drum, hammer together, NO inverse-scaled part (BS2's ammo-
  canister trap does not exist in this lane by construction). Numeric A-B-A:
  the post-release bank re-dumps the pre-scale bone positions to the last
  digit. 1390 drives at 0.5 rendered exactly half - no compounding.
- **The WRENCH has no skeleton**: holdable +0x3FC is NULL (flat-proven by
  hexdump; no SkeletonInstance vtable nearby) - it is a rigid melee mesh.
  The lane negative-caches the failing holdable (1 s retry so a transient
  mid-equip failure self-heals) and logs the verdict once per holdable.
  Wrench renders authored size; its HAND still scales via lane 1. Expect the
  same for any future rigid holdable.
- **Weapon switching**: drop-and-rebind proven live (pistol -> wrench -> 
  pistol via `game-key` scancode 1/2 - note s30's "weapon switching cannot be
  driven flat" predates the s35 scancode key lane and no longer holds for
  number-key selection).

### 3. Surfaces

`vrhands scale [l|r|both] <f>`, `vrhands wscale <f>`, F10 sliders in the
hands section (model scale 0.2-4.0 per tuning hand + "scale both hands",
weapon scale 0.3-2.5), preset keys `handScaleL`/`handScaleR`/`wScale`
(save/load round-trip verified through a cold boot: 47 values, scales live
and wskel auto-bound at the loaded value). Ship defaults are 1.0 - the
calibration numbers are the user's to set in-headset (BS2's 0.771/0.760/0.770
are BS2-rig numbers and were deliberately not copied).

Routes NOT taken this session, for the record: DrawScale re-test on the new
fg path (route B - unnecessary, the cluster lever passed first) and the fovA
consumer hunt (route A - stays parked with its in-headset world-coupling
negative). `kActorDrawScaleOffset`/dirty-protocol constants remain declared,
still unreferenced.

## Session 63 (2026-08-22) - the rigid-holdable DrawScale lane, and what it inherits

**Status: HEADSET-CONFIRMED 2026-08-22 - the wrench visibly changed size.**
That settles a question open since session 16; see "the split", below.

### The gap

`bones.cpp`'s weapon-scale lane (`wskel_*`, session 61) drives the equipped
holdable's own `SkeletonInstance`. The **wrench has none** - actor `+0x3FC` is
null, it is a rigid melee mesh (flat-proven 2026-08-14) - so the lane logged
`holdable ... has no resolvable SkeletonInstance (+0x3FC) ... lane stays
unbound` and the wrench rendered at authored size no matter what `wScale` said.
BRVR never had the problem: it scales the weapon **actor** (`GunScale` ->
`DrawScale`), which needs no bones.

### The lane

Only where the skeleton lane cannot bind. A holdable WITH a skeleton keeps the
existing path; carrying both would compound.

- Field: `kActorDrawScaleOffset` +0x2AC, with the **dirty protocol** -
  `[actor+0xD0] |= 0x10`, `[actor+0x3F4]++`, `[actor+0x3E4] = 0`. All four
  constants were derived here in session 12 (AActor::SetDrawScale 0x375830
  disassembled, field poked live); nothing was carried across from BRVR.
  A raw poke without the revision bump is invisible - see the session-12 entry.
- `wScale` is a MULTIPLIER on the captured authored value, matching the sibling
  lane. BRVR writes its `GunScale` absolutely; for BS1 weapons the authored
  value is 1.0, so the two agree, and the captured value is logged so a weapon
  where it is not shows up rather than hides.
- **A field reading 0.0 is expected**, not garbage: session 12 recorded "the
  AHands actor read 0.0 there", which is Unreal's unset-means-one. It binds as
  a 1.0 multiplier while the raw 0.0 is kept for the restore.
- Re-asserts per frame (read-then-write, so zero writes when nothing moved it),
  because the engine restamps `DrawScale` on equip and a one-shot poke was
  BS2-proven not to render reliably.
- **Restores only when the actor is provably live** - on `wScale` returning to
  1.0, and on explicit release. A holdable CHANGE and a world change both
  forget it WITHOUT writing. That is BRVR's `ArmHide_Reset` rule and it exists
  for the same reason: by the time the change is noticed the old actor may be
  destroyed and its address reused, and an SEH guard does not save you from a
  VALID write into somebody else's object.

### The split: the RIG actor's DrawScale is inert, the WEAPON actor's is not

Session 16 measured `DrawScale` on the **RIG** actor and found the geometry
inert through the foreground path - **gun width 240 -> 234 px at s=0.5**, 2%
where 50% was asked - concluding that the fg rig path consumes actor DrawScale
for bone translations but NOT for skin/attached-mesh size. It named the
**WEAPON** actor as the case it could not isolate: "it could at best scale the
gun, never the hand."

**That guess was right, and the split is real.** The wrench visibly resized in a
headset on 2026-08-22. So: rig-actor DrawScale does not size geometry; weapon-
actor DrawScale does. The attach-matrix disassembly session 16 queued as the
fallback (`AActor::AttachToBone` 0x379EF0 / the fg bake at 0x3DBF7C) is **not
needed for weapon size** and can stay parked.

### Two things the first headset run corrected

**1. The wrench is authored at DrawScale 0.800, not 1.0.** Logged as
`wscale rigid: bound 7B912A20, authored DrawScale 0.800`. The lane's first cut
treated `wScale` as a MULTIPLIER on the authored value on the explicit
assumption that BS1 weapons are authored at 1.0 - so `wScale 0.80` rendered the
wrench at **0.64** and it read too small. It is now **absolute**, which is what
BRVR does (`*p = g_cfg.gunScale`) and which makes `GunScale=0.8` mean the same
size in both mods. The consequence to know: `wScale` is "fraction of authored"
on the skeleton lane and "the DrawScale itself" here. That asymmetry is BRVR's
too, and BRVR is the size that was accepted in a headset.

**2. A weapon SWITCH reached the restore path.** Logged as
`released 7B912A20 (holdable has a skeleton after all) - DrawScale restored to
0.800`: the wrench went out of hand, a skeletal weapon bound, and the lane
restored through the OUTGOING actor - exactly the stale-pointer case `ds_drop`'s
`restore` flag exists to refuse. That branch now checks the bound actor is still
`hands::current_holdable` before writing.

### How to verify a change here

The wrench must be EQUIPPED. `boot.ps1 -Attach` lands on the newest save, and
that save is the bathysphere intro ("Pick up the RADIO") with no weapon, so the
simulator cannot reach it without a later save or scripted navigation - which is
why this went to a headset. Once equipped, the log lines above are the evidence:
`bound <ptr>, authored DrawScale <x>` then `DrawScale <x> -> <ws>`, and a
hand-back line on unequip.

### Ini keys added the same session

`HandsScale`, `GunScale` (0.05-5.0) and `CameraHeightOffset` (cm, + up) in
`BioshockVR.ini`'s `[VR]` section, read in `Bioshock1RAdapter::init`. BRVR's key
names, units and defaults (0.8 / 0.8 / 9), so a config carries between the two
mods. **A saved `vrpreset.ini` loads later and overrides all three** - the
startup echo says so, because in a headset that is indistinguishable from the
ini being ignored.

## Session 82 (2026-10-08) - BS1's skeleton evaluator, for a post-evaluation hand drive

Offline, `tools\ida\hd1_skelinst_update.py` against the staged `BioshockHD.exe` (md5
`b4db411a...`). The BS1 twin of BS2's `wfix` target (BS2 session 74). Not consumed by code
yet. The design that will consume it is `docs/bioshock1/HANDS_DISHONORED.md`.

- **The evaluator is `SkeletonInstance` vtable slot `+0x9C`** (vtable RVA `0xE19ACC`),
  target **RVA `+0x597CF0`**, 808 bytes, thiscall with no stack arguments. Hex-Rays reads
  it as `(int *a1@<ecx>, int a2@<ebp>)`. The `@<ebp>` is probably its SEH frame, so copy
  BS2's convention-agnostic naked ret-stub rather than trusting a C++ detour.
- **The gate around it** (decompiled at `+0x598020`, slot `+0xA0`, and inlined at each
  caller): `if (freeze[+0x20] && lastEvalTime[+0x80] > 0) { dirty[+0x88] = 0; skip }`
  `else if (dirty) { evaluate(); dirty = 0; }`. So freezing suppresses evaluation
  entirely, and the dirty byte `+0x88` is the only other switch. That is why the mode-3
  drive, which clears the dirty byte every frame, sees an evaluation only ~1 frame in 19
  (ARCHITECTURE s68d).
- **Four dirty-guarded call sites:**

  | Site | In function | Note |
  |---|---|---|
  | `+0x319F55` | `+0x319F00` | Gets the actor's SkeletonInstance (`+0x3FC`), evaluates it, then calls the mesh instance's virtuals `+0x12C` and `+0x128` with a 64-byte matrix: the per-draw skin path, BS2's pass-1 update shape |
  | `+0x434B28` | `+0x434A70` | |
  | `+0x598050` | the `+0xA0` gate | |
  | `+0x6429AE` | `+0x6423F0` | |

  Hooking the slot function catches all four.

### Session 82b - the evaluator measured live (simulator, one run)

`vrbones evalprobe on` in `vrhands mode gun`, so the drive writes nothing, and the probe
sets the dirty byte every CalcView. BS1, Welcome to Rapture, stereo on, 138 s, no crash.

| Measured | Value |
|---|---|
| Evaluations | 64-71 a second against ~140-150 CalcViews: **once per game tick** (one per stereo pair) |
| Where | **all in the game tick**, caller `0x598056` (the `+0xA0` gate); **0 in render pass 1, 0 in pass 2** |
| Thread | 0 on another thread, 0 nested |
| The hooked copy against the live array at the next CalcView | **0 mismatches in ~19,000 checks** |
| Freeze / last-eval | freeze 0; last-eval time advancing 1.0 s per second |

So with the dirty byte set and no freeze, the engine rebuilds the hands once per tick, in
the tick. Nothing re-evaluates between the passes, so a pose composed in the hook is the
pose both eyes draw.

Not measured: animation content. The save had nothing equipped (`HandsOffscreen`) and the
bones did not move between evaluations, which is expected for an off-screen rig.

## Session 87 (2026-10-08/09) - BS1 skins on the CPU: the skin palette, and the weapon's draw transform

Static (headless IDA, `tools\ida\rs1`-`rs13`, staged exe md5 `b4db411a...`) and live in the
simulator (`dumpframe full`, the new `vbtap`, the palette hook's own probes). The consumer is
`src/game/bioshock1r/palette.cpp`; constants in `patterns.h` "THE SKIN PALETTE".

- **The hands are one CPU-skinned draw.** `NEWPlayerHands` LOD 0 (8,726 triangles) is ONE
  `DrawIndexed` of 26,178 indices from a 2 MB dynamic vertex ring at stride 56, bake stack
  `+0x3EDCBF`. Its VS b0 is the 576-byte tier and no other VS constant buffer is bound: no
  bone palette reaches the GPU. Rigid pieces (the `+0x3DBF7C` stack) draw from static
  48-byte buffers with their transform in b0.
- **The skinner.** `FFinalSkinVertexStream` (vtable `0xDF32A0`) slot 9 (`+0x3ED7E0`) calls
  the **gather** `+0x3ED660` (thiscall: palette cache in ecx; mesh instance, lod, out, a5 on
  the stack; `retn 10h`; called from that one site with `[stream+0x14]` as the instance). The
  gather copies `instance[+0x170]` (`FMatrix*`, count `+0x174`, one per skeleton bone) into a
  per-LOD cache through the LOD's u16 bone map (mesh `+0x44`; LODs `+0xC4`, 288 bytes; LOD
  `+0x0C`/`+0x10` the map), then calls the dispatch `+0x5EC080` (ecx/edx = rigid vertices and
  count, stack = skinned vertices, count, palette, scratch, dst; caller cleans), which runs
  `VertexSkinTask` (`+0x5EBAB0`) inline or on a worker. Rigid vertices are 60 bytes with one
  bone byte at +36; skinned 64 bytes with four bone bytes at +36 and four weights at +40 (/255);
  output 56 bytes (position, a 3x3 basis, uv).
- **The palette's form and space.** 4x4 floats, ROW-VECTOR: rows 0-2 the images of the
  bind-space axes, row 3 the translation. It is in the SAME component space as the evaluated
  pose (the space probe: `inverse(pose) * palette` at each wrist is constant while the hand
  animates, drift 0.000 UU / 0.00 deg, scale 1.000, and mirror-symmetric between the wrists:
  L (-71.38, -28.47, -5.74), R (-71.38, -28.47, +5.74)).
- **Which instance.** The gather never sees `actor + 0x128` (that pointer is another object).
  The instance it skins for the hands holds the hands actor at **`+0x48`** (pointer scan of
  the 47-bone instance the gather was skinning). Its vtable is `USkeletalMeshInstance`'s.
- **What else the gather skins** (Medical Pavilion): PlayerHands (47 bones), splicer bodies
  and `DeadBodyContainer`s (73), the medical doors (3). **No holdable**: the wrench is not
  skinned.
- **The held weapon's draw.** A `UStaticMesh` (vtable `0xDF20B4`) drawn through slot 5,
  `+0x3DBCF0` (thiscall: mesh; record, renderer, a4; `retn 0Ch`), which passes the per-draw
  record's LocalToWorld (+160) and WorldToLocal (+224), row-vector 4x4, WORLD space (the
  translation equals the owner actor's location to 0.1 UU), to the renderer's set-transform
  virtual (+168). The record holds its owner actor at **+0**.
- **The rest of the vertex ring** (vbtap): its NO_OVERWRITE uploads at a 12-byte stride come
  from `+0x765C60` (position-only geometry, `+0x5CFF64` in the scene render); the DISCARD maps
  are the frame-end ring reset (`+0x7B4350`).

## Session 88 (2026-10-09) - the hands' LOD and vertex layout, the Hands state in mode 4

- **The hands' skinned vertices, as the gather sees them** (tools\ida\rs10/rs11 read again for
  the rigid wrist; `patterns.h` holds the constants): mesh = instance[+0x44]; LODs = mesh[+0xC4]
  (count +0xC8, stride 288); in a LOD the u16 bone map +0x0C (count +0x10) and the skinned
  vertices +0x40 (count +0x44). A skinned vertex is 64 bytes with the four bone SLOTS (indices
  into the LOD bone map, not the skeleton) at +56 and four weights /255 at +60. NEWPlayerHands
  LOD 0: 3,469 skinned vertices; 142 of them have at least half their weight on one hand and
  some on that side's arm bones (the cuff ring).
- **Swapping the LOD's vertex pointer for one gather call is honoured**: the gather pushes
  [LOD+0x40] to the dispatch at call time, and a worker-queued skinning task keeps that pointer -
  so the copy must outlive the call (palette.cpp keeps eight).
- **`hands_state` was never located on mode 4.** Only mode 3's path called `locate()`. The
  hand-back calls it itself; it locates on the first frame. The states seen in the sim:
  WeaponIdling, WeaponFiring (~0.7 s for a wrench swing, 1.4 s for a two-press combo),
  WeaponUnEquipping, AbilityFastEquipping, AbilityIdling, AbilityFiring,
  FinishAbilityFiringWithEve (PostFiring).
- **The wrench's Firing is entered ~5-15 ms after the RT press**, and the physical swing's RT
  pulse (core swing module) is open at that moment: the VR-220 80 ms window separates the two
  sources cleanly in every run.


## Session 91 (2026-10-10) - what the engine attaches to the hands, and the two levers that move it

Measured in the simulator with `vrhands attach` (census, `attach_census.cpp`) on the 11:01 save.

- **The Hands mesh instance (`actor+0x128`) holds a SOCKET TABLE** (`+0x3FA1E0`, tools\ida\rs14):
  `+0xE8/+0xEC` socket FNames (8 bytes each), `+0xF4` the bone each aliases (8 bytes), `+0x100` a
  48-byte offset per socket in that bone's frame (the first 12 bytes the origin, world units).
  19 entries on PlayerHands: every weapon socket (Wrench, Pistol, TommyGun, Launcher, Crossbow,
  Chem, IrritantBall, PlayerGathererGun) aliases `R_Grip` = bone 43 with no offset; the plasmid
  sockets (FirePlasmid, IceShards, ParasiteSocket, PustuleBirth) alias `Bip01_L_Hand` = bone 6 with
  small offsets; **`FireballSocket` aliases the HEAD bone (`bip01_head`, 2) at (10, -65, -3)** - the
  Electro Bolt cast particle sits there. Bone 44 is `IKbindLhandDummy`, the off-hand grip of
  two-handed guns (not a muzzle).
- **Skin weights** (the palette gather's LOD): bones 43 and 44 carry none; bone 6 carries 436
  vertices (the left hand), 27 carries 436 (the right).
- **The weapon's children are engine-attached to the weapon**: the Tommy Gun (`MachineGun`) carries
  `VisibleAmmoModel` (the drum magazine, `AmmoDummySocket`), `TG_upgradeA/B`, three
  `MachineGun_*MuzzleFX` with `DynamicLight_MuzzleMG`, and `MG_ShellEject`, linked at +0xAC/+0xB0.
  Electro Bolt puts `ElectroBoltHandLight` and `ElectricBoltSmoke` on `Bip01_L_Hand` and
  `ElectricBoltParticle` on `FireballSocket`.
  These parts are actors of their own with their own draws, so hiding the gun's draw leaves them in the air.
  The Grenade Launcher's magazine is one too.
  `palette.cpp` (`hidden_outright`) therefore hides every mesh linked to the hands or to the held weapon.
  Particle effects have no mesh and stay, such as the Chemical Thrower's pilot flame.
- **Lever 1, the bone write (weapons):** writing bone 43/44 in the engine's array after each
  evaluation carries the weapon AND everything attached to it (the drum mag sat on the drawn gun
  in the sim; with the render-side weapon correction alone it floated beside it).
- **Writing a SKINNED bone is not usable:** bone 6 written the same way bent the left hand back at
  the wrist during a cast, though the palette's own bone-6 entry did not change (the palette probe
  read the same inverse bind with and without) and a restore before each evaluation did not help.
- **Lever 2, the socket offset (effects):** the engine honours the table's offsets - poking
  FireballSocket's y from -65 to 0 moved the cast particle ~65 UU. Rewriting each hand socket's
  origin per frame (`bone^-1 x S x bone x offset0`) moved the particle 30 UU onto the drawn hand with
  the hand intact.
- Not attached, not yet found: the Electro Bolt BEAMS (white lines that start away from the hand).
  `vrhands attach find <class text>` lists actors by class for the next run.
- **The socket offset's convention (sim, pokes of FireballSocket's record):** the record is an
  FCoords - origin, then X/Y/Z axes (identity for FireballSocket, a rotation for IceShards and the
  weapon sockets). The origin is in the bone's frame in COMPONENT units: 100 along each axis moved
  the attached particle exactly 80 UU (DrawScale 0.8) on three orthogonal right-handed axes that
  match bone array A's orientation. The POSITION, though, sits a constant (15, -30, 30) component
  units in the head bone's frame away from `A[bone] x offset`, at three head/hand poses: the attach
  routine builds its origin from the SkeletonInstance's slot +0x10 (actor Location plus the instance's
  +0x14 vector) and the mesh instance's +0x80/+0x8C (tools\ida\rs16; slot +0xB8 returns A itself).
  The hands actor's PrePivot (+0x2BC) is zero. Whether the gap is one vector for every bone is open:
  `vrhands attach` prints it for effects attached straight to a hand bone.
- **THE PER-FRAME RELATIVE (sim, s91): an attached actor holds its relative at +0x230** (FVector,
  component units, the bone's frame). The engine places the actor at bone x relative EVERY frame
  and copies the socket record into it only AT ATTACH. Evidence: ElectricBoltSmoke on
  `Bip01_L_Hand` holds (0, 2, -2) there and sits exactly that far off bone 6; poking the hand
  light's +0x230 x to 20 moved it 16.0 UU on the next frame with no re-attach. Pointing an effect's
  attach name at FireballSocket moved it to that socket's BONE (the head) with its old zero relative,
  which is how this was found. A hand-bone attachment sits exactly on bone array A (gap 0.00); the
  (15, -30, 30) gap is the head bone's only.
- **Destroying an actor leaves its attachments in the level (2026-12-14):** `ULevel::DestroyActor` only clears their
  base, `Actor.Base` at +0xB0 (by property name; the decompile's SetBase call reads the same slot). A saved game keeps
  such loose effects, so the second hands' plasmid effects are destroyed with them, and those an older save already
  holds (`ElectricFidgetFX`, `ElectroBoltHandLight`, with no base) once per loaded level. An emitter with
  `PoolInsteadOfDestroy` goes to the engine's pool with `bDeleteMe` clear; that is not a refusal.
- **A skinned mesh on a socket composes differently (2026-12-14):** Winter Blast's `IceShardSpawn` (14 bones, socket
  `IceShards` on bone 6) holds a zero relative location and rotation, and the engine places it at
  bone x socket record x relative. The record is at (8, 1, 0.6) with its X along the bone's -Z and its Y along the
  bone's -X, so a relative written as if it sat straight on the bone turns the mesh about the wrong axis. Found by
  writing it both ways and turning the hand (simulator, headset). `RelativeRotation` is looked up by name.

## 2026-12-30 - A Steam Frame controller's grip pose is not a Touch controller's

The hands' rotation trims were tuned on Touch controllers, and they turn the hand from the runtime's grip pose.
How that pose lies in the controller differs, so the same trims gave another hand on a Steam Frame.

| Controller | Aim ray below the grip's forward | Handle below the grip's forward |
|---|---|---|
| Quest 3, VDXR's source and SteamVR's render model | 60 deg | about 13 deg |
| Steam Frame, SteamVR's render model | 42.8 deg | 0 deg |

The aim angles are the two poses' `rotate_xyz` in the render models' json files; the handle's is the middle line of the body mesh, cut along the grip's Z.
Both columns say the hand must turn up on a Frame, by 13 to 17 degrees.
On the headset the pistol's beam was 23 degrees under the aim ray; in the simulator 20, with its 40 degree aim.
`hands::grip_pose` therefore takes a Frame's rotation from its aim ray, 60 degrees above it (`grip_tilt.h`), and the pistol then points along the ray.
A long gun's barrel lies higher in the hand than the pistol's, so held in one hand it now points above the ray by the same amount as on a Touch controller.
The position stays the grip pose's.
