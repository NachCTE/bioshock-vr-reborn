# BS1 engine notes - Scripted events

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Session 22 - scripted-camera scenes: the descent's real mechanism (measured flat)

The session-22 plan carried two hypotheses for the bathysphere descent
("no stereo + fisheye"): (a) scripted cameras bypass eventPlayerCalcView,
(b) our gfov-130 option write fisheyes a ~75-authored camera. **Both are
wrong for the descent** - measured on the crash-site save, vrstereo on,
clean boot, the ride replayed end to end:

- **CalcView keeps firing the whole ride** (heartbeat 150-1100 calls/s,
  camera loc walking the scripted track), and the view actor stays
  AShockPlayer - `[b1r] view state:` logs ZERO transitions across the
  descent, the pause menu, and the hack minigame (one boot-time
  menu/cutscene -> GAMEPLAY pair is the whole log). Strict-view and
  CalcView-staleness detectors both MISS this scene class.
- **The renderer consumes CalcView's camera even mid-scene**: the world
  pass's cb0 camera position matches the CalcView heartbeat loc to the UU
  (45542.2/-15444.8/-22293.4 vs 45543.1/-15447.8/-22293.4 at the same
  second). Eye offsets applied in CalcView DO reach the pixels - the
  "no stereo" percept is NOT missing disparity at the render level.
- **The scene renders its OWN FOV and ignores the option**: dump decode
  mid-ride shows ONE tangent cluster tanH=1.2800 tanV=0.7200 = 104.0 deg
  at 16:9 in BOTH eye windows while the option int reads 130 (fovaudit
  mid-ride: option=130, gfovWrite on). Control immediately after arrival:
  cluster 2.1445/1.2063 = exactly option 130 (the session-21
  rendered==option result holds for gameplay). The user's persisted
  option is itself 130, so "restore the saved option" can never fix a
  scene that does not read the option at all.
- **Root cause of both user percepts: the projection layer CLAIMS the
  option-derived FOV (130) over a 104-rendered image.** A 26-deg claim
  error warps geometry (the "fisheye") and mis-registers the two eyes'
  reprojection enough to break fusion (the "no stereo" percept) even
  though pixel-level disparity exists.

**The shipped detector (session 22): the live rendered-FOV watch**
(core/gfx/hud_capture.cpp): once per present interval the first
DSV-bound DrawIndexed's VS b0 head (80 bytes) is copied to a tiny staging
buffer (CopySubresourceRegion, async) and mapped on a LATER present with
DO_NOT_WAIT (zero stalls); tangents decode from the screen-ray block at
floats 12..18 (the session-21 layout decode-framedump.ps1 verifies
offline; both derivations must agree within 2% or the block is ignored).
`fov_mismatch()` = rendered-vs-option outside +-10%, 3-interval
hysteresis, transitions logged (`[hud] rendered-fov mismatch ON/off`) -
session-independent, so the descent is a fully flat-testable repro:
exactly one ON ~11 s after the lever pull (104.0 vs 130.0), live
`fovaudit live:` echoes 1.2799/0.7200 age 0 ms mid-ride, one off at
arrival. The cinematic quad fallback (openxr_runtime on_present_end)
keys on strict-false OR publish-staleness OR fov_mismatch; the first two
legs never fired during the descent and stay for menu-attract/true-bypass
scene classes.

Traps recorded: the descent ride creates a "Welcome to Rapture
(AutoSave)" at arrival that becomes the NEWEST save - CONTINUE stops
landing on the crash-site repro save after one replay (it drops to
second in the LOAD list). A save LOAD produced NO view-state transition
and NO fov-write OFF/ON churn (strict stayed true through the load
screen on this box).

### Session 22 part 2 - fullscreen-screen fingerprints and the per-kind routing

Dump ground truth for the three misrouted kinds (all `dumpframe full 2`,
clean boots, resource tables in the dumps):

- **Loading screen**: ~87 non-indexed gameswf draws (flush 0x7B8EB5 in
  every stack) straight onto the final LDR target, DSV bound but ZERO
  DrawIndexed in the interval - no world pass, no tonemap, nothing for
  the session-19 classifier to classify. Renders in-frame = full-FOV in
  the headset.
- **Hack minigame**: same family, measured 322 swf draws / 0 DrawIndexed
  (the intro board; the world pass is fully absent for the whole hack
  session even though the scene BUILD calls keep running - the build
  draws nothing). The user's "basically the same as the loading screen"
  was literally exact. The main menu is this family too (125 draws).
- **Alcohol-blur composite**: the SECOND non-indexed draw on the tonemap
  target (right after the tonemap), engine post path (no gameswf flush
  in its stack), sampling a BACKBUFFER-SIZED texture (1920x1080 RGBA8) -
  while every real HUD/flash draw samples 2048x2048 BC-compressed UI
  atlases or nothing. The pre-tonemap 480x270 blur pyramid runs on its
  own RTs and never touches the classifier.

Shipped discriminators (hud_capture.cpp): screen-only interval =
swf-draws >= 20 with no scene-vote leader (3-interval hysteresis,
`[hud] screen-only interval ON/off` transitions - flat instrument);
in-frame post effect = post-tonemap draw whose srv0 dimensions equal the
target's (srv desc cache, same 8-slot pattern as the RT desc cache).

During a hack the world pass stops on the frame the board first draws (281 gameswf draws), but CalcView keeps running and its verdict stays strict.
So only the screen-only interval brings the flat screen up, never a stale CalcView, and its hysteresis is what used to put the board over the whole view (2026-12-27).

Measured: postFx = 0 across normal gameplay (no false positives); the
pause menu contributes ~1/interval (its fullscreen dim layer sampling
the scene - correctly in-frame; the menu PANELS keep redirecting to the
quad). Loading screens fire exactly one ON/off pair per load (87 and
120-draw intervals measured on two different loads).

### Session 22 part 3 - the first-boot probe fix, virgin-install measured

compose_over now answers a FAILED slot-0 GetState with a neutral
CONNECTED pad (constant packet 1) even while vrinput is off. Virgin
boot (all inis + the old vrinput.on marker set aside): the main menu
shows NO pad glyphs before any pad input (prompts key on last-used
input, the session-9 model - the phantom pad alone does not flip them);
after `vrinput on` mid-session the IAT lane immediately polls at ~680
calls/s and a dpad press moves the UI (packet 1->3, the 2K-link prompt
flips to a pad glyph) - the restart is gone. The proxy-lane counter
STAYS at 6 by design (the Steam overlay swallows that lane post-boot;
it is not a poll-rate oracle). The marker machinery is deleted; the
orphan vrinput.on file on existing installs is inert.

### Session 22 round 2 - engine-cinematic letterbox (the plasmid FMV class)

The user's "Big Daddy plasmid FMV" report (black bars mid-view + camera
different from flat) is the ENGINE-CINEMATIC class, dump-decoded on their
prepared Gatherer's Garden save (the Electro Bolt injection sequence):

