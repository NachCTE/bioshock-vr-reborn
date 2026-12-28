# BS1 engine notes - Aim and fire

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Fire flow / aim (M6 session 10, 2026-07-25)

Chain, script -> native, derived from UELib decompiles of ShockGame.U (summaries
only) plus capstone walks of the implementations:

1. Trigger -> `Weapon.BeginFiring` -> `GotoState('Firing')`; the state plays the
   firing animation and an **anim notify** (`AnimNotify_UseAbility`) is what
   actually fires. Attacks are ABILITIES: `Ability -> AttackAbility ->
   TraceAttackAbility / ProjectileAttackAbility / MeleeAttackAbility`, and
   plasmids are the same machinery (`ElectricBoltAbility : TraceAttackAbility`).
   Player weapons are `Pistol/Wrench/... : PlayerWeapon : Weapon : Holdable`.
2. `AttackAbility.UseAbility` -> native `InitiateDamage(name)`:
   - `AWeapon::InitiateDamage` **RVA 0x226050** (weapon vtable slot +0x2FC)
   - `UAttackAbility::InitiateDamage` **RVA 0x1BBD80** (`ret 8`, FName by value)
3. Each InitiateDamage first asks for the shot's start:
   - `AWeapon::GetPerfectFireStart` **impl RVA 0x226840**, weapon vtable slot
     **+0x304**, `__thiscall(FVector* outA, FVector* outB, FVector* outC)`.
     outA <- ownerPawn+0x1D8 (Location), outB <- `[pawn+0x450]+0x1E4`.
   - `UAttackAbility::GetPerfectFireStart` **impl RVA 0x1BC220** (direct call
     target of its exec thunk), `__thiscall(void* instigator, FVector* outA,
     FVector* outB, FVector* outC)`, `ret 0x10`. Same two sources one slot over,
     plus a lean offset added to the position.
   - The weapon path then applies its own spread: `AWeapon::ApplyAimError` impl
     **RVA 0x226AA0** with a magnitude from **0x229DE0** - so substituting at
     GetPerfectFireStart keeps per-weapon accuracy intact.
4. Damage/trace is handed to a damage-factory object (`0x231E70` fetches it,
   then a virtual at factory vtbl+0xEC) - **this is where the trace direction is
   produced, and it is the one piece not yet pinned down** (see below).

**Live findings (probe, 2026-07-25):**
- **The weapon path's out-param B is an FRotator, and it IS the fire direction -
  CONFIRMED by substitution.** Live values `B[rot]=(132 116 0)` matched the
  camera's own rotation exactly (heartbeat `rot=(144 116 0)`), and writing our
  own pitch/yaw there moves the bullets: firing at a flat wall with an injected
  hand aim put the decals 12 deg right, 12 deg left, 10 deg down and 8/8 up-right
  of the crosshair while the CAMERA never moved, and `vraim off` put the next
  round back on the crosshair. That is M6's acceptance criterion, flat.
- **A rotator reads as three near-zero floats.** Rotation units are int32s whose
  float reinterpretation is a denormal, so an FRotator out-param prints as
  `(0.000 0.000 0.000)` - which cost this session a long detour chasing a
  "missing" direction. `aim.cpp` now classifies each out-param by value (small
  int32s = FRotator, unit-length floats = direction vector, thousands = position)
  and writes the matching type; the probe log tags each slot `[rot]/[dir]/[pos]`.
- `UAttackAbility::GetPerfectFireStart` FIRES on a plasmid cast (Electro Bolt),
  `this` vtable = `UAttackAbility` 0xD7E9D4, and its out-params read
  outA = the player's Location, outB = an ALL-ZERO rotator, outC = Location + a
  small lean offset. So the ability path gives a start but no usable rotation:
  the plasmid's direction still comes from somewhere else (see Open below).
- `APawn::GetViewDirection` impl (**0x3CBA10**, pawn vtable +0x35C) and
  `AShockPlayer::GetViewPoint` impl (**0x1E5E50**, +0x360) are NOT called during
  a cast (scanimpl, zero calls) - so the factory does not ask the pawn.