- The engine CLEARS the final target to opaque black (ClearRTV 0,0,0,1 -
  event immediately before the tonemap) and draws the tonemap as a
  vertically SHRUNKEN quad - full 1920x1080 viewport, shrunk GEOMETRY -
  leaving the top/bottom of the clear unpainted. The bars are therefore
  NOT draws (nothing to classify) and the band content is the FULL render
  anamorphically squeezed (the world pass renders normal full-frame at
  the option fov - the live watch read 130.0 exact, mismatch=0, through
  the whole sequence).
- CalcView keeps firing with strict GAMEPLAY and the AUTHORED camera
  choreography in loc/rot (heartbeat showed authored ROLL -7773..-8189
  during the wake-up shot). Pre-fix, the live head drive overwrote that
  choreography (the user's "camera was different than flat"), and the
  letterboxed frame projected across the whole claim (bars as floating
  bands).
- Sequence anatomy from the live transitions: letterbox ON (165/185 px
  of 1080) -> full-screen blackout (correctly rejected by the
  full-black guard: "top 1080") -> ON again (the balcony phase) -> ...
  The boot attract also letterboxes briefly (222/285 px) - caught and
  released cleanly.

Shipped: the LETTERBOX WATCH (hud_capture): three 1-px backbuffer columns
copied to a staging strip per present (async, DO_NOT_WAIT map - the
fov-watch pattern); a row is "bar" only if EXACTLY black (<=2/255) in all
three columns; >=4% height each side + rough symmetry + not-full-screen +
5-interval stability = letterbox, transitions logged. Consumers: the VR
runtime CROPS the submitted subImage (projection AND quad) to the band -
the compositor stretches it back to the claimed fov, which exactly
un-squeezes the anamorphic content (bars gone, geometry correct); the
camera adapter suspends the LIVE head drive while the letterbox holds
(authored camera plays, exactly the flat look - eye offsets still apply,
so the cinematic stays stereo).

**The scene's arms are placed at the game's camera, not at ours** (2026-12-27). While a
scripted hand animation runs, `Hands.UpdateLocation` puts the hands actor at the pawn's
view each tick and the syringe hangs from its hand bone. Our camera is that view plus the
head's offset, and the body transfer that normally eats the offset stands down for the
scene, so a head 30 cm off left the arms 30 cm behind. `SceneArms` (frame_context.h) adds
the same offset to the actor's Location for as long as the scripted window is open.

**A scene's arms end inside a headset's view** (2026-12-27). The animation is made for the
flat screen: its sleeves stop just past that screen's edge, open and with nothing behind
them. `scene_arms_compose` (bones.cpp) leaves the hands, the fingers and the syringe as the
game animated them and re-solves only the five sleeve bones of each arm, from the wrist to
the player's shoulders. The sleeve mesh has no cloth near the shoulder (in play the same gap
shows from about 55 degrees down), so a scene's arm starts 14 cm further back and 12 cm lower
than in play. The injection holds the hands up to 1.35 arm lengths from there, and arms that long
read as wrong in the headset: the hands actor comes back toward the body until 0.95 of the arm's
length reaches the further hand (`scene_pull`), and only what is left lengthens the sleeve. The
syringe and the effects hang on the hand bones and come along. The arc of lightning beside the
left hand is the game's own: `ElectricEquipArc` sits 10 units ahead and 10 aside of bone 6.

Harness trap (session 22, marker retirement fallout): nothing pre-arms
vrinput at boot anymore, and test presses only compose while vrinput is
ON - boot.ps1 now sends `vrinput on` before its A-press loop; any manual
boot flow must do the same.

### Session 22 round 3 - imageRect crop NEGATIVE, the unsqueeze blit

The first letterbox fix cropped the projection layer's subImage imageRect
to the band. IN-HEADSET NEGATIVE (user run, VDXR): the bars stayed
visible - the runtime did not honor the sub-rect on the projection layer
(the drive suspension from the same flag worked, so detection was live;
the crop simply had no visual effect). Replaced with a runtime-agnostic
mechanism: while the letterbox holds, the eye capture stretches the image
band across the full swapchain image ITSELF (blit::stretch_band - a
vs_stretch UV-remap variant of the proven fullscreen-triangle blit, band
sourced from a backbuffer-desc scratch copy; falls back to the plain
CopyResource on any failure). One-shot log: `xr: letterbox unsqueeze
live (band A..B of H)`. Covers projection AND quad modes at once (both
consume the captured image). Do not retry imageRect crops on VDXR.

### Session 22 round 4 - flash-native cinematics, the sampler feedback trap, scanner dormancy

- The round-3 "texture-less fills = bars" fingerprint was WRONG (one dump
  line over-generalized): rendering just those fills in-frame with their
  raw flash blend states blacked out scene content (the user's "can't see
  both hands" regression). Superseded by the correct-by-construction rule:
  while the letterbox holds, the WHOLE flash layer renders in-frame with
  native state - the frame cannot differ from flat (verified: mid-sequence
  flat screenshot is vanilla; authored hands + bars composed by the game) -
  and the unsqueeze crops the bars for the headset. The HUD panel stays
  empty for the duration (subtitles render in-frame like flat).
- SAMPLER FEEDBACK TRAP: the letterbox watch originally sampled the
  backbuffer at the present-detour TAIL - AFTER our own window HUD
  composite painted panel content into the bar rows. With a FOCUSED
  session the detector flapped off constantly and most captures reached
  the eyes unstretched (the "bars still there" headset negatives).
  letterbox_sample now runs at the detour HEAD: pure game pixels, before
  overlay/mirror/composite. Rule: any backbuffer-content DETECTOR must
  sample before our own writers.
- WEAPON-RESOLVER DORMANCY: on saves with no resolvable weapon (early
  game, wrench-only) the scan fallback still ran a multi-second full heap
  walk every ~2048 frames FOREVER (backoff reduced cadence, never
  stopped) - flat-felt as "the game freezes every couple of seconds";
  log signature: [b1r] APlayerWeapon scan ... chosen=00000000 on a ~5 s
  cadence with matching camera-heartbeat gaps. The scanner now goes fully
  dormant after 3 straight failures; the cheap rig/learned reads keep
  running and re-arm it. Verified: exactly 3 scans post-load, then a
  1.000 s heartbeat metronome.

## Session 64 (2026-08-22) - scripted EVENTS: three offsets ported from BRVR, and what re-derives them

**Source: the BRVR mod** (`docs/brvr-reference/BioshockVR/Game/GameState.cpp`,
its M7-S1/S4/S5/S6 banners). Everything below is BRVR's measurement, cited so it
is not re-derived from scratch, plus the checks this tree adds because a
carried-over offset is a guess until this build agrees with it.

**These are not cutscene signals.** The cutscene detector here is `wantCine` in
`src/core/vr/openxr_runtime.cpp` and it is already the stronger of the two mods'
- BRVR's own `docs/CONSOLIDATION.md` records that BRVR shipped exactly one
cutscene signal (the letterbox bar draw, `DrawHook_CutsceneBarsActive()`) and
**never wired a caller to it**, while that same draw is `bar_draw_active()` here,
consumed, and combined with four signals BRVR has none of. Nothing in the
cutscene path was touched. What was missing here is the *scripted sequence*
question: the world renders, the HUD may be up, and the game is moving the player
through an authored moment.

### hands+0x594 bit 2 - CurrentlyExecutingScriptedHandAnimationSequence

`Hands.uc` lines 80-82 are three consecutive bools, and UE2 packs consecutive
bools into one DWORD:

| bit | field |
|---|---|
| 0 | `bFinishedStateAnimations` |
| 1 | `AbilityHasBeenReleased` |
| 2 | `CurrentlyExecutingScriptedHandAnimationSequence` |

BRVR computed the DWORD's address by walking the field list from its proven
`+0x494`/`+0x498` anchor. **The walk is the weak link, not the bit.**

**MEASURED, BRVR M7-S1, 2026-08-10:** the bit set 0.8 s after the tester marked a
scripted scene starting and cleared 0.75 s before they marked it ending - both
inside reaction time on the marker key - and fired **exactly once** in six
minutes covering weapon fire, plasmid fire, four gene-machine opens, a Little
Sister rescue and walking. Zero false positives.

**WHAT IT DOES NOT COVER, measured in the same run:** the Little Sister **rescue**
and the **EVE injection** both leave this bit clear. They are Hands *states*
(`ExorcisingGatherer`, `InjectingEve`), a different mechanism. **A build in which
a rescue fires this signal has a wrong offset - it has not improved on BRVR.**
That is the sharpest single test of the port.

**FALSIFIED, BRVR M7-S3 - do not gate anything on bit 0.** It is
`bFinishedStateAnimations` and it looked perfect, but gating the arms on it
produced *opposite* failures in two scenes: arms hidden for the whole Little
Sister crawl, arms stuck visible and frozen on the plasmid balcony. `state
PlayingScriptedHandAnimation` has an **empty body** and never touches the flag,
so during the crawl it kept the `true` left over from the last weapon state.

### pawn+0x464 bit 1 - Pawn.bCannotFall (the bathysphere)

`Pawn.uc` line 46. Pawn's own fields start at the `AActor` base `0x450`; lines
13..44 are exactly 32 bools - one full DWORD at `+0x460` - so the next three
start a fresh one:

| offset | contents |
|---|---|
| `+0x460` | lines 13..44, thirty-two bools, one DWORD exactly |
| `+0x464` bit 0 | `ShouldNotTakeDamageOnNextLanding` |
| `+0x464` bit 1 | `bCannotFall` |
| `+0x464` bit 2 | `bUseHavokRigidBodyCapsuleCollisions` |

**THE ORACLE.** `ShockPlayer` defaults bit 2 **true**, and
`ActionEnableBathysphereModeForPlayer` clears it in the same call that sets bit
1. So entering a ride must flip **bit 1 up and bit 2 down in the same write** -
two bits moving in opposite directions at once is not something a wrong offset
produces by chance. Every edge logs both bits and says whether the oracle held,
so the offset can be confirmed or refuted straight out of the log.

It exists so the rotation comfort settings can **leave a ride alone**: a
bathysphere is not a scripted animation, so without this signal a rotation freeze
applies there too and the camera stops following the sphere. BRVR shipped that
exact bug for as long as the signal was missing, and could not fix it by level
name because the mod does not know what map it is on.

### controller+0x9E0 - ShockPlayerController.bIsForcingPlayerMove

`ShockPlayerController` pushes `NullInput` and then calls `StartForcePlayerMove`,
which **interpolates** the player into position and heading *before* the scripted
animation begins. Through that whole window the hands flag is still false.

**It could not be computed.** Six interface-typed fields (`ICanBeUsed`,
`ICanBeFocused`, `ICanBeHacked`) plus a `TArray` sit between the class base and
the flag, and interface size in this fork is unknown - an unknown that compounds
six times. BRVR found it by **differential probe** (M7-S5) and correlated it
across three events whose durations differ by 24x - 1.0 s ("went straight in"),
0.24 s (instant), 5.75 s ("the slewing") - each matching an independent tester
report. The flag drops 0.09 s after the scripted animation begins.

**Shape check, every read.** A lone bool is exactly 0 or 1. Anything else means a
stale pointer or a wrong offset, which is not hypothetical: BRVR caught its own
bathysphere read doing precisely that.

### The held window - ONE SCENE, ONE WINDOW

A scene raises the two signals **in sequence**: the forced move walks you into
place, then the scripted animation plays. They normally overlap, so nothing
downstream sees a gap.

**The order is not guaranteed.** BRVR measured the Little Sister crawl, 2026-08-11:

```
22:46:10.556  FORCEDMOVE: --- forced move done ---
22:46:10.557  SCRIPTED: aim released back to the player   <- the collapse
22:46:10.561  SCRIPTED: *** SCRIPTED ANIMATION BEGAN ***  <- 5 ms later
```

One frame at 231 CalcView/s. Its camera hook released the aim in it, re-armed its
base from an aim field that happened to read exactly (0,0), and the field sat
**18.6 deg off the pawn for the whole 58-second scene**. So the pair is held:
rises instantly, falls only after the hold with neither signal set. Held in the
producer, not the consumer, because consumers layer different policies on top.

### What re-derives all three here, rather than trusting them

The rule is that an offset carried between builds is a guess until this build
agrees with it. This tree has something BRVR did not - **`fname_text()`, FName
index resolved to text via `GNames`** - so the anchor check is stronger here than
the one BRVR had to settle for ("does this field *shape* like a name"):

1. **Object identity.** The hands actor's own `UObject` name (`+0x28` ->
   `fname_text`) must read `PlayerHands`. patterns.h already records that
   cross-check.
2. **The walk.** All four FName slots the same field walk produces - `+0x498`
   `HandsOffscreenAnimationName`, `+0x4B8` `InjectingEveAnimationName`, `+0x4D8`
   `ExorcisingGathererAnimationName`, `+0x558` `CurrentScriptedAnimationName` -
   must resolve to non-null text. Four points along the walk's length.
3. **The pawn.** `Hands.Base` at `hands+0x450` must pass
   `body::is_gameplay_view()`, i.e. carry `kShockPlayerVtableRva`.
4. **The bool.** `ctl+0x9E0` must read exactly 0 or 1.

Any failure logs loudly and holds **every** signal false. Nothing is gated on a
value the check cannot stand behind.

**MEASURED AND NOT KEPT, BRVR M7-S2:** `+0x558` read `None` (index 0) for an
entire run *including* throughout a scripted sequence. Animation-level naming
does not come from that field, and the index-comparison idea it was going to
enable is unproven. It is an anchor slot here and nothing more.