- The **wrench does not trace at all**: `Wrench.CreateCollisionPhantom` - melee
  damage is a Havok phantom, so no aim seam exists for it (M7's "wrench melee
  feels aimed" is a hands-rendering matter, not an aim-vector one).
- AI ownership is separable at every seam: the weapon's owning pawn is
  `[weapon+0x454]`, the ability's instigator is `[ability+0xF0]`, and the engine
  itself compares that instigator against the AShockPlayer vtable at 0x1BC2D0.

**AActor field layout (from the GetViewPoint/GetViewDirection implementations,
cross-checked against a live hexdump of the player pawn):**
- `+0x1D8` FVector **Location** (feet; live -7210.96 / 1106.66 / 2567.15)
- `+0x1E4` FRotator **Rotation** (live pitch 0 / yaw 55599 / roll 0 - the yaw
  matched the camera heartbeat exactly). `GetViewDirection` = `Rotation.Vector()`
  via the helper at **0x1BC870**; pawns keep pitch 0, so the pitched view
  rotation lives on the PlayerController, not the pawn.
- `+0x550` float **eye height** (`GetViewPoint` = Location + eyeHeight on Z)
- `+0x300` float **CollisionHeight**, the body's HALF height (`+0x2FC` CollisionRadius). 2026-12-13, read on the
  live player pawn: 68 standing, 40 crouched, with eye height 60 and 36. Crouching lowered Location by 28, the
  difference of the two, so the pawn's Location is the body's centre and the feet are CollisionHeight below it.
- `+0x90` byte **Physics** (2 walking, 4 falling, 12 spider) and `+0xB0` **Base**, the actor it stands on, empty in the
  air. 2026-12-27, from the class's own property table and read live over a jump. `+0x450` on a pawn is its controller.
- **Stairs** (2026-12-27). A step moves the pawn's Location by up to 18 UU in one frame.
  The game hides that in `+0x558` **EyeHeight**, which follows with its own ease (`+0x574` keeps the last Z), while
  `+0x550` BaseEyeHeight stays at 60.
  The head-bob removal builds the camera from Location and `+0x550`, so it lost that ease and every stair was a jump.
  `EyeHeight` also carries the bob and the landing dip, so the camera keeps its own ease instead (`step_smooth.h`).

**CLOSED (M7 session 11, 2026-07-25): the PLASMID direction is under our
control too, through the same rotator out-param.** Session 10's "all-zero
rotator" reading was a one-off, not the truth: under a real Electro Bolt cast
the ability path's out-param B carries the camera's own FRotator, exactly like
the weapon path (live: ability `B[rot]=(144 116 0)` == weapon `B[rot]=(144 116
0)` == camera heartbeat `rot=(144 116 0)` - the player spawns facing near +X and
level, so the small numbers are real rotation units, not a zeroed slot).

Proven by an A/B that separates the two candidate mechanisms, camera stationary
throughout: with hand-ORIGIN substitution ON and +20 deg injected left-hand yaw,
the bolt's scorch landed right of the crosshair; with origin substitution OFF
(so only the rotator is written) and -25 deg injected, it landed LEFT of the
crosshair. Direction follows the rotator, not the origin - so the damage-factory
virtual at factory vtbl `+0xEC` never needs to be touched. (A PROJECTILE plasmid
such as Incinerate is still unverified; only a trace plasmid was available.)

**Class vtables (MSVC RTTI walk: TypeDescriptor `.?AV<name>@@` ->
CompleteObjectLocator -> vtable; scratchpad `rtti.py`):** AShockPlayer
**0xD82BB8**, AShockPlayerController 0xD81C84, APlayerWeapon **0xD8FF58**,
AWeapon 0xD90268, UAttackAbility **0xD7E9D4**, AHands **0xD8A28C** (M7), APawn
0xD82824.

## Reticle + the engine SET seam (M8 session 18 part 2, 2026-07-27)

**The flat crosshair has a first-class engine off-switch: `ShockPlayer.
bReticleDisabled`.** ShockHUD.RenderReticle's FIRST branch checks
`ShouldHideReticle()` and pushes the type string "NoReticle" to the flash HUD
movie (`CallMethodString("SetReticleInfo", ...)`) - the game itself then
hides the reticle every frame. `DisableReticle`/`EnableReticle`/
`ShouldHideReticle` are three-line script functions around that one bool
(read straight from the SOURCE TEXT embedded in ShockGame.U - see below);
nothing else in ShockGame calls them, so nothing fights a write. Verified
live both ways: set true -> the ornate ring at screen center vanishes
(19 -> 0 bright pixels in an 80x80 center crop), set false -> it returns.

**The bigger find: the engine's console `SET <class> <prop> <value>` handler
WORKS through the exec seam** - `exece set shockplayer breticledisabled true`
returned HANDLED and took effect. That means ANY script property is now
writable BY NAME with no offset, no bitmask, no reflection walking: the
engine resolves the property itself. SET also writes the class default, so
newly spawned instances (load crossings) inherit the value. This closes the
gap session 9 left ("script-command path needs the player-object Exec
signature") for the entire SET/GET family. Caveats: it writes ALL instances
of the class plus the default (fine for player-singleton classes); property
GETs still need `get` (untested).

**Package source-text extraction, the method.** UELib fails to deserialize
~40% of UFunctions on this licensee build (the reticle trio included), but
the packages embed the full UnrealScript SOURCE as UTF-16 TextBuffer objects.
Byte-scan the .u for UTF-16 identifiers - CHECK BOTH ALIGNMENTS (a name at an
odd byte offset is invisible to an even-aligned decode; the reticle
functions sat at odd phase) - then read the surrounding text. Faster and
more complete than decompiling when it works; `tools/uscript/` stays the
workspace, findings summarized here, never the source itself.

**Aim-ray origin offsets (session 18 part 2, user request).** The model
offsets move the MESH about its pivot, so a tuned model can sit visually
right while the aim ray no longer runs along the barrel. New per-hand
`vraim pos [l|r] <fwd> <right> <up>` (cm) moves the RAY: applied once at ray
build in aim.cpp along the FINAL (trimmed) ray's zero-roll basis, so the
laser, the fire-origin substitution, and every other g_ray consumer move
together by construction (the laser applies the same cm offset XR-side,
meters, same basis convention: right = ray x world-up). Flat-proven exact:
`pos r 0 60 0` moved the R ray origin (-0.7, +60.0, 0.0) UU (the 0.64 deg
yaw cosine leak on X), `pos l 0 0 45` moved L by +45.0 UU up, each hand
isolated, 2 fire-seam substitutions carried the offset ray, vrpreset
round-trip (save -> zero -> apply restores).

## Session 20 - the two trim algebras: measured divergence baseline (synccheck)

The session-18/19 root-cause claim ("the ray trims via rotator ADDS in game
space, the model trims via a QUAT COMPOSED in the controller's local frame -
they agree only at the tuning pose") is now MEASURED. Both pose->rot chains
were refactored into pure functions in `frame_context.h`
(`ray_pose_from_xr`, `model_pose_from_xr`) that production (aim.cpp,
hands.cpp) and the new `vraim synccheck` sweep share, so the sweep measures
the real shipping code. The sweep drives ~21 axis-angle controller
orientations (identity, +-45/90 per axis, 180 roll, mixed axes) through both
chains against the cached last FrameContext and prints the angle between the
ray direction and the model barrel direction.

**Baseline (2026-07-28, pre-unification build, clean boot, NG+ Medical
Pavilion, vrpreset armed):** with a canonical 10/10 trim fed IDENTICALLY to
both chains (so every degree of divergence is pure algebra difference):

- identity pose and all pure-YAW poses: 0.00 deg (rotations about world up
  commute with the yaw add - the algebras agree exactly there, which is why
  eye-tuning at a neutral pose always "worked")
- pitch poses: 4.14 deg at +45, 1.76 at -45, 11.58 at +90
- ROLL poses (about the view axis): 10.70 deg at 45, 19.85 at 90,
  **28.21 deg at 180 - the maximum of the whole sweep**
- mixed axes: 2.33-13.70 deg
- **MAX canonical divergence: 28.21 deg.** Roll is where the two algebras
  differ most - an XR-local-euler sweep (no rolled poses) would have
  under-reported the defect badly.

Live-trim sweep on the user's tuning (ray L +0.2/+17.7, R 0/0; model trims
all 0): liveR ~0.0 everywhere (zero trims = both chains degenerate to the
same map), liveL up to 17.70 deg (the L ray trim has no model-side
counterpart by construction of the tuning). Render-lock position delta
quoted separately at 0.00 UU (position-only by construction - the lock never
touches rotation).

Verification that the refactor is behavior-preserving: model drive live via
simpose (writes counting, loc/rot exact for sim 0/0/0), fire test through
the armed synthetic ray - substituted rot (1763, 20919) = camera (853,
19099) + trim (5, 10 deg) * 182.04 units/deg exactly, subs=2, ammo 47->43,
dumps 8->8.

**Post-unification (same day): the algebra gate collapsed 28.21 -> 0.03 deg.**
Ray + laser now run the model's exact compose (q_ctrl (x) q_trim via
xr_local_trim_quat; `ray_pose_from_xr` = `model_pose_from_xr` + roll drop in
frame_context.h; helpers promoted to core/util/xr_math.h so the laser -
core code - shares them). Canonical sweep: <= 0.03 deg at EVERY pose (the
int-rotator quantization floor, 1 unit = 0.0055 deg). The live-L sweep is
the confirmation from the other side: 17.70 deg at EVERY orientation
(constant = pure trim-value difference between the L ray trim and the L
model trim; pre-fix it varied 0.20-17.70 with orientation = algebra error).
The laser's origin basis now builds right from the ray's YAW angle (zero-roll
convention, defined at any pitch); the old d x worldUp cross degenerated near
vertical and silently dropped the right/up offset components. Legacy
`vrhands aligntrim` deleted. Fire test on the unified build: calls=2 subs=2
skips=0, substituted rot exact, dumps 8->8.

### The name system: GNames located, index->string live (session 20 stage 4)

The FName-chain event scan finds the FName constructor and used to throw it
away; it is now captured (`EventScanResult::fnameCtor`, logged at boot:
**RVA 0x70D660**). Capstone disassembly (scratchpad only - never committed):
0x70D660 is a thin SEH wrapper that enters a name-system critical section
(global at RVA 0x136CEB8) and calls the real worker at **RVA 0x70D3C0**. The
worker: wcslen, digit-suffix split (`Name_123` -> base + number - FName is
8 bytes {int32 index, int32 number}; the number stores at FName+4), a
case-insensitive hash AND 0xFFF into a **4096-bucket hash table at RVA
0x1370EC0** (chain via entry+0xC, wcsicmp against entry+0x10), and on the
FindType==2 path indexes **GNames.Data at RVA 0x13904EC**
(`TArray<FNameEntry*>`: Data, +4 Count, +8 Max) and ORs 0x4000000 into
entry+4.

**FNameEntry layout** (matches the package-file prior - UTF-16, 8-byte
flags): +0x0 the entry's own index (used as a self-check by the resolver),
+0x4/+0x8 the 8-byte flags, +0xC hash-chain next, +0x10 UTF-16 text in
place. Bonus find: a free-index STACK (Data/Count/Max ints at RVA
0x13904F8/FC/0x1390500) - new names reuse recycled indices.

`patterns::fname_text(index)` reads GNames with full validation (every
dereference is_memory_valid + the entry self-index check); exposed as
`vrhands fname <index>|weapon`. **Live gate passed**: index 0 -> 'None',
1 -> 'ByteProperty' (the canonical Unreal table opening), GNames count
54129, and the equipped weapon's attach-bone FName (weapon+0xF0) ->
**'Launcher'** (idx 18075) - the AHands rig's weapon-attach socket name
(bone 43 in index space).

### Weapon skeletons, bone names, and the muzzle ray (session 20 stage 5)

**Bone-name map**: SkeletonInstance +0x08 -> SharedSkeletonData; its +0xAC map
(lookup fn 0x5F6500, capstone-disassembled) is a standard UE hash map -
+0x00 pairs base (16-byte pairs {chain next, FName index, FName number,
value}), +0x0C int32 bucket array (-1 empty), +0x10 bucket count (power of
two). Walking every bucket chain enumerates FName->boneIndex, which inverted
+ fname_text gives index->name for ANY skeletal actor (`vrbones skel
[hands|weapon]`).

**The shotgun's own skeleton is 3 bones**: SG_Body (x=10.1), SG_Pump
(x=57.3), SG_Shell (x=25.0) - all identity-ish quats, so the weapon's
component +X is the barrel axis, and there is NO explicit muzzle bone. The
muzzle ray therefore derives from the HANDS rig (bones 43->44 of the
per-weapon reference pose), as the plan's on-file alternative anticipated.

**Muzzle-ray derivation** (vraim muzzle on|off, default OFF): bones::drive
writes every cluster quat as qtc (x) q_ref with qtc = inv(q_actor) (x)
q_target, so the rendered world direction of (bone44ref - bone43ref) is
q_target (x) d0 - the actor frame cancels, the head never enters
(actor-frame rendering, session 12 part 3). d0 = normalize(p44ref - p43ref)
is recomputed per frame from the live reference, so it is per-weapon (the
reference IS the per-weapon animation) and follows any authored sway.
**Flat-measured on the shotgun**: d0 = (0.98, ~0.01, 0.15-0.19) - the
rendered barrel sits ~9-11 deg ABOVE the attach frame's forward and visibly
wanders inside that band with the idle sway (the misalignment users
hand-trim today, now followed automatically). Muzzle off -> ray rot
(0, camYaw); on -> (+1971, +41) units = +10.8/+0.2 deg = asin(d0.z) exactly.
Fire test with the muzzle ray live: calls=3 subs=3 skips=0, dumps 8->8. The
laser rides the same d0 XR-side (LaserConfig.muzzle; model trim incl. ROLL -
roll moves an off-axis vector).

**Negative result**: `exec NextWeapon` through the viewport chain FAULTS
(eip exe+0x4C2353, SEH caught) - UE2 stock console weapon switching is not
wired on this build; flat weapon switching stays an open harness gap (the
bumpers open the session-19 radial, which needs real stick timing). The
per-weapon d0 change is structurally guaranteed but goes to the in-headset
checklist for the eyes-on proof.

### Idle sway: measured, root-cause identified, killed in the drive (session 20 stage 6)

**Measured flat first** (the muzzle ray's barrel-axis echo as the
instrument): at idle under the live drive the reference pose's barrel
direction oscillates 8.4-11.0 deg (z component 0.146-0.191) = **+-1.2 deg
amplitude**, yaw +-0.6 deg; 1 Hz anchor telemetry vs a frozen snapshot
peaks at **3.01 UU / 4.6 deg** on the wrist anchors.

**Negative result (the SET-seam premise dissolves)**:
`UpdateHandBobAnimationParameters` decompiled - it drives the WALK bob on
animation channel 2 with weight = velocity/GroundSpeed, i.e. ZERO at
standstill. `PlayHandBobAnimation` confirms channel 2 = the additive bob.
The idle breathing is the authored base idle ANIMATION - there is no script
property to zero, so nothing for the SET seam to set.

**The kill (default ON, `vrhands swaykill on|off`)**: the sway reaches the
VR rig through exactly one door - the drive's per-frame reference recapture
- so the reference FREEZES against it: a fresh engine pose is adopted only
when either wrist anchor moves past 6 UU / 12 deg (2x the measured idle
envelope; equip/reload/fire move tens of UU), plus a 600 ms settle window
past the last big frame so the eventual freeze holds the SETTLED pose, not
a mid-animation one. Flat acceptance: kill ON = barrel axis bitwise
IDENTICAL across 8 samples / 32 s; OFF = the wobble returns instantly; two
fire pulls passed the threshold (reference re-adopted, settled 0.4 deg from
the old snapshot) and re-froze 3/3. The weapon's own skeleton (pump,
cylinder) animates untouched - it is a different SkeletonInstance. Side
effect by construction: hand-cluster finger animation during reload freezes
too (the drive was already overwriting it); the weapon's own reload
animation still shows.