### The three invariants that came with the port

All three were bought expensively in BRVR (`docs/brvr-reference/docs/INVARIANTS.md`
- *Locomotion and the aim field*) and none of them should be relearned:

1. **Never write `Controller.Rotation` while a sequence is moving the player.**
   Three balcony falls entered far right, straight on and far left and all landed
   on the same spot with no write. With a heading substituted in, both
   straight-on runs landed badly wrong. **The write itself is the damage.**
2. **Never let the window break mid-scene.** A per-frame "are you still in
   control" predicate over the HUD threw one landing 3.7 m. That is what the hold
   exists for.
3. **Follow the camera alone, never the camera and the aim field.** They are not
   independent - the balcony's opening snap moves both by 41.03 deg/s, so
   following both applied it twice and the view finished a whole snap past the
   authored heading. The measurement that originally justified following both was
   a deg/s average over 67 seconds, **and a rate cannot see a one-frame spike.**

### Where the game's rotation actually reaches the player here - measured against this tree

Worth writing down because it is not what the BRVR port would suggest, and it
changed what the comfort work had to be.

During **ordinary VR gameplay** `camera.cpp` overwrites `rot->pitch` and
`rot->roll` **absolutely** from the head, and writes yaw as `gameYaw +
headResidual`. So the game's screen shake, weapon kick and auto-pan **already
never reach the player in pitch or roll** - that fell out of the head drive years
of sessions ago and nobody wrote it down. Only yaw passes through.

The authored rotation reaches the player in exactly one case: **when the head
drive does not run at all**, and CalcView's rotator passes through untouched.
That is a scripted or cinematic camera taking the view (and, incidentally, a
menu - which is why the comfort policy also requires a scene to be active).

**Consequence:** BRVR's `FreezeGameplayRotation`, which exists to kill shake and
kick during play, would be **largely redundant here** - the axes it targets are
already gone. What is left of it is a yaw latch, which is the risky axis (it
feeds `body::on_calcview` and the pawn's facing) for a much smaller prize. It was
deliberately not ported. `ScriptedRotationFollow`'s job, by contrast, lands
cleanly and is what shipped.

## Session 64 part 2 (2026-08-22) - the offsets confirmed, and PausePC.swf

### All three offsets CONFIRMED in a headset run

The part-1 build was diagnostic and the run settled every question it asked.

**The anchor resolved four real, semantically correct names**, which is a
stronger result than "four slots resolved":

```
scripted: anchor ok - PlayerHands confirmed, 4/4 name slots resolve
          (+0x498 'HandsDown', +0x4B8 'Eve_ArmJab',
           +0x4D8 'GathererSave_Heal', +0x558 'None')
```

`HandsOffscreenAnimationName` reads `HandsDown`, `InjectingEveAnimationName`
reads `Eve_ArmJab`, `ExorcisingGathererAnimationName` reads `GathererSave_Heal`.
Those are the right *meanings*, not just well-formed names, so the field walk
behind `hands+0x594` is standing exactly where the derivation says.

**The bathysphere two-bit oracle held on BOTH edges:**

```
23:07:19.626  bathysphere ON   (pawn+0x464 = 00000002, bCannotFall=1 havokCapsule=0 - oracle HOLDS)
23:08:14.929  bathysphere off  (pawn+0x464 = 00000004, bCannotFall=0 havokCapsule=1 - oracle HOLDS)
```

Bits 1 and 2 moving in opposite directions in the same write, both times. That is
not something a wrong offset produces by chance.

**The held window earned itself on the first run:**

```
23:11:25.323  forced move BEGAN
23:11:26.415  --- forced move done ---
23:11:26.424  *** SCRIPTED ANIMATION BEGAN ***
23:11:26.424  window bridged a 16 ms gap between the two signals
```

Nine milliseconds of daylight between the two signals - the exact defect BRVR
measured on the Little Sister crawl, reproduced here immediately. Without the
hold, anything reading the pair would have seen the scene end and restart.

`forced move` also bracketed the bathysphere boarding at 1.22 s (23:07:18.393 to
23:07:19.617), consistent with BRVR's 1.0 s "went straight in" measurement.

### PausePC.swf is on the movie stack during rides and scripted scenes

**The finding that fixed two reported defects at once.** `PausePC.swf` is not
only the pause menu: the game keeps it on the playing-movie stack for the whole
of a bathysphere ride and every scripted scene, at `(2 playing)` rather than the
`(1 playing)` seen at a real pause.

`screens::panel_screen_up()` matched it, that fed `publish_ui_pause(true)`, and
`uiPaused` is an unconditional term in core's `wantCine`:

```
23:07:56.892  screens: top = "..\FlashMovies\PausePC.swf" (2 playing) -> PANEL
23:07:56.928  xr: cinematic quad ON (strict=1 stale=0 fovMismatch=1 screenOnly=0 uiPaused=1)
23:08:14.929  screens: top = "..\FlashMovies\HUDRadial.swf" -> gameplay
23:08:14.929  scripted: bathysphere off              <- the same millisecond
```

Two user-visible consequences, reported independently and diagnosed as one cause:

1. **The ride rendered on a head-locked quad** - "a square that is headlocked
   with black behind it" - instead of in stereo.
2. **The head was dead during scripted scenes.** `cinematic_active()` also gates
   the head drive in `CalcViewDetour`, so `driveHead` was false and looking
   around did nothing: "you stay looking wherever the game wants you to look,
   which feels very bad".

**Two candidates ruled out rather than assumed.** `g_cineStereo` already defaults
**true**, so the `fovMm && !stereoCine` term contributes nothing even though the
scripted camera genuinely renders 80 deg against a claimed 100. And `screen-only`
engaged 5 s *after* the quad (23:08:02 vs 23:07:56), so it is downstream of the
quad rather than a trigger. **`uiPaused` was the sole cause.**

The fix is one gate in the adapter: a panel screen is only a UI pause when no
scripted window is open and no bathysphere ride is running. At a real pause menu
neither signal is set, so that path is untouched; hack/loading/FMV screens arrive
through `screen_only()` and are untouched too.

### Writing the aim field during a forced move throws the landing

**Measured from a headset 2026-08-23, as a clean pair.** In a scripted event,
looking around with the head and right stick landed the player "way off" the
intended spot; holding head and stick completely still landed "in the exact right
spot". Same scene, same build, one variable.

`ctl+0x1E4` (`kActorViewDirOffset`, `Controller.Rotation`) is what a forced move
steers by, and it is the same field `body.cpp`'s transfer writes every frame to
keep the pawn's yaw under the player's head. So looking around re-aims the
interpolation the game is running.

**This is BRVR graveyard entry 16 reproduced**: *"A forced move steers by nothing
of ours - three balcony falls entered far right, straight on and far left all
landed on the same spot. The write itself is the damage."*

**Why it only appeared in s64.** Part 2's `PausePC.swf` fix made the head drive
live during scripted scenes, deliberately, so the player could look around
instead of being pinned. That made `vrDriving` true inside a scene for the first
time - which switched the body transfer on inside them too. One fix, two
consequences, and only the intended one was considered.

**The gate uses the HELD window, not the raw signal.** Entry 16's second half:
*"never let the window break mid-scene - a per-frame 'are you still in control'
predicate over the HUD did exactly that and threw one landing 3.7 m."*
`scripted_window()` bridged a real 16 ms gap on its first run here. The
bathysphere is included for the same reason with a different mover.

**No turn-axis kill goes with it.** Graveyard entry 12: zeroing `sThumbRX` freezes
`Controller.Rotation`, which forced-move sequences steer by, and the opening
bathysphere walked into the back wall. This repo has never zeroed it and must not
start.

#### What the probe proved on the way, and it matters architecturally

BRVR's `WalkDriftProbe`, ported as `vrbody walkprobe`, logged `pub -0.0` and
`camYaw == pawnYaw` on **all 25 samples** of a normal walking run. The
head-relative *stick rotation* lane is therefore inert in ordinary play: the body
transfer keeps the pawn glued to the camera, so the angle it would rotate by is
always zero.

**The two mods take opposite routes to the same feature.** BRVR redirects walking
by rotating the movement *stick* and never writes the aim field - `walk =
aimFieldYaw + stickAngle + R` - which leaves aim, the weapon trace and
forced-move sequences untouched by construction. This mod writes the field and
treats the stick rotation as a correction that measurement shows never fires.
**That difference is precisely why BS1 had a scripted-landing bug BRVR does not.**
Gating the write fixes the symptom; the architectural difference is worth
remembering before the next feature is built on the field write.

A consequence worth writing down so it is not re-derived: **`moveYawSign` is not
the walking-direction lever it looks like.** It scales a value that is almost
always zero. It was flipped in a headset and changed nothing, which is the
expected result, not evidence about the sign.

### The arms during a scene: MOTION answers what the flag cannot

**s64 round 7/8, 2026-08-23.** The arm hide's first predicate was
`scripted_window() && !scripted_anim()` - hide while the game is walking you into
position, show the moment an authored animation starts. It never fired once, and
the log shows it was **right not to**:

```
02:37:24.155  scripted: *** SCRIPTED ANIMATION BEGAN ***  (hands+0x594 = 00000006)
02:37:24.163  scripted: forced move BEGAN                 (ctl+0x9E0 = 1)
```

The animation flag was already true on the FIRST frame of the window, so
`!scripted_anim()` was false throughout and the arms stayed up. **The mechanism
was never the problem; the question was.** `hands+0x594` bit 2 answers *"is a
scripted sequence running"*, and a scene holds a pose for seconds in the middle
of one with the bit high the whole time. *"Do the hands have anything to do right
now"* is a different question and no flag on this actor answers it - BRVR reached
the same place from the other side and records `bFinishedStateAnimations` as
falsified for precisely this (see the M7-S3 note above).

**So measure the rig instead.** `bones::hand_motion()` differences one wrist's
component-space `hkQsTransform` against the previous CalcView:

```
raw = |dp| + (1 - |dot(q, qPrev)|) * 50
smoothed = max(raw, smoothed * 0.90)      // peak-hold with decay
```

- **Component space is what makes it honest.** The whole rig actor tracks the
  camera every frame, so a world-space measurement reads "moving" constantly.
  Only animation registers in the bone array's own frame.
- **The `* 50` is arbitrary by construction** and must not be read as a
  measurement. It only makes a small rotation comparable to a small translation.
  The threshold is meaningful *only* against it, which is why the raw and
  smoothed values are logged at 2 Hz inside a window rather than a constant being
  shipped and trusted.
- **The quaternion term is not optional.** A wrist can rotate in place without
  its position moving at all, so `|dp|` alone misses a whole class of animation.

**WHICH BONE, AND WHY IT CANNOT BE A CONSTANT.** A wrist *we* are writing reports
our own rigid transform - bit-for-bit identical every frame while the controller
is still, so the delta is not merely small, it is exactly zero. So sample the
wrist of a cluster the drive is **not** writing: bone 27 (right) when the right
cluster is free, else bone 6 (left), else **-1 meaning "cannot answer"**.

BRVR paid for this the hard way: 189 and 223 consecutive `raw 0.0000` samples in
two runs with the arms hidden for a whole scene, because its gate sampled bone 27
while a plasmid put the weapon in the left hand and the free-hand drive was
writing 27-44. **A run of exact zeros is only interpretable if you know which
bone produced it**, which is why the bone index is in our log line.

**-1 ROUTES TO ARMS VISIBLE.** The failure on record is arms hidden for a whole
scene; there is no matching record of arms shown for one frame. Fail toward the
one nobody has complained about.

**One local difference from BRVR, and it matters.** Its `HideBone` pins each
collapsed bone at *that cluster's own wrist*, so the wrist write is a no-op and a
hidden hand still carries the engine's pose on the one bone the gate reads. Ours
pins every collapsed bone at the **driven target** (`bones.cpp`, the
hide-inactive block), so a collapsed cluster is **not** honest here and counts as
written. Same rule, different reason - `g_clWritten[]` is set for both the driven
hand and the collapsed one.

#### Two of BRVR's constraints do not apply here, and the reasons are the point

1. **BRVR had to release its weapon cluster immediately before measuring**,
   because C1 let both clusters be driven inside a scripted window and there was
   then no engine-owned wrist. Here the scripted gate calls `bones::release()`
   (`hands.cpp`), which stands the *whole* drive down and hands the skeleton back
   - so on a scripted frame neither cluster is ours and bone 27 is always
   available. The blind guard is a backstop, not a load-bearing part.

2. **BRVR could not hide by bone while measuring by bone.** Its collapse cleared
   the skeleton's dirty byte, the engine stopped re-evaluating the whole array,
   the sampled bone froze, and a scene that started hidden stayed hidden forever
   while one that started animating stayed visible - a bistable latch.

#### FINAL, and it inverts what this section said for three rounds

**`DrawScale3D` IS NOT A SAFE HIDE HERE.** Measured 2026-08-23 with a read-only
whole-array probe, which is the only measurement in this arc that was never
confounded by the gate it was testing:

| | samples | bones moving |
|---|---|---|
| actor at `0.0001` | **293** | **0 of 47, every one** |
| actor at full scale | 183 | 21-47 on 116 of them |

Scaling the actor down takes it out of whatever the engine animates, so the whole
bone array freezes - not one bone, all of them. The motion gate reads that array
to decide when the arms come back, so hiding that way is a one-way door.
**BRVR's `ArmHide.h` says the opposite and is correct for BRVR; it does not hold
in this build, and three separate workarounds** (re-flagging the dirty byte every
frame, a timed re-check, discarding readings taken across the frozen gap) **all
failed, each in a new direction, because none addressed the freeze itself.**

**What works: collapse the BONES and leave the actor at full `DrawScale3D`.** The
actor stays in the render set, the engine keeps animating it, the array stays
live, and the signal is honest with no re-check machinery at all. Three things
are load-bearing and each cost a headset cycle to find:

1. **Write POSITION and SCALE, not scale alone.** A zero-scale bone still renders
   as a degenerate polygon *at its own position* - reported as "a strange looking
   small black polygon where both the right and left arm are supposed to be".
   Everything goes to a single point far below the actor. The session-19
   inactive-hand hide has always written both, for exactly this reason.
2. **Every bone, not just the clusters and sleeves.** Collapsing 44 of 47 leaves
   the root and spine at full scale, which is another way for geometry to survive.
3. **READING BEFORE WRITING IS NOT ENOUGH.** CalcView runs at 118-240/s against an
   animation tick well below that, so on many calls the bone still holds *our own
   collapse* - and differencing that produces a 5000-unit spike that reads as
   violent motion, trips the hold and pins the arms up permanently. The sampler
   must recognise its own write (bit-for-bit; we wrote the value) and report it as
   **stale**: not motion, not stillness, no new information. One real sample per
   engine tick is the correct rate anyway.

The weapon-attach bone still hides by translation and never by scale - session
16's divide-by-chain-scale is unchanged by any of this.

> **The generalised rule, and it is the reusable part:** *you cannot hide a thing
> from the renderer and keep measuring what the renderer drives.* BRVR wrote its
> version about the dirty byte; the real constraint is the render set, and actor
> scale is inside it while bone scale is not.

**The general shape, worth more than the feature:** a predicate can be a faithful
reading of a real engine flag and still answer the wrong question. Round 7's log
did not show a broken mechanism; it showed the mechanism working perfectly on a
question nobody wanted asked.

#### The `DrawScale3D` offset itself, kept after the constant was deleted

`kActorDrawScale3DOffset` was removed from `patterns.h` in the PR-51 review pass
(VOID, 2026-08-23): once the hide moved to the bones it had no reader anywhere in
`src/`, and its own comment still asserted the claim the table above falsified.
The derivation is preserved here because deriving it again is not free, and
because the neighbouring scalar is the trap:

| field | offset | what it is |
|---|---|---|
| `DrawScale` (scalar) | `+0x2AC` | written by `AActor::SetDrawScale` (`0x375830`). **Geometry-inert on the rig actor** - session 63: "rig-actor DrawScale does not size geometry; weapon-actor DrawScale does" |
| `DrawScale3D` (X/Y/Z floats) | `+0x2B0` | immediately after the scalar. The field BRVR hides arms with (`Hands/ArmHide.cpp`, `kDrawScale3DOff`) |

The layout is the ordinary Unreal shape - a scalar scale followed by a per-axis
vector - which is exactly why the two get confused; s64 wasted a build hiding the
arms with `+0x2AC` before finding that out. Either one needs the dirty protocol
(`kActorDirtyFlagsOffset |= 0x10`, `kActorRenderRevOffset++`,
`kActorDirtyByteOffset = 0`); a raw field poke without it is invisible.

**And if anything ever revives `+0x2B0`: NEVER WRITE EXACT ZERO.** The attach path
inverse-decomposes chain scale (session 16), the same division that makes bone 43
untouchable. That warning is about the write, not about the hide, and it survives
the falsification above intact.


### The viewmodel desync: it is the RENDER LOCK, and it was switched off

**BRVR HANDOFF_11 section 4.2 settles this, and supersedes HANDOFF_9 6.4.**
Chasing 6.4 - "write the weapon actor's own transform" - is a dead end that BRVR
already walked. HANDOFF_11 4.3(c):

> The rendered weapon follows a **skeletal attachment matrix**, not the weapon
> actor's top-level transform. That is why per-weapon grip offsets drift and why
> nine hand-tuned slots are needed at all. The prior-art notes state plainly that
> direct actor positioning was insufficient for this exact reason.

Measured here independently before reading it: the weapon actor's Location sits
10-16 UU off the bone we pivot about, does not rotate with that bone, and does
not track it under translation either. Same conclusion, arrived at the slow way.
**This repo already implements 4.3(c)** - bones.cpp's rigid cluster write IS
`newBonePos = targetAnchorPos + targetRot * (refBonePos - refAnchorPos)`.

**What 4.2 says the answer actually is:**

> Prior art does not use a formula. It computes a **render-lock correction** -
> lateral and depth corrections for the hand anchor derived from *captured
> renderer state*, failing soft to the uncorrected pose when that state isn't
> fresh. That is the answer. The foreground projection's effect on a world-space
> placement is a function of live renderer state, not of two FOV numbers. **You
> have to read it, not derive it.**

That is `render_lock_delta()` in bones.cpp, line for line: it reads the live
world tanH from `hfov_option_ptr()`, projects the target through the live camera
rotator to NDC, derives a lateral and a depth correction, and returns false -
failing soft - when the capture is not fresh.

**It defaults to OFF** (`g_renderLock{0}`), and a live run measured
`render lock: off |delta|=0.00 UU gain=0.90 dgain=0.90 solves=0 skips=0`.

**And its precondition only became true in session 28.** The function's own
comment says the correction assumes the lens ratio `k` collapses to 1 - which
was true only at 16:9. The shipped 0.75 match constant left the fg lens
1.7778/aspect narrower than the world everywhere else, so at this square
backbuffer `k` was really 1.78 while the code assumed 1, and the correction was
mis-scaled by that factor. Session 28 fixed the constant to `(4/3)*(H/W)`;
measured this session as `k=1.381818`, fg 117.5 deg, the two lenses agreeing on
the vertical to 0.071%. So the render lock's assumption holds NOW and did not
before - which is the likeliest reason it was left off.

**The test is a config change, not a build** (BRVR rule 6, "config bisection
beats commit bisection"): F10 -> bones -> `lock ABS (true position)`, or
`vrbones lock 1`. `vrbones lock diff` is the head-split-cancel-only variant, and
`vrbones lockgain <0..2>` / `lockdepthgain` tune it. Watch `solves` climb and
`skips` stay near zero in `vrbones status`.

**What this predicts.** If the render lock is the answer, the per-weapon grip
offset and model trim added earlier this branch become unnecessary rather than
merely untuned - which is the "weapons correct by default" outcome asked for,
and matches HANDOFF_11's account of why nine hand-tuned slots were ever needed.


#### TESTED 2026-08-25: all three lock modes desync identically - because the lock REFUSES ITS OWN ANSWER

Headset test, ABS / DIFF / off, all three the same. That reads as "the render
lock is not the fix" and it is not what happened. The log:

```
[bones] lock: refusing outsized delta (lat 30.0 depth -15.0)
```

`render_lock_delta` armed, projected, produced a correction, and then
`bones.cpp`'s own sanity guard threw it away:

```cpp
if (latMag > 30.0f || dDepth < -120.0f || dDepth > 120.0f)   // refuse
```

The lateral term hit the 30 UU ceiling, so `ptc` was never nudged and all three
modes collapsed to the uncorrected pose. **The A/B measured nothing.** (HANDOFF_7
rule 11: check whether the test was valid before believing the result.)

**The real question is now sharp: is a 30 cm lateral correction plausible?**

- If **yes**, the guard is simply too tight for this configuration and the fix is
  to widen it - but 30 cm is enormous for a viewmodel nudge, so this is the less
  likely branch.
- If **no**, the correction is mis-scaled and the guard is doing its job. That
  points back at `render_lock_delta`'s inputs: it takes world `tanH` from
  `hfov_option_ptr()` and projects through `ctx.cam*`. Session 28 fixed the
  lens-ratio assumption (`k` really is ~1 now, measured `k=1.381818`, fg 117.5,
  lenses agreeing to 0.071%), so the remaining suspects are the NDC projection in
  `world_ndc` and the depth term, not the lens.

**Next session starts here**, and it is a measurement, not a guess: log the raw
`dLat` / `dDepth` alongside the NDC the correction was derived from, hold the
controller still at a known pose, and see whether the 30 UU is a stable bias or
noise. A stable bias of that size with the lenses matched means the projection
model is wrong somewhere specific, and that is findable.

Do NOT widen the guard first. It would apply a correction nobody has shown to be
correct, on a path that already moves the whole cluster.

#### CORRECTION 2026-08-25 (s66): "lat 30.0" was never a measurement of the correction

Re-reading the s65 headset log rather than the one line quoted from it. The run
left **three** refusals, not one:

```
[14:43:55.383] [bones] lock: refusing outsized delta (lat 64.8 depth -4.1)
[14:44:10.335] [bones] lock: refusing outsized delta (lat 30.0 depth -16.6)
[14:44:21.346] [bones] lock: refusing outsized delta (lat 30.0 depth -15.0)
```

**That line only prints when `latMag > 30.0f`, so the sample is censored from
below at exactly the number we were treating as the finding.** "Is a 30 cm
lateral correction plausible?" is the wrong question - 30.0 is the guard's own
threshold showing through a filter that can never report anything smaller. The
one uncensored number in the set is the **64.8**, more than twice it.

The camera is stationary across all three (`loc=(-37382.0 518.1 7779.3)` in
every one), so what separates them is orientation: `rot=(64064 65158 0)` at
64.8 against `(1452 63974 0)` and `(1194 64160 0)` at the two 30.0 readings.
The two near-identical poses give near-identical `lat`, so the term is
deterministic and pose-stable - and roughly 10 deg of pitch more than doubles
it. **Strong pose dependence under a stationary camera is the shape of the
finding**, and neither the magnitude nor its cause can be read off a censored
log line.

Also true of that run, and worth knowing before repeating it: `[tlm] lock`
never fired once (`vrbones telemetry on` was never issued), and no `render
lock` command line appears at all - the lock was armed from the F10 radio,
which does not log. There is no other lock data in the run.

#### The s66 instrument: `vrbones lockprobe`, and the terms that decensor this

`render_lock_delta` now computes four diagnostic terms beside the existing
ones. All read-only; none of them feed the guard or the correction.

| Term | What it is | Why |
|---|---|---|
| `nat=(x y)` | where the fg model says `ptc` renders TODAY, in NDC | the model's own answer, to set against the world's |
| `dndc=(x y)` | `tgt - nat` | dimensionless, so it survives every depth and UU scale factor. Its two axes name the suspect: X -> `tanH` / the right basis, Y -> `live_inv_aspect` / `invTanVFg` |
| `latP` | the lateral correction solved at CONSTANT depth (`wNat`, not `w*`) | `lat` is the component of the FULL delta perpendicular to the fg forward, so it also carries the sideways shadow any depth move casts on an off-axis anchor - a point at NDC n sits `n*tan(fov/2)*w` off axis, so changing w by `depth` moves it sideways for free (~9 UU at the observed depth -15 and a half-screen anchor). `latP` is the honest lateral term; `lat` is not. `-1` means unsolvable, which is not `0` |
| `split` | camera yaw minus actor yaw, degrees | the head-split the lock exists to cancel. A correction that does not scale with this is not doing its job, whatever its magnitude |

`vrbones lockprobe on|off` runs the solve **for its numbers with the lock still
off** - the apply stays gated on the lock mode alone, so a probe can never move
a bone. That is what makes the s65 A/B repeatable without arming a correction
nobody has shown to be correct. It needs `vrbones telemetry on` for the lines
(the probe command says so when telemetry is off), and `vrbones status` reads
`+PROBE (measure only)` while it is armed.

**Read `k` first.** Under the session-28 lens match `k` collapses to 1 by
construction (`invTanHFg = 1/tanH`). If the log shows ~2.06 instead,
`fg_fov_match_active()` was false, the legacy 60-deg constants were used, and
every downstream number is mis-scaled for that reason alone - nothing else in
the run means anything until that reads ~1.00.

**Decision rule, written before the run:**

| Observation | Verdict |
|---|---|
| `latP` small (<=3 UU) and `dndc` ~ 0 | model and world agree laterally; `lat` is the depth move's shadow, and the guard is gating the wrong quantity |
| `latP` large and stable at a fixed pose | the model genuinely disagrees; mis-scaled, and `dndc`'s larger axis names the term |
| `latP` swings frame to frame at a fixed pose | unstable input (hand sway, per-eye vs mono `ctx.cam*`), not a scale error |
| `latP` does not scale with `split` | the lock is not cancelling what it exists to cancel - refuted regardless of magnitude |

Baseline to compare against: the session-21 `simhead` sweep recorded above
(`lat` 1.04-11.59 with the yaw transfer off, 4.50-4.96 with it on). The run
must be at the headset's own viewport - the s65 log reads `backbuffer 2750x2850
aspect 0.96491`, `WORLD tanH=1.191754 tanV=1.235090 (hfov 100.00 deg)` -
because `live_inv_aspect()` feeds both `world_ndc`'s `tanV` and `invTanVFg`,
and a 16:9 run would answer a different question.

**NOT RUN YET.** The instrument is built and installed; the sweep is the next
thing that happens.

### RETRACTION: the game's yaw DOES reach the camera during gameplay

Part 1 recorded that the head drive overwrites `rot->pitch` and `rot->roll`
absolutely, concluded that shake and the auto-pan therefore never reach the
player, and left BRVR's `FreezeGameplayRotation` deliberately unported as
"largely redundant here".

**That conclusion was wrong, and a headset run refuted it.** The measurement it
rested on was correct but incomplete: yaw is not overwritten.

```cpp
rot->yaw = gameYawUnits + residualUnits;   // camera.cpp
```

`gameYawUnits` is the engine's own value, so everything the game puts into yaw
arrives untouched. Reported 2026-08-22: *"I am getting screenshake with world
events and its making me look at groups of enemies that the game normally turns
you to."* Screenshake reads as horizontal because horizontal is the only axis
left.

**The lesson worth keeping:** "two of the three axes are discarded" is not "the
feature is redundant". The one surviving axis was the one the complaint was
about. A per-axis audit needs a per-axis conclusion.

The freeze now ships, absorbing the game's yaw *delta* into an offset rather than
clamping the value, so the view declines to be turned instead of snapping. It
excludes itself while the turn stick is off centre, during a scripted window, and
during a bathysphere ride - the last of which is only possible because part 1's
signal exists, and is the bug BRVR shipped for as long as its own signal was
missing.

**Known trade, accepted deliberately (user's call):** the filter is camera-only.
Aim and body still turn with the game, so the crosshair can sit off centre after
a large shake. The offset is bounded at 60 deg and says so in the log if it ever
reaches that, because an unbounded offset is an unbounded divergence between
where you are looking and where the pawn is facing.

**The held offset must be dropped for a Little Sister (2026-12-31, #393).**
The offset is held until something clears it, and in play the controller-driven hands hide it.
The rescue and the harvest play the game's own hands at the game's heading, so an offset of up to 60 deg showed them and her to the side.
Neither raises a scripted window, so `update_freeze` reads the hands state (`ExorcisingGatherer`, `UsingGathererTool`) and clears the offset.
The EVE injection plays the game's hands too and still keeps the offset.

### Turning yourself during a scripted scene

A scripted sequence pushes `NullInput`, so the game discards stick input and a
turn routed through the game does nothing. Ported from BRVR's `ScriptedManualYaw`
as a mod-side accumulator applied to the **camera only**.

It is never written into `Controller.Rotation`. That is BRVR's invariant 1 and it
was expensive: three balcony falls entered far right, straight on and far left
and all landed on the same spot with no write, while a substituted heading put
both straight-on runs badly wrong. **The write itself is the damage.**

### The both-edges rule, and a third door it came through

BRVR's rule is that a reference latched inside a scripted window must be dropped
on **both** edges, or the second scene of a session differences against a value
left over from the end of the first ("first almost perfect, second way off").

That applies here to the scripted-turn accumulator and the freeze reference, and
both are reset on the window's rising and falling edge. But there is a third gap
BRVR did not have: **the freeze filter only runs while the head drive runs.** A
menu, a cutscene or a scripted camera stops calling it entirely, so the yaw it
would difference against on the way back out is from before the scene - and
absorbing that delta would swallow the entire turn the scene just made. The
filter therefore re-arms whenever more than 250 ms has passed since its last
call, with dt as the witness that it was not being called.

## Session 64 part 3 (2026-08-23) - the bathysphere and Big Daddy runs, and two traps in the instrument

The two scenes s64 had never been run against were both verified in a headset,
and both passed. What is worth keeping is not the pass - it is the two ways the
instrument lied on the way there, because the instrument is now stripped and
cannot explain itself.

### The bathysphere: what actually carries the ride

The window covers the **boarding forced-move only** and then closes; the ride
itself is carried by `bathysphere()` (`pawn+0x464` bit 1), not by
`scripted_window()`. Measured:

```
16:15:05.517  body transfer STANDS DOWN        <- window opens (forced move)
16:15:06.877  bathysphere ON   (pawn+0x464 = 00000002, bCannotFall=1 havokCapsule=0 - oracle HOLDS)
16:15:07.014  last motion sample               <- window closes, 70 s of ride still to go
16:15:42.175  panel screen up during a bathysphere ride - NOT treating it as a UI pause
16:16:18.389  bathysphere off  (pawn+0x464 = 00000004, bCannotFall=0 havokCapsule=1 - oracle HOLDS)
16:16:18.568  body transfer resumes
```

The oracle held on both edges a second time, on a different ride from part 2's.

**This is why the consumers are `scripted_window() || bathysphere()` and not the
window alone** (`body.cpp:492`, `camera.cpp:2091`). The panel gate firing at
16:15:42 - 35 s after the window shut - is the whole design working. A future
session that sees "no window samples during the ride" and reaches for graveyard
entry 12 is reading a correct measurement and drawing the wrong conclusion.

The black square ~60 s into the descent is still there and is NOT this:

```
16:16:07.422  cinematic quad ON (strict=1 stale=1 fovMismatch=1 screenOnly=1 uiPaused=0)
```

`uiPaused=0` - the part-2 gate held. It is the `stale=1` term (CalcView stops
being called across the arrival and map transition), which is session 22's
finding and needs a render-side answer of its own.

### TRAP 1: a pause menu opened mid-scene makes the STALE watchdog cry wolf

The watchdog s64 added said, in words, "the gate is frozen; the hide mechanism is
the problem, not the threshold" - and it was written precisely so a later session
would trust it and not tune numbers. It fired once, and it was **wrong**:

```
16:18:51.888  screens: top = "..\FlashMovies\PausePC.swf" (2 playing) -> PANEL
16:18:53.909  [bones] motion has been STALE for 2015 ms - ...
16:18:55.116  screens: top = "..\FlashMovies\HUDRadial.swf" (1 playing) -> gameplay
```

"STALE for 2015 ms" back-dates the freeze to 16:18:51.894 - **6 ms after the
panel came up** - and it never recurred once the panel closed. A menu freezes the
game's own animation, so every bone read genuinely *is* our own collapse, which
is exactly the state the watchdog was built to detect. The two are
indistinguishable from the bone array alone; only the screen stack separates
them. Anything reviving this watchdog must stand it down while
`screens::panel_screen_up()`.

### TRAP 2: `0/47 bones moved while collapsed` is the HEALTHY state

The array probe was added to catch the collapse suppressing evaluation the way
`DrawScale3D` did. On the passing run, 323 of 352 collapsed probes read `0/47` -
92%, which reads as the failure returning. It is not.

The gate samples **before** writing the collapse, so two consecutive reads
normally both see the engine's authored pose and nothing has moved between them.
`0/47` is what a working hide looks like. The tell is the other bucket: every
`47/47` sample carried an identical `max 5009.3979`, and that constant is the
magnitude of our own collapse write - the probe straddling it, not the hands
moving. A raw count of moved bones cannot answer this question; only the
constant-vs-varying character of the maximum can.

### The scene that did exercise the hide

93 s, one engage, one release, no flapping and no one-way door:

```
16:17:38.046  hidden=0     <- scene opens, arms visible
16:17:43.050  hidden=1     <- hold expires, rig collapses
16:19:11.123  hidden=0     <- window closes, authored pose restored
```

That is the first time the bone-collapse hide has been exercised end-to-end
without freezing, which is what `DrawScale3D` could never do.