### The FOV audit: no lie exists between render and submission (session 21)

**Question** (prompted by BioVR's measured "yaw warped, pitch clean" mismatch
symptom matching our +-90 sign-flipping laser-vs-gun drift): does the FOV the
game RENDERS under vrstereo equal the FOV our projection layer is TAGGED
with? The readback that feeds the claim (camera.cpp) reads the same engine
address we write, so it echoes our own value - it had never been
ground-truthed against the renderer's actual output.

**Instrumentation added**: (1) `xr: fovaudit submit` log at the projection
submission site - the per-eye claimed tangents + source
(readback/fallback/manual) + swap dims, logged on change;
(2) `fovaudit` seam command - option int, gfov write state, submitted
tangents, option-derived expectation side by side; (3)
`tools/decode-framedump.ps1` - parses a `dumpframe full [n]` dump, recovers
tangents per draw from the cb0 screen-ray helper block (floats 12..18 =
`(2tanH, 0, -tanH, 0, 0, -2tanV, tanV)`), attributes each depth-tested draw
to its governing cb0 capture (exact: a block is written whenever the VS b0
buffer OBJECT changes), clusters by tangent pair, and tags per cluster how
many draws carry the per-section fg-bake RVAs (0x3DBF7C/0x3EDCBF) in their
stacks - the lens-independent fg marker (needed because the shipped vrfgfov
match makes fg tangents EQUAL world tangents by design, so tangent
clustering alone cannot separate the passes).

**Measurement** (clean boot, NG+ Medical Pavilion, VR PRESET 1, vrstereo
heartbeat clean, `dumpframe full 2` = both SR eyes): ONE perspective cluster
per window - tanH=2.1445 tanV=1.2063 (= 130-deg hfov at 16:9) on 298/300
depth-tested draws (q0/q1), identical across both eye windows, matching the
option-derived tan(130/2)=2.144507 / *9/16=1.206285 to dump print precision
(dH=dV=0.00001). The fg draws (fgBakeStacks=9, 576-byte b0 tier, first draws
of the pass) carry the SAME tangents - the fg lens match verified from the
cb side. Every undecodable block (119 draws/window) has ALL-ZERO screen-ray
slots = non-perspective passes (shadow/UI) - no hidden second lens. Render
viewport 1920x1080 (399 draws), so the 16:9 vertical derivation holds.

**Verdict - negative result, the fov-lie hypothesis for the +-90 drift is
DEAD flat**: the renderer does not clamp option 130, both stereo eyes render
the same symmetric frustum, and submission builds its claim from the same
option int at the same aspect (structural; `projViews[eye].fov` is symmetric
both eyes from one scalar - the runtime's asymmetric per-eye fov never
reaches submission, which is exactly BioVR's "remove the lie" discipline,
already our architecture). Remaining live suspects for the drift: (a)
session-only claim state - the new submit log line prints src + swap dims,
one-glance check on the next headset run (src must read `readback`, swap
must read the render resolution); (b) pose-tag attribution - `fovaudit pose
on` arms a tagged-vs-consumed yaw delta log (in-headset only; flat has no
session); (c) the structural foreground-vs-compositor split - the world-pass
re-homing experiment.

### The foreground pass decoded: a second scene node, and the fovA zoom-pull lever (session 21)

**Architecture (corrected after run ten, 2026-10-11):** the historical "foreground
scene node" name is misleading. The build at 0x4CCE70 calls PlayerCalcView at
0x4CCF5D, then constructs FCameraSceneNode at 0x56DC30 (call site 0x4CDC31),
assigns FPlayerSceneNode's vtable 0xE1846C and submits that player scene. It is
not an independent hands-only camera. The constructor stores absolute location
at +0x310 and rotation at +0x3E4; its finisher 0x56DD90 builds view +0x150 and
inverse +0x190. FOVs land at +0x3F0/+0x3F4. The old claim that this constructor
ran BEFORE CalcView was false; the later call at 0x4CDD85 is not PlayerCalcView.
See the tenth-run derivation below for binary provenance and the resulting fix.

The session-21 pass-labeled capture already reported correct per-eye camera
arguments: left on pass 1, right on pass 2, driven rotation. Its reported flat
`vrfgnode sync on` NO-OP did not prove a stale-camera defect. The eighth/ninth-run
interpretation that the arms were necessarily rendered with the other eye was
therefore unsupported. The fovA experiment below remains the historical measured
result; do not infer a hands-only node from the old instrument's name.

**THE LEVER - the fovA/fovB pair IS the fg zoom-pull.** fovA (from
PC+0x45C, engine-restamped to 75.0 every frame - unpokeable as data; the
session-15 "75.0 poked inert" verdict explained) is the REFERENCE fov;
fovB (PC+0x460) the actual fg fov. Their ratio drives the rig's
magnification + eye pull-back (the fov-coupled dolly sessions 13-16
countered with the render lock + lockpull). `vrfgnode fova match`
(ctor-arg substitution fovA:=fovB - always wins, unlike the data poke):
the rig collapses to TRUE world geometry - screenshot mean-abs-diff 11.09
with 44.2% of channels changed vs a 2.9 ambient floor, world pixels
untouched, exact round-trip on `fova off`. Fire path alive under
`fova match` + `vrbones lock off` (3 weapon-hook calls, no crash); ctor
substitutions 3358+/0 misses; crash dumps stable across all fg-node work.
**Candidate end-state (retune next session, headset-judged): vrfgfov on
(projection matched) + fova match (zoom-pull neutralized) + render lock
OFF = the rig at true world-lens geometry; the whole counter-model domain
(lock, lockgain/lockdgain/lockpull, kFgEye* constants) retires.**

**Negative results, all live-measured this session:**
- NO script-side fg membership property exists: the full Actor property
  list (282 props) and Hands' own (70) contain nothing foreground/pass
  related - membership is native-only (fits the name-table finding: only
  FOV-related foreground names exist).
- Pawn+0x724 = the pawn->Hands reference (found by pointer-value hexdump
  scan; the ONLY holder in pawn+0..0x1C00, PC holds none in +0..0x800).
  Nulling it is FATAL within ~1 s (0xC0000005 at +0x6F5ED7, a hash-chain
  walk on a corrupted [obj+0x10] - secondary damage, not the direct
  consumer). NOT a lever. 26 code refs to +0x724 exist, all in game-logic
  regions (0x1CA-0x313xxx) - the scene build never reads it directly.
- The three section-transform provider classes (bake fns 0x3DBF10 /
  0x3EDC40 / 0x60C5B0; vtbl slot +0x20 at rvas 0xDF20B4/0xDF32D4/0xE1CAA0)
  are SKINNING STRATEGIES with 656/178/240 live instances - not fg
  markers. Per-draw fg identification = the fg-bake stack RVAs
  (0x3DBF7C/0x3EDCBF), which tools/decode-framedump.ps1 tags (lens-blind,
  works under the matched lens where tangent clustering cannot separate
  the passes).
- The 576-byte cb tier is NOT fg-exclusive (world draws use it too; 88
  draws at the tier, 9 fg).

### UObject identity: class-name keys for any live object (session 21)

**Derivation (live, seam-only, no disasm):** the equipped weapon actor's
header decodes as a classic UObject: +0x28 = the object's own FName index
(read 18009 -> 'Shotgun' via fname_text; +0x2C = the instance number), and
+0x30 = the UClass pointer - a heap object carrying its own vtable (RVA
0xE2F04C) whose +0x28 FName is the CANONICAL class name (number 0).
Cross-checked on the AHands actor: its class resolves to **'PlayerHands'**
(the ShockGame subclass - explains the all_classes 'Hands : Actor' entry as
the base). Production accessor `patterns::object_class_name()` validates
every dereference plus the UClass vtable before trusting the layout.

**Per-weapon profiles (vraim weapon|wsave|wkey, weapons.ini):** the R-hand
trim + ray-origin offsets hot-swap keyed by that class name; the R atomics
stay the single live truth (laser + fire ray + model publish read them
unchanged), stash-on-switch / seed-on-first-sight semantics, persisted as
`<Class>.<field>=<value>`. Flat-proven exact: sim-key round-trip restores
stashed values to the digit both directions ('Shotgun' 5.00/3.00 restored
after a 'Pistol' 9/8 detour), weapons.ini write/load round-trips (10 values,
2 weapons at boot), and the equipped shotgun keyed 'Shotgun' PRE-FIRE via
the resolving scan. IMPORTANT ordering semantic: a resolved profile applies
OVER the vrpreset.ini R values - by design (the profile is the per-weapon
truth; the preset seeds the first profile on a virgin weapons.ini).

**Weapon-actor resolution hardening:** the old proximity-only accept (120
UU from the expected gun spot) missed in live boot states (2 owner-matched
candidates, both rejected); the scan now accepts STRUCTURALLY first - the
candidate whose Base (+0x450) IS the AHands actor (attachment, the
session-20 equip-flow fact) - with proximity as fallback, and the profile
resolver backs off after 3 consecutive null resolves (the session-18
scan-cadence lesson; the game intro legitimately has NO weapon for minutes).

**Boot-harness hazard found on the way:** boot.ps1's press-mashing can land
on NEW GAME instead of CONTINUE after a force-kill dialog cycle - the run
lands in the 1960 plane intro ("IMPORTING NEW GAME PLUS DATA" on this NG+
profile). No save damage (the intro does not autosave before the lighthouse
transition; the .bsb set was verified untouched), but flat runs must
screenshot-verify the landing state before measuring.

### Session 21 part 2 - the headset feedback round (same day)

**THE +-90 DRIFT ROOT CAUSE CLOSES: it was the render lock itself.** The
user ran `vrbones lock off` (as part of the fovA preview) and reported
"exactly what I was looking for - the aim is in tune with the model...
perfect". The lock's counter-model (calibrated sessions 13-16 against the
old fg composition) miscorrects laterally at large hand yaws - the very
sign-flipping laser-vs-gun offset reported in session 20. Lock is now
DEFAULT OFF (`vrbones lock abs` = the live A/B back); the solve code stays
for reference until the composition work retires it.

**Hands.CurrentHoldable = hands+0x45C** (patterns.h has the derivation):
the equipped-weapon pointer read straight off the rig actor. It replaces
learned/cache/scan as the weapon resolver's primary source - the
trigger-learned object PINNED the resolver to the previously FIRED weapon
across wheel switches (unequipped weapons keep vtable + owner), which is
why profiles only swapped on fire in the first headset run (log-proven:
swaps at fire timestamps, minutes after the switches).

**Profile seeding race (log-proven, fixed):** the first resolve beat the
preset's value load by ~1 s, seeded the first profile from pre-preset
ZEROS, and the preset-tail re-apply then wrote the zeros over the user's
tuned baseline. Now: the resolver idles until a value source exists
(preset baseline captured or ini profiles loaded), new profiles seed from
the CAPTURED preset baseline (not from the outgoing weapon's values), all
flat-gated exact.

**fovA in-headset negative (parked, default off):** under `vrfgnode fova
match` the user reports THE WORLD moving with head motion (the rig
"decent") - the fovA argument evidently feeds more than the rig's section
bake (a world-coupled or full-screen consumer downstream of the fg node's
fovs). Do not re-arm in-headset until that consumer is identified; the
flat instrument findings stand.

**FPS/freeze audit of the headset run (log analysis):** every
sub-20-presents/s stall run coincides exactly with an XR session
FOCUSED->VISIBLE window (VD overlay open / headset set down), including
the long 19:37-19:38 window where the fova commands were typed; zero
mid-play heap scans (all 5 scans at boot), zero xrWaitFrame-blocked
lines, steady heartbeat during FOCUSED play. The freezes were not mod
work. Cosmetic follow-up queued: during some VISIBLE stretches the flat
window also stops presenting despite the pace guard (presents=0 while the
skip counter is idle) - the guard covers xrWaitFrame but something else
in the frame loop stalls; in-play impact none.

### Session 21 part 3 - the MachineGun/GrenadeLauncher keying gap

Run-2 log proof: Shotgun/Pistol/ChemicalThrower/Crossbow keyed and swapped
per wheel switch (the rig read works), but 'MachineGun' and
'GrenadeLauncher' NEVER keyed - those two carry a DIFFERENT NATIVE VTABLE
than kPlayerWeaponVtableRva, so the vtable-gated holdable path rejected
them and fell back to the stale cached weapon: the old key stayed active
and the user's MG/GL tuning edits landed in the previous weapon's profile.
Fix: `hands::current_holdable()` returns the raw Hands.CurrentHoldable
pointer class-agnostically (with a rig-known/unknown status so legacy
fallbacks only serve pre-rig states); the profile layer keys purely on
object_class_name (UClass-vtable-validated, works for ANY class) and
CLEARS the key when a holdable's class cannot resolve (edits then touch no
profile - logged). weapon_actor() keeps its PlayerWeapon-vtable gate for
legacy consumers. The MG/GL live-switch proof stays on the headset list
(cannot switch flat); everything else gated exact on a clean boot.

Also this round: the user's fixed LEFT-hand calibration (aim trim
+4.4/+30.0 deg, ray offset R+4.6/U+0.7 cm) written to vrpreset.ini and
baked as CODE DEFAULTS (their explicit ask); their four live profiles
rescued to weapons.ini via wsave before anything could drop them (the run
had not pressed save).

## Session 30: the wrench reaches NO aim seam, and the post-FX rule was leaking the HUD

### 1. THE HEADLINE: melee runs neither fire-start seam. The aim substitution is innocent.

`docs/STATUS.md`'s leading hypothesis for the game-breaking wrench misses was that our origin
substitution moves the melee trace, because "the wrench IS an `AWeapon`". **Measured in-headset,
with the wrench actually equipped, and it is false.** The run (2026-07-30, live XR session, user
driving; wrench confirmed by `[aim] weapon profile 'Wrench' applied` at two separate swaps):

| seam | calls across the whole wrench period | classes seen |
|---|---|---|
| `AWeapon::GetPerfectFireStart` | **0** (the counter sat at 4 throughout - all four from a Shotgun test 15 minutes earlier) | `Shotgun` only |
| `UAttackAbility::GetPerfectFireStart` | 6 | `ElectricBoltThreeAbility` only |

Not one melee call at either seam. So the session-10 note in this file - *"the wrench does not
trace at all: `Wrench.CreateCollisionPhantom`, melee damage is a Havok phantom, so no aim seam
exists for it"* - is **CONFIRMED by direct measurement**, not merely asserted. It had never been
re-tested, and two other documents in the tree disagreed with it.

**Consequences that save real work:** `vraim seam weapon off` cannot affect the wrench.
`vraim origin off` cannot affect the wrench. Excluding melee from the origin substitution, which
was the planned fix, would have changed nothing. Anything that fixes the wrench has to act on
whatever positions the collision phantom, which is NOT a seam we hook today.

(2026-12-26: that code is found and hooked - see "The wrench's hit box" at the end of this file.)

Remaining live candidates for the wrench, in the order they should be tested:

1. **The rig drive** (`vrhands off` A/B). The phantom must be positioned from something; if it
   rides the `AHands` actor or a rig bone, we rewrite that every frame. The A/B was armed but the
   session ended before a verdict - see section 7.
2. **Positional head/pawn decoupling.** We drive the CAMERA to the headset pose but transfer only
   YAW to the pawn (`body::on_calcview`); there is no positional transfer. Leaning in to hit
   something moves the view and the viewmodel but not the pawn, so a phantom spawned from the
   pawn transform would sit where the pawn is, not where the wrench is drawn. This fits every
   part of the report: worse in combat (more leaning and strafing), and present on the opening
   rocks (you lean in to smash them) with no combat at all.
3. **`SoftLockOnRadius 0`**, which we force at every world event. Cannot explain the rocks (they
   are not targets), so it is third. `vrlockon on|off|status` now exists for that A/B; note that
   `on` needs `vrpreset save` plus a RESTART, because a SET edit is memory-only and the stock
   radius is not readable back through the Exec seam.

### 2. Hand attribution in real play is ALWAYS the seam default, never learned

Every substituted plasmid cast in the run logged the same thing:

```
[aim] watch ability cls='ElectricBoltThreeAbility' this=50F59040 hand=L src=fallback lt=0 rt=0
      sub=1 origin=1 | engine=(-25069.7 4185.3 8275.3) ours=(-25064.0 4153.8 8241.0)
      d=46.9 UU (46.9 cm)
```

`lt=0 rt=0` **at the anim notify**, five casts out of five (`subsL=5 fallbacks=5 subsR=0`). The
notify that actually fires the ability arrives AFTER the player has released the trigger, so
`trigger_held()` (>= 64, ~25% pull) has nothing to see and `hand_for_object` returns the seam's
compile-time default. `g_objLeft` was never learned at all across the whole session.

The contrast is the discriminator: the Shotgun logs `rt=255 src=learned`, because a gun fires on
the trigger frame while a plasmid has a wind-up animation.

**This is not a live bug** - the ability seam's default is `Hand::Left` and plasmids are the left
hand, so the fallback lands correctly every time. It matters for two reasons. The object-learning
map is effectively dead code on that seam, and **anything else that ever arrives on the ability
seam would be attributed to the LEFT hand with the left trims (pitch -7.5, yaw +37.0 deg)**. That
was the mechanism behind the melee hypothesis, and it would have been real if melee had shown up
there. It did not.

### 3. Measured: we move the fire origin 40-47 cm

Every cast in the run, at `worldScale` 100 so UU == cm: `d = 46.9 / 42.5 / 44.0 / 40.2 / 40.3 UU`.
That is the distance between the engine's own fire start and the origin we write.

Worth keeping for any future short-range seam: at rifle range 45 cm of origin error is invisible,
which is why the substitution has looked correct since M6; at contact range it would be decisive.
This is exactly why the wrench theory was plausible, and why measuring first was the right call.

### 4. The post-FX size rule is DEGENERATE at a square render target - a shipped regression

`hud_capture.cpp`'s session-22 rule passed a post-tonemap draw in-frame when
`srv0 dims == target dims`. Its stated premise: post-FX samples a BACKBUFFER-SIZED texture while
gameswf samples 2048x2048 UI atlases. At the user's 2048x2048 square render **the premise
inverts** - the backbuffer IS 2048x2048, so the game's own UI atlases match the rule exactly.

Measured live at that resolution (`vrhud status` / `vrcine status`, session 30):

- `postFxRejected=1604161` against `postFx=2`. Two draws in the whole session were genuine
  post-FX; ~1.6 M were UI atlases the old rule would have passed in-frame - about **30 gameswf
  HUD draws per interval** (~9200/s at ~307 intervals/s).
- Restoring the old rule as a positive control (`vrcine postfx size`) gave
  `post-fx=83402/36140`: **43% of those draws were stranded onto the HUD panel by an earlier
  redirect and 57% reached the eye image.** So the old rule did not merely leak the HUD into the
  frame, it routed it **non-deterministically by draw order within the batch**.

Corroborated offline in `framedump_175024_q0` (2048x2048): the `T4` tonemap target and the `T6`
scene source are `bind=0x28` (RENDER_TARGET|SHADER_RESOURCE), while the atlases `T106` (fmt 71),
`T107` and `T113` (fmt 77) are `bind=0x8`, shader-resource only and BC-compressed. **The bind
flags are the resolution-independent discriminator**: a post-FX source is always something the
engine RENDERED, a UI atlas never is. That is now the test; `vrcine postfx size|rt` keeps the old
rule for a one-command A/B.

### 5. Where a PassThrough draw actually LANDS, and the theory it refuted

`PassThrough` is the absence of a routing instruction, and the redirect binds our RTV through the
ORIGINAL `OMSetRenderTargets` - so `hud::on_setrt` never sees it and `g_curRt` keeps naming the
game's target. The classifier can therefore believe a draw is in-frame while the device has the
HUD capture RT bound. Session 30 turned that prose contract (`hud_capture.h:22`) into counters.

**The instrument refuted the diagnosis it was built to test.** With the redirect armed, the effect
fills read `effect=127010/0` - passes/stranded. They are NOT stranded; they genuinely reach the
frame. Two checks make that trustworthy rather than a false negative:

- **The self-refutation clause fired and passed:** `[hud] stranded-pass PROOF: bound rtv0
  resource=92DB3E64, our capture RT=92DB3E64 - the substitution belief is CORRECT`. The flag is a
  faithful reading of the device, not a guess.
- **A positive control proved the counter can fire:** under `vrcine postfx size` the same run
  produced 36140 stranded post-FX passes.

So routing is not why full-screen effects do not cover the view. What remains is the fill's own
extent, or the projection layer's FOV claim (which is outside `hud_capture.cpp` entirely and which
flat testing cannot measure at all).

### 6. The effect is TWO textureless 5-vertex fills per interval, drawn EVERY interval

`effectsInFrame` advances at exactly 2 per present interval, continuously, in ordinary gameplay
with no effect visible. So the fill is a permanent gameswf element whose colour/alpha changes, not
a draw that appears when an effect starts. `note_textureless_count` logs each COUNT once, so the
second draw was invisible in the log and this was never apparent before. Confirms the
`framedump_175024_q0/q1` reading (events 00806 and 00807, both `a=5 srv0=T-1`) live.

`effectsOverBound=0` at the test location: nothing textureless above the 8-vertex bound occurred
there. The 1493-vertex textureless draw the census recorded earlier is elsewhere in the game, and
under the old residual rule ("textureless and not 29 verts") it was being rendered into the eye
image. The effect test is now a positive vertex-count bound.

### 7. `vraim scanimpl` arg count MUST equal the target's `ret imm / 4`, and getting it wrong is loud

Verified with capstone against the shipped exe (first `ret` in each implementation):

| implementation | RVA | `ret` imm | `scanimpl` args |
|---|---|---|---|
| `AWeapon::InitiateDamage` | `0x226050` | 8 | **2** |
| `UAttackAbility::InitiateDamage` | `0x1BBD80` | 8 | **2** |
| `AWeapon::GetPerfectFireStart` | `0x226840` | 0xC | 3 |
| `UAttackAbility::GetPerfectFireStart` | `0x1BC220` | 0x10 | 4 |

The last two match the shipped detours' signatures exactly, which is what validates the method.

Passing `1` for either `InitiateDamage` produced a **`Run-Time Check Failure #0 - The value of ESP
was not properly saved across a function call`** modal dialog: the detour returned with the stack
4 bytes off. Two things worth knowing about that failure mode:

- **It produces NO crash dump.** RTC is a Debug-build compiler check, not an SEH fault, so it
  never reaches the crash handler and `%LOCALAPPDATA%\BioshockVR\crash\` stays empty. In a Release
  build the same mistake would corrupt the stack silently instead - the same shape as the
  session-29 `write_n` lesson: a check that only exists in Debug is not a safety net.
- **Force-killing the game while that modal dialog is up leaves the display mode unrestored.** The
  desktop did not come back until the user reset it. Prefer Abort on the dialog over
  `Stop-Process -Force`.

### 8. Harness facts

- **Weapon switching still cannot be driven flat.** All four D-pad directions were tried
  (`vrinput test press DU|DD|DL|DR`); `vraim weapon` reported `active='Shotgun'` throughout. The
  radial needs a human, so any per-weapon measurement needs the user to equip first.
- `vrinput test trig r|l 255 400` DOES drive a shot, and two pulls ~2 s apart are needed (the
  first switches hands - `XENON_RT = SwitchAndFireWeapon`).
- **`vraim probe on` + `vraim off` is a genuinely read-only measurement mode** and it held for a
  whole live play session: hooks installed, `ray_for()` refusing, `subs=0 skips=N`. Note the trap
  it does NOT survive: **pressing VR PRESET 1 re-arms `aim on` and `origin on`**
  (`camera.cpp:862-864`), which is what turned substitution back on mid-run here. Any read-only
  measurement has to be re-armed after a preset press.

## Session 30 part 2: THE WRENCH IS FIXED - the engine's own view pitch was frozen

Part 1 above closed the aim-seam lane by measurement (melee reaches neither fire-start seam).
This is the actual cause, found and fixed in-headset the same session.

### 1. The mechanism: two things that were each individually reasonable

**(a) Pitch kill freezes the engine's pitch rather than setting it.** Session 19 zeroes the
composed right-stick Y while the VR camera drives a gameplay view, so the stick cannot fight the
HMD for pitch. Its own comment already named the stake: *"a stick-pitched body drags the viewmodel
with it and aims the wrench's melee phantom at the body pitch instead of the hand."* But zeroing
an INPUT does not set the value - it means the engine's own view pitch can never change again.

**(b) The camera write is asymmetric, and only one half was ever noticed.**
`camera.cpp` (session 30 line numbers):

```cpp
int32_t gameYawUnits = rot->yaw;
rot->pitch = a.pitchRad * kRotUnitsPerRadian;   // ABSOLUTE from the head
rot->roll  = a.rollRad  * kRotUnitsPerRadian;   // ABSOLUTE from the head
rot->yaw   = gameYawUnits + residualUnits;      // RELATIVE to the engine's own
```

Yaw keeps the engine's value and adds the head residual on top, so the engine's yaw stays real.
Pitch DISCARDS the engine's value. Nothing reads it, nothing corrects it, and the rendered view is
the head's either way - so a wrong value there is completely invisible.

Together: the engine's view pitch parks at whatever it last held and stays there for the session,
and anything the engine aims for ITSELF uses that stale number.

### 2. The measurement

The `[b1r] camera:` heartbeat prints `rot` BEFORE the write above, so it reports the engine's own
belief. In-headset, over fifty seconds while the user turned freely:

```
rot=(49350 22991 0) -> (49350 32820 0) -> (49350 42651 0) -> (49350 53290 0)
```

Yaw moving, **pitch pinned at 49350 = -88.9 degrees. Straight down.**

Corroborated by the user with `vrhands off`, which returns the viewmodel to engine placement and
therefore makes the engine's aim visible: *"this revealed that the hands were pointing downwards -
hitting the wall it was hitting straight, but when I entered a fight it was hitting downwards ...
I saw the hits hitting the floor when I looked down while hitting with the hammer in a fight."*
The occasional kill was catching a leg on the way down.

Every part of the original report follows:

- **Wall:** you approach it facing level, so a frozen-near-level pitch connects.
- **In a fight:** the frozen value was steeply down, so swings went into the floor.
- **The opening rocks other players reported, with no combat:** rocks are on the floor. You look
  down at them.
- **Guns unaffected:** we substitute the whole fire ray, pitch included, at a seam melee lacks.

### 3. Two hypotheses this killed, both of them ours

- **Soft lock-on.** The user's own leading theory, tested by setting the radius ABSURDLY high
  instead of to zero: `exece set GamepadPlayerInput SoftLockOnRadius 5000` produced no perceptible
  difference from 0. So that write never reaches the live object and the whole lock-on suppression
  has been a no-op. **Note for any future engine SET: `-> HANDLED` proves only that `Exec`
  recognised the command.** `console_exec`'s FOutputDevice stub returns 0 from the engine's log
  filter specifically to suppress output, so a `set` that names a wrong class or property, or that
  writes a class default the live object never re-reads, logs exactly the same line as one that
  works. The reticle SET happens to work; do not generalise from it.
- **Positional head/pawn decoupling** (part 1's candidate 2). Right neighbourhood, wrong axis. It
  is pitch, not position, and the mechanism is ours rather than the engine's.

### 4. The fix: servo the pitch through the game's own input

Instead of `out.ry = 0`, feed a proportional term that steers the engine's pitch toward the
head's. The game layer publishes `head pitch - engine pitch` once per CalcView **before** the
overwrite (one line later the error is identically zero, which is exactly why nobody saw this),
and `xinput_bridge` turns it into a stick value.

Why this shape rather than writing the rotation directly:

- **It writes no engine memory.** None of the session-29 world-change or recycled-heap hazards
  apply, because the value travels through the game's own input path.
- **It inherits the game's own pitch clamps** instead of needing its own.
- **It is invisible.** The rendered pitch is overwritten from the head regardless, so the head
  still owns what you see; only the engine's internal belief catches up.
- **It fails open.** A stale publisher (world unload, drive off, menu) reverts to `ry = 0`, the
  pre-session-30 behaviour, with no special case.

Guards: 1.5 deg deadzone so the stick stops chattering once converged (a permanently nonzero look
axis is the kind of thing a game reads as "the player is looking around"); gain capped at ~24%
deflection so it can never out-run a real player's look, and so a wrong SIGN saturates somewhere
recoverable rather than slamming to the clamp. `vrinput pitchservo on|off|invert|status`.

**In-headset verdict: "it's working and I was able to hit him consistently."** Measured after:
the engine pitch moved from -88.9 deg to **-6.6 deg**.

### 5. Known residual, measured - do not treat this as exact

`err=4.3 deg stick=3876` at steady state. The servo converges to within a few degrees and then
stalls, because near convergence the proportional stick value falls under the **game's own** stick
deadzone and stops moving anything. So expect a residual of roughly 4-8 degrees, not zero. That is
inside melee tolerance (confirmed by consistent hits) but it is not perfect.

Closing it needs a minimum stick magnitude that clears the game's deadzone, which risks a limit
cycle - overshoot, reverse, buzz. Measure the game's actual deadzone before adding one.

### 6. The health and EVE bar fills are not full-screen effects

Session 29 routed textureless gameswf fills in-frame. Confirmed in-headset that this also sends
the **health and EVE bar COLOUR fills** into the eye image while their frames stay on the panel,
so the bars read as empty. They are textureless 5-vertex gameswf quads - identical to the effect
fill by every test the classifier can apply. A/B'd both ways by the user: untick restores the
colour, re-tick removes it.

**The counter had been saying so since the change shipped and was misread.** `effectsInFrame`
advances by exactly 2 per interval, every interval, with nothing on screen. Two bars. Part 1 of
this session recorded that as "the fill is always drawn and usually transparent".

And the user's description of the effect - *"either the size of the HUD or the size of the old
resolution"* - identifies the deeper error. **These draws are authored in gameswf STAGE space.**
Routing one in-frame cannot make it cover the eye; it makes it stage-sized in the middle of the
view. So session 29's fix could never have worked, and the open "effects are not full-screen" item
needs different GEOMETRY, not a different render target. Default is back to the panel.

## 2026-10-14 - The weapon's muzzle: a socket, and the engine call that places it

**Every player weapon starts its muzzle flash and tracer at a socket named `muzzle`** (the
UnrealScript corpus: each weapon class's OnFiredEffects AttachmentBone and the Tommy Gun's
TracerStartBone). It is a SOCKET, not a bone - the shotgun's own skeleton has three bones and no
muzzle (session 20 above) - so it lives in the weapon mesh instance's socket table (`+0xE8` names,
`+0xEC` count, `+0xF4` aliased bone, `+0x100` 48-byte offset; the same table rs14 found on the
Hands). Bone 44 is NOT a muzzle (`IKbindLhandDummy`, the census above), so the session-20 "muzzle
ray" direction is a barrel-ish axis at best.

**`AActor::GetBoneCoords` is `+0x544FA0`** (tools\ida\rs17_bone_coords.py,
rs18_socket_coords.py), the C++ behind `execGetBoneCoords` (+0x545090):
`FCoords* __thiscall (FCoords* out, FName name /* by value */, UBOOL bGetSocketCoords)`, `retn 10h`,
prologue `55 8B EC 83 E4 F8 83 EC 30 56 8B F1`. Its name lookup (`+0x3F4BD0`) first swaps a socket
name for the bone it aliases, then the SharedSkeletonData map (`+0x5F6500`) gives the index; with
the flag clear it returns that BONE's coords (no socket offset), with it set `+0x3F9D80` applies
the socket's own offset record together with the actor's location, draw scale and the
SkeletonInstance (`actor+0x3FC`, required non-null). The script signature is
`GetBoneCoords(name BoneName, optional bool bGetSocketCoords)` and the corpus passes `true` for
every socket. Early returns (no mesh instance at `+0x128`, a failed check through the mesh's
vtable `+0x120`) leave `out` UNWRITTEN - callers pre-fill it.

**Used by the barrel origin** (`muzzle.cpp`, `aim.cpp`): the held weapon (Hands.CurrentHoldable)
is asked for `muzzle` with the flag set on the game thread in CalcView. Because the held weapon
rides the hand bone (the socket write above), this is the drawn barrel. aim runs before hands in
CalcView, so the gun it reads was placed by the PREVIOUS frame's hand target; the socket is
expressed in that frame's ray (zero-roll frame, cm) and applied to this frame's fire-ray origin
(the laser draws that ray, below). **Not yet run in the game:**
whether the LOD check lets the call through every frame, and the offsets each weapon reports,
are the first run's questions (`vraim barrel` prints both).

**The barrel's direction (same day).** The same call returns the socket's X/Y/Z axes. The barrel is
the gun body's +X on every gun (see below; until #217 the axis nearest the aim ray was picked per weapon). It is kept in the untrimmed aim pose's own frame (roll included), so it turns with
the wrist exactly; the fire ray takes it (and so the laser, below). The per-weapon tilt/turn trims
are bypassed while it holds.

**The laser on the fire ray (same day, after the first headset look: the muzzle flash lined up,
the beam did not).** The laser no longer rebuilds its ray from the controller pose on the render
thread: BS1 hands core the fire ray's own two points - its origin (the muzzle) and its point at
the reticle distance - converted to XR the way the camera draws them, i.e. `game_point_to_xr`
of the point MINUS the head anchor (the camera is the pose map's head plus the head-offset
sliders, camera.cpp). The reticle now takes the same conversion; before, it skipped the anchor
(a few cm, invisible at reticle distance but not at the muzzle).

**The ray itself carries the head anchor (2026-12-26).** `ray_pose_from_xr` adds it to the origin, as mode 4 does
for the drawn hands. A gun's ray hid its absence, because the measured muzzle offset made up for it; the plasmid
ray has no muzzle, so its laser and its cast started the Height slider's worth below the hand (73 cm at Height 73).

**The barrel's direction comes from the gun body, not the socket (second headset look).** With
the laser on the fire ray, the beam started at the flash but its line was off the drawn barrel by
a different amount per weapon, while the run's log showed the socket axis chosen at 0.94-0.98 with
the calibrated aim ray on all three guns. A socket's rotation is authored for its effect, so the
direction now comes from `GetBoneCoords("muzzle", false)` - the same lookup without the socket
flag returns the BONE the socket hangs on, i.e. the gun body's own frame (+X along the barrel on
the shotgun's identity-ish skeleton, session 20). `vraim barrel src socket` switches back; the
first measurement per weapon logs which socket axis lies along the body's +X.

**The axis is fixed, not picked (#217).** Picking the axis nearest the fire ray fed on itself: the ray is locked to
the axis picked before, so a wrong pick matched its own ray and passed on to every gun drawn after it.
The simulator reproduced it by cancelling a pistol reload, which left the gun open: `+Z` was picked, 90 degrees off.
The body's +X was the barrel on the pistol, shotgun, machine gun, grenade launcher, crossbow and chemical thrower.

**The barrel at rest (#217, second cause).** The barrel is kept in the gun hand's controller frame.
While the other hand turns the gun, that turn is inside the measured value, so it is only good for the frame it was measured in.
The holds (recoil, a manual reload, a clip) kept the last measurement, whatever it was.
Letting go of a two-handed gun while shooting therefore froze the two-handed barrel: a tester's run had the laser up to 41 degrees off for 1.1 s and for 2.8 s, because the recoil lasts 600 ms past the last shot and the next burst extends it.
A reload within 150 ms of letting go, or straight after an equip, froze a gun still on its way for the whole reload.
Now each gun's barrel is recorded at rest: idle, in one hand, for 500 ms (an earlier idle frame stands in until then).
A hold uses that record.
A gun the other hand turns is measured every frame, in a reload too, until its 150 ms ease-out ends (`two_hand::drawn_turn`).
A gun never seen at rest is measured through a reload.
The record holds the muzzle in the aim pose's frame with its roll, so a wrist turned during a hold carries the origin along.
The decision is `barrel_hold.h`, tested by `tools\tests\barrel-hold-tests.cpp`.
When a hold goes back to the record from more than 3 degrees away, the log says so (`[aim] barrel: back to the gun's rest`).
Played in the headset on 2026-12-27 and accepted; that run's log holds no such line.

**The laser drawn into the eye images (third headset look: "still the same").** The run's log
had the body and socket axes 0.0 deg apart on every weapon - the direction source was never the
difference - so the remaining gap is between the room-space quads and the gun as rendered. The
laser and reticle are now drawn INTO each eye image (`laser_draw.cpp`): the fire ray's dots
projected through the camera that image was rendered with (the build's CalcView camera for a
native eye, the held eye's `p.target` for an AFW rebuild), after the AFW source copy so the beam
never becomes rebuild scenery. The gun is drawn through that same camera, so the two cannot part.
The XR quad laser (`fixedRay`) and dot stand down while it draws and return within 250 ms if it
stops (no stereo eye images, a resized output, a refused render target). F10 Aim > Aim laser, Advanced:
"Draw the laser in the game image" (default on). Offline: `gpu-test laser-draw` 7/7.
Core hides only its own quads with empty hands or in a scene, so `camera.cpp` hands the same verdict to `aim.cpp` (`set_aids_suppressed`) and the in-image laser is not built then.
No aids show while the hands are in a `Scripted` state (`hands_state`): a Little Sister's rescue (`ExorcisingGatherer`) plays on the player's own camera with the weapon still equipped, so neither the scene gate nor the empty-hands gate sees it.
With a gun + plasmid the left ray shows only while the second hands hold a plasmid (`second_hands::holds_plasmid`): before the first one that hand is empty.
It is hidden while that hand holds the gun together with the other one (`two_hand::held`), as nothing is cast from it then.
Every ray's aids also need the ray's end in view (`loadout::EndInView`): the engine trace's hit, or where the grenade arc lands, inside the headset's half angles, or inside the game image's when the F10 FOV makes it narrower.
Over the last quarter before that edge the laser and the reticle fade out, and they are gone at it.
The depth march's hit is not used for that, because it exists only while the laser is drawn.

**Hidden behind the scene, DLSS and AFW off too (2026-12-28, #141).**
The beam, dots and reticle are discarded per pixel where the image's linear view depth, viewmodel included, is nearer than the beam (tolerance 3 % + 2 uu).
An AFW held eye looks that depth up in the fresh eye's image, through the fresh camera.
With DLSS and AFW off the eye processor runs for the laser alone (`temporal::want_laser`): it copies the image and draws on it.
The XR quads stand down only while both eyes were drawn within 250 ms, so one failing eye cannot leave the beam in one eye only.
A 5 s log line counts laser draws per eye and SequentialReentry presents whose camera was not the newest expected.
Glass and water write no depth, so the beam shows over them.
Drawing inside the game's frame was rejected: that target is HDR (bloom, tonemap), has no motion vectors for DLSS, and the AFW rebuild would warp the beam as scenery.
Simulator: both eyes drawn with everything off and with DLAA + AFW, grenade launcher arc included. Headset not yet checked.

**The barrel is composed on the drawn hand, not read from the world (2026-12-28, #141, the gun laser trailed in the headset).**
A world read of the weapon's socket is 0-2 bone composes older than the pose it is compared with: in the simulator a 90 deg/s wrist turn put 0.95 deg into the barrel axis.
`muzzle = S * R * L` (`barrel_compose.h`, `tools\tests\barrel-compose-tests.cpp`):
- `S`, the grip socket (bone 43) in the world as each compose drew it (`bones::drawn_sockets`); the ray takes the newest scene-build one.
- `R`, the weapon actor's turn on that socket.
  It is seeded per weapon class (`kGripSeeds`, measured in the simulator), so a gun is composed from its first frame, moving or not.
  It is then measured once per gun against whichever recent compose the actor is within 0.3 uu of, and only while those composes agree within 0.5 deg.
- `L`, the muzzle and axis in the weapon actor's space (`muzzle::local`): the written pose of the bone the socket aliases (`+0xF4`) with the socket's offset (`+0x100`), or the engine's answer inverted through the actor when the size lane does not write the gun.
A shot's kick is composed too, one-handed as two-handed (2026-12-28): the laser and the shot follow the drawn barrel, so full-auto climbs with the kick.
This replaces the one-handed "shots leave along the barrel at rest" of "The barrel at rest"; the hold remains for the measured fallback.
The copy kept in the controller's frame (holds, rest) is updated only on the render view's CalcView, where the newest compose and the last ray are one controller pose.
When the composed barrel is unavailable the measured world read is used, and the log names the reason once per gun.
`vraim barrel trace on` logs both.
Simulator: 90 deg/s turns, weapon switches with the hand always moving and a two-handed grip kept the composed muzzle on the gun.

**The real cause (fourth look: the in-image laser sat exactly where the quads had).** The barrel
origin ADDED the per-weapon F10 origin sliders on top of the muzzle, as trims - and the tester's
weapons.ini holds old calibrations that moved the controller ray up to the drawn gun: Pistol
up +18.7 / right -2.1 cm, MachineGun +13.1 / -3.5, Shotgun +7.5 / -2.8. Every shot and the laser
therefore started that far above the barrel and ran parallel to it - a different amount per
weapon, the flash itself (at the socket) lined up. At the barrel the sliders are now bypassed, as
tilt/turn already were. The capture now records `fresh.ray` and `fresh.muzzle` per present for
checking a run against the drawn gun offline.


## 2026-12-18 - The grenade launcher's flight path (issue #72)

The aim dots and the beam follow the path the launcher's projectile really flies, for the ammo that is loaded.
Code: `src/game/bioshock1r/grenade_arc.h` (pure, host test `tools/tests/grenade-arc-tests.cpp`), sampled in `aim.cpp` and drawn by both laser paths: the in-image `laser_draw` and the XR quad layers (`LaserConfig::pathXr`, which only BS1 sets).

**Which ammo.** The loaded ammo is the holdable's `CurrentAmmoSelection` (`hands::current_holdable`, then `sound_engine::ammo_tag`).
While an ammo switch waits for its reload it reads empty, and the dots fall back to the straight ray.

**Launch speed.** From each ammo class's script defaults: frag grenade and proximity mine 2200 UU/s, RPG 1000 UU/s.
An upgrade can scale the launcher's speed by a percentage bonus (the projectile's init reads it); not modelled yet.

**Gravity.** All three projectiles are Havok bodies with the same `GravityModifier` default (0).
The pull is the level's `LevelInfo.HavokGravity`, in Havok units: the Telekinesis work found one Havok unit is 50 UU.
VRTest sets -15, so 750 UU/s².
The arc reads the level's value live (by property name) and falls back to 750 while the level is unreadable.
Measured in the simulator with proximity mines, which stick where they first touch: four shots into the far wall, about 1000 UU away, stuck 3 to 5 UU above the 750 path.
A 950 UU/s² path would have put them about 25 UU lower.
7-BossFight pulls with the same 750 UU/s² (issue #177, measured from the projectile's own speed, frame by frame).

**Havok's step and the frag grenade's damping (issue #177).** On 7-BossFight the path ended past where frag grenades came down.
Logging a projectile's `Location` and `Velocity` every frame showed why.
Havok moves it in fixed steps of 1/60 s: gravity first, then the speed is multiplied by (1 - damping / 60), then the move.
A frag grenade is damped by 1.0 per second; a proximity mine is not damped at all.
That fits every logged frame of a frag lob and a mine lob to 0.2 UU.
The damping comes with each projectile's Havok data class (the frag's `RPGTurretProjectileHavokData`, the mine's plain `ProjectileRigidBodyData`), not with the level: the script defaults leave `hkLinearDamping` at 0, so the frag's 1.0 must come from its data object in the package (not read there).
So the VRTest check, done with mines only, could not see it.
The damping costs a long frag lob a lot: one fired 23 degrees up came down about 1740 UU away, where the undamped path ran on for 4550 UU.
The projectile spawns at the start of the hand's aim ray and leaves along it at exactly 2200 UU/s, so neither the start nor the angle adds an error.
`grenade_arc.h` sums Havok's steps in closed form, with the damping per ammo type.
At a low frame rate Havok runs at most a few steps a frame (the simulator showed 3 to 5), so the game's flight slows down, but its shape stays the same.

**Where a frag grenade touches down.** A frag grenade's centre never comes closer than about 10 UU to the floor it lies on, so its body touches the floor while its centre is still 10 UU up.
On a shallow descent that is well short of where the centre would meet the floor: 50 UU at 12 degrees.
The path's chords are traced 10 UU below the centre for the frag grenade (0 for the mine, whose centre sticks on the surface), and the path ends at that lowered point, on the floor.
Four frag shots on 7-BossFight, 23 degrees up to 15 degrees down, came down 2 to 9 UU from the path's end, where the old path ended 40 to 3200 UU further on.
The grenade tumbles, so which part of it touches first varies; a few UU is as close as a fixed radius gets.

**The RPG flies straight.** Its gravity modifier is the same as the grenades', yet fired upward it exploded on the ceiling on the straight aim line (15.2 deg climb measured, 15.2 deg on the ray), not on the 750 UU/s² path that ended on the floor.
So it is listed as straight, and its dots stay on the plain ray.

**Where the path ends.** The path is sampled every 0.125 s for up to 3 s and cut at the first chord the engine's trace (`hand_contact::ray_hit_uu`) meets.
That is the first impact: a frag grenade bounces on from there (restitution 0.3; one shot came to rest about 110 UU further along the same heading before it went off), a mine sticks there.
The trace is a thin ray, while the projectile has a body, so a shot that grazes an edge can stop on it while the dots pass over it.

**Where the dots start.** Half a metre along the path, not 5 cm out as on the straight laser.
Both lasers are drawn over the finished image (the in-image pass after the frame, the XR quads in the compositor), so nothing can hide a dot behind the gun.
The launcher's barrel covers the first stretch of the path, and the dots there showed on top of it.

**A zero view rotation (fixed 2026-12-21, #162).** The fire seams tell their out-params apart by value, and an all-zero slot reads as unused.
A view looking exactly along +X with zero pitch (the simulator's start) gives an all-zero rotator, so only the hand origin was substituted and every shot flew along +X.
`substitute()` now treats an all-zero out-param B as the rotator, since B is the fire rotator in both the weapon and the ability signature.
`vraim arc` logs the current path: gravity, start, end, point count and length.

## 2026-12-26 - The wrench's hit box

The melee phantom is a box the wrench's tick places itself, so it can be aimed after all.

| What | RVA | Shape |
|---|---|---|
| `AWrench` tick | 0x235350 | thiscall, ret 8. For each step of the swing it samples the `PlayerCamera_WrenchSwingACollision` bone, multiplies it by the hands actor's LocalToWorld (pawn+0x724), then calls the two below |
| The overlap test | 0x234CD0 (`kWrenchHitBoxRva`) | thiscall(wrench, contact collector, `FMatrix*` boxToWorld, `FVector*` full extents), ret 12 |
| The hits | 0x234500 | thiscall(wrench, collector, view location, view rotation), ret 12. The collector's contacts: array at +8 (stride 0x10), count at +0xC |

Derivation: the native's name string `intAWrenchexecCreateCollisionPhantom` leads to the class, and the string
`PlayerCamera_WrenchSwingACollision` has one reader, the tick; the two callees were confirmed live by their arguments.

The box is about 182 x 46 x 20 UU (full extents; the test halves them) and stands about 100 UU ahead of the hands actor. That actor carries the
flat camera's location and the engine's own pitch, which the pitch servo leaves behind the head by design. With the
player's height offset at 33 UU the box measured against the rendered view:

| Head pitch | Box below the line of sight | Pitch error |
|---|---|---|
| level | 44 UU | 7.7 deg low |
| 25 down | 12 UU | 8.5 deg high |
| 20 up | 78 UU | 28.7 deg low |

`aim.cpp WrenchBoxDetour` carries the box from the hands actor's frame to the head's view, for a trigger swing and a
physical one alike. In the flat game the two frames are one, so that is the box's original place.
