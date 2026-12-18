# BS1 engine notes - HUD and Flash

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Session 19 - the gameswf HUD pipeline, the pad layout, and hide-inactive constraints

### The in-game HUD fingerprint, corrected (supersedes the session-6 note)

Frame-dump ground truth (stereo gameplay, lite+full dumps, 2026-07-28): the whole
gameswf HUD is drawn EVERY present interval (both eye passes) as a contiguous run
of ~119 NON-INDEXED `Draw` calls on the TONEMAP TARGET (backbuffer-sized RGBA8,
RTV|SRV) **with the scene DSV still bound** (depth-testing off in state) - the
session-6 "no DSV bound" detail was inverted for gameplay. The tonemap itself is
the interval's only no-DSV draw on that target and samples the HDR scene RT
(R11G11B10F). The world renders exclusively via `DrawIndexed`. Every HUD draw's
stack carries the gameswf batch-flush at exe RVA **0x7B8EB5** (above the shared
draw helper 0x765C1C), with the recursive movie-clip walk 0x7ED6A1 deeper in.
DrawAuto/Dispatch/ExecuteCommandList are never used (census hooks added, all 0) -
no deferred contexts anywhere.

Classifier shipped in `core/gfx/hud_capture.cpp` (per present interval): the
scene RT is the resource hosting the most DSV-bound DrawIndexed calls (vote, >=32
wins); the first non-indexed draw on an LDR-1080 target sampling the vote leader
is the tonemap and marks that target; every later non-indexed draw on it is HUD
and gets our RTV substituted at draw time (through the ORIGINAL OMSetRenderTargets
so the classifier's own binding state stays honest). Flat: ~119 hudDraws per
interval, leaks=0 (nothing DrawIndexes the target post-tonemap), menus never arm
(no scene votes), the pause menu redirects too (world keeps rendering under it -
in-headset it lands on the readable quad).

### gameswf destination alpha is garbage - repair before blending

The capture RT (cleared to 0,0,0,0) receives gameswf output whose RGB is
premultiplied BY CONSTRUCTION (SrcAlpha*src + InvSrcAlpha*black), but the alpha
channel ends up unusable - a SOURCE_ALPHA consumer draws nothing. Shipped repair
(`core/gfx/blit.cpp` ps_process): alpha = max(stored, saturate(luminance*2.5)),
rgb untouched, blend OFF, into a second RT; every consumer (window composite,
XR quad) reads the processed copy with PREMULTIPLIED blending (ONE/INV_SRC_ALPHA;
quad submits WITHOUT the UNPREMULTIPLIED flag). Cosmetic cost: semi-transparent
HUD glass reads slightly more vivid.

### Frame dumps and the stereo pair phase

A dump armed from the command seam (game thread, CalcView poll) always opens on
the SAME phase of the stereo pair - single-window dumps can never see what the
other half draws (this hid the HUD for half a session). `dumpframe [full] [n]`
now records n consecutive present windows (files suffixed `_qN`).

### The gamepad action layout (User.ini XENON_*, flat-verified)

A=Use, B=UseHypoOfType MedHypo (heal), X=Hack|Reload|InjectBioAmmo (contextual),
Y=Jump, LB/RB hold=ability/weapon radial (sticks feed xRadial* while held),
LT/RT=SwitchAndFireAbility/Weapon, LS=Duck, RS=ZoomCycle, START=Pause,
BACK=ShowContextHelp, DPAD_RIGHT=hints. **DPAD_UP and DPAD_DOWN cycle the
equipped weapon's AMMO TYPE** (CallHudFunction DPadUp/DownPressed - flat-proven:
00 Buck -> Electric Buck -> Exploding Buck on the shotgun). The VR bindings
re-route the face buttons XR-side (openxr_input.cpp): Touch A->XInput Y (jump),
B->A (use), Y->B (heal), X->X.

**The d-pad lane (revised 2026-08-22).** Held modifier + the selecting stick,
dominant axis past 0.5 pre-deadzone, suppressed while a grip is held (the
radials read the stick). Emission is **per direction**, because the two kinds of
binding sit on the same d-pad:

| Direction | Binding | Emission |
|---|---|---|
| UP / DOWN | ammo type, and it **CYCLES** | **PULSED** - re-arm inside 0.30, 300 ms cooldown. A held cycle does not settle, it spins |
| LEFT | nothing verified | pulsed |
| RIGHT | **hints** - and holding it ~0.5 s is how the **MAP** opens | **HELD** |

`PadMap::flickHoldBits` is the switch. See "The d-pad must be HELD" below for
why the map was unreachable before this, and for BRVR's independent finding of
the same thing.

### Hide-inactive: the attach bone must never be scaled

`vrhands hideinactive` collapses the inactive hand's cluster+sleeve by zero
scale (positions pinned at the driven target), EXCEPT the weapon-attach bone 43:
the engine's attach path inverse-decomposes chain scale (session 16 - any wrist
chain scale blows the weapon up near-plane; zero would be 1/0), so the equipped
weapon hides by TRANSLATING bone 43 to (0,0,-5000) component space instead
(frustum-culled, scale untouched). Restore comes from g_ref BEFORE the incoming
hand is driven on a switch - the rigid write sets p/q but never .s, so a stale
zero scale would leave the hand invisible. An engine re-evaluation rewrites the
whole array scales included, so g_ref can never hold our zeros.

### The strict gameplay-view signal

`body::is_gameplay_view` (ShockPlayer vtable on the view actor, no viewActor==pc
escape hatch) is now computed every CalcView and published to the input bridge as
the stick-pitch-kill gate, and logged on transition as
`[b1r] view state: GAMEPLAY (ShockPlayer view)` / `menu/cutscene` - the harness's
generic "save is loaded" detector (tools/boot.ps1). The intro and main menu read
menu/cutscene (viewActor==pc there); the transition to GAMEPLAY fires exactly at
save load, any save, any level.

## Session 29: the cinematic bars are a gameswf DRAW - session 22's reading retracted

### 1. THE HEADLINE: `WidescreenBars` is a flash sprite painted OVER a full-frame image

Session 22 round 2 recorded that the engine "CLEARS the final target to opaque black and draws
the tonemap as a vertically SHRUNKEN quad", making the bars *unpainted clear* and the band
content *anamorphically squeezed*. **That is wrong.** The bars are a normal gameswf draw on top
of a full-frame tonemap, and nothing is squeezed. Two independent measurements, neither needing
a headset:

**(a) The Nexus mod is a one-byte SWF edit, and the byte says what the bars are.** The
"Fullscreen Cutscenes" mod ships a `HUDPC.swf` exactly **one byte larger** than stock
(12,322,709 vs 12,322,708). Byte-diffed against the stock file: the SWF header length field +1,
and a single edited tag at file offset ~0x0B750DE - a **`PlaceObject2` (tag code 26, body
length 25 -> 26)** that places **character id 292 at depth 256 under the name
`WidescreenBars`**. Stock MATRIX is translate-only (`HasScale=0, HasRotate=0`, 5 bytes); the
mod's is 6 bytes with **`HasScale=1` and `NScaleBits=0`, i.e. ScaleX = ScaleY = 0**, translate
preserved. It scales the sprite to nothing. A sprite is a draw.

Corroborating strings, all read-only from the shipped files: `HUDPC.swf` contains
`WidescreenBars` (4 hits) plus `ShowWidescreenBars` / `HideWidescreenBars`, and **both function
names are also in `ShockGame.U`'s name table**, adjacent to `UpdateRadialAxis` /
`CheckForRightRadialChange` - i.e. they are HUD-class UnrealScript functions driving the movie.
(Reaching those directly would need a ProcessEvent seam, which BS1 does not have - that is BS2's
design. Recorded as the alternative route, not taken.)

**(b) A framedump taken inside the letterbox shows the full-frame tonemap and the bar draw
after it.** `dumpframe full 2` fired automatically on the `[hud] letterbox ON` transition
during the Gatherer's Garden Electro Bolt sequence at 2048x2048 (bars measured 313 px top /
350 px bottom). Both captured intervals are identical in structure. On the final target `T0`:

```
00262 ClearRTV  rtv0=T0  color=(0.000 0.000 0.000 1.000)   <- opaque black clear
00263 Draw      a=6   rtv0=T0  vp=2048x2048  srv0=T2       <- tonemap, FULL viewport
00267 Draw      a=29  rtv0=T0  vp=2048x2048  srv0=T-1      <- textureless: the BARS
00268 Draw      a=5   rtv0=T0  vp=2048x2048  srv0=T44      <- textured flash quads
```

Events 267+ all carry the gameswf batch-flush RVA `0x7B8EB5` in their stack, so they are the
flash layer, issued AFTER the tonemap. Exactly one of them is textureless.

**Why session 22 got it wrong, and the lesson:** the frame dump captures no vertex buffers, so
"shrunken GEOMETRY" was never a measurement - it was an inference from seeing a black clear and
black bars with no draw identified in between. The tonemap's `cb0` is `[1.0, 0, 0, ...]` and
carries no vertical scale term at all, so cb0 could not have supported it either. Round 3's
"texture-less fills = bars" fingerprint, retracted in round 4, was **right about what the bars
are**; round 4's regression came from re-rendering those fills with raw flash blend states,
which is a different operation from not issuing them.

### 2. What this retires

- **`blit::stretch_band` / `vrcine unsqueeze` is DELETED, not defaulted off.** It stretched a
  measured band across the full image to undo a squeeze that does not exist, so on real content
  it could only ever have cropped picture and distorted the aspect. Three in-headset rounds
  failed to remove the bars with it, and the premise is why.
- The two confounds that made those rounds uninformative are worth recording, because both
  would have repeated: (i) all three ran at **1920x1080**, where the layer claim is
  `halfV = atan(tan(halfH)*9/16)` - at the measured 104 deg horizontal that is a **71.6 deg
  vertical claim inside a ~96 deg Quest 3 eye, i.e. ~12 deg of permanent black band top and
  bottom whether or not a cutscene is playing**. That is the same ambient banding the user was
  raising FOV to chase in session 28, and "bars stayed" may have been measuring it.
  (ii) The only evidence the stretch ever ran was `xr: letterbox unsqueeze live`, a
  **process-lifetime one-shot**; the boot attract also letterboxes (222/285 px, session 22), so
  that line could fire at boot and prove nothing about the cutscene. **Rule: a one-shot log can
  establish that a path ran once, never that it covered an episode.**

### 3. What replaced it

`hud::on_draw`'s verdict widened from `RTV* | nullptr` to `PassThrough | Redirect | Skip`, and
`DrawDetour` (frame_inspector.cpp) gained the only early-return in the mod that drops a draw.
Skipping is safe where redirecting is not: it changes no device state, so the gameswf batch's
own state machine is untouched and the next draw behaves exactly as it would have.

Discriminator, while a cinematic holds: **a gameswf draw on the HUD target with no texture bound
(`srv0` unresolvable)**. Every other flash element - subtitles, HUD art - samples a UI atlas.
Measured vertex count is 29, reported by `vrcine status` rather than hardcoded, since a
tessellated shape's count is not guaranteed stable across shots.

**The circularity this creates, and the fix.** Keying the cinematic gate on black pixels stops
working the moment suppression does: no bars painted -> `letterbox_sample` sees nothing -> the
branch is not entered -> the bars are painted again, flapping every other interval. So the
**bar draw itself is now the primary cinematic signal** (`hud::bar_draw_active()`), and
`hud::cinematic_hold()` = that OR the pixel watch. The pixel watch BOOTSTRAPS the hold (it needs
~6 presents of real bars: async staging map + 5-sample hysteresis), the draw signal SUSTAINS it,
and both go quiet one interval after the draw stops. The two are kept as **independent**
sources and reported separately by `vrcine status` - one reads draw calls, the other reads back
the backbuffer, so their agreement is evidence. With bars hidden, `barDraw=1 pixelWatch=0` is
the expected steady state, not a fault.

Every consumer that must hold for a whole cutscene now calls `hud::cinematic_hold()`, never
`hud::letterbox()` - with the bars suppressed there are no black pixels left to detect.

**The test misses a merged batch (2026-12-28).** gameswf joins neighbouring untextured shapes into one draw, and then the
bars come as 69 or 101 vertices, not 29. Those draws were not skipped, went to the HUD target and showed as black boxes in the
HUD's pieces. So while the bars are hidden, `button_icons.cpp` also places the bars' character above the stage as the game reads
the movie: character 302 of HUDRadial.swf and 295 of HUDPC.swf, 1163 px up. The skip stays: it is also the scene's signal.

### 4. `bones::release()` - stopping the drive is not handing the skeleton back

Three pieces of drive state outlive the last `drive()` call, and all three were suspected in the
session-22 round-5 report ("the controllable rig hands instead of the authored cinematic ones"):

- `reapply()` keeps repainting the cached pose for up to 100 ms **and calls `set_dirty(0)` while
  doing it**, so it actively suppresses the engine re-evaluation that would restore the authored
  animation - roughly 6 frames into the cutscene.
- `restore_hidden()` is called from exactly one place, inside `drive()`. Stop calling `drive()`
  and the collapsed inactive hand stays collapsed, with the weapon-attach bone parked at
  `{0,0,-5000}`.
- The sleeve-collapse latch was a **function-static inside `drive()`** - a latch only `drive()`
  could see was a latch only `drive()` could clear, which is the shape of the bug itself. Hoisted
  to file scope.

`release()` restores both, clears the reapply cache, calls `set_dirty(1)` to hand the skeleton
back actively, and drops `g_refValid` so the next drive re-adopts a FRESH engine pose (the same
reasoning as `set_sway_kill(false)`) - otherwise the first post-cutscene frame rebuilds the rig,
and the barrel axis the laser and aim dot ride, from a pre-cutscene pose. **Order matters:** both
restores read `g_ref`, so `g_refValid` must be cleared last or `restore_hidden()` silently
becomes a no-op and the hand stays collapsed.

**Status: this diagnosis is from reading code and is still UNCONFIRMED.** The flat run measured
`vrDriving=0` at the cutscene edge, which does show the drives were already suspended - but with
no XR session `vrDriving` is false always, so it cannot distinguish "gated by the letterbox" from
"gated by no headset", and `hiddenHand=-1 refValid=0` merely means the bone drive never ran. The
`[b1r] cine edge` line exists to settle it in-headset.

### 5. The drives were already gated - by accident, not by contract

The roadmap item said the hands/aim/laser drives run ungated through cutscenes. They do not:
`driveHead` is false under a letterbox, so `vrDrove`/`ctx.vrDriving` is false, and all three
consumers bail on it (`hands.cpp` live lane, `aim.cpp` per-hand loop, the laser publish). That is
a side effect of the head gate, not a stated contract - and `authored+look` breaks it by design,
because it drives the head again. The gates are now EXPLICIT in both `hands.cpp` and `aim.cpp`.
The one line in `aim.cpp` covers three things at once, since all three read `g_gameplayView`: the
fire-seam substitution (via `ray_for`), the per-weapon profile heap scans, and the laser publish.

`authored+look` adds the head's rotation DELTA since the shot began, with **no positional term**.
It cannot reuse the gameplay path: `camera.cpp` writes `rot->pitch` and `rot->roll` ABSOLUTELY
from the head, which would erase the authored choreography (session 22 measured authored roll
walking -7773..-8189 through the wake-up shot). The reference is captured at the cinematic edge
and dropped on both edges, so every shot opens framed exactly as authored.

### 6. Cinematic FOV: the scene animates its own lens

During the Electro Bolt sequence the live watch reports **two lenses**, with the WORLD lens
SWEEPING while the foreground stays fixed:

```
WORLD tanH 1.215944 -> 1.272701  (hfov 101.13 -> 103.68 deg, 6-7/8 votes)
FG    tanH 1.191754               (100.00 deg, constant)
```

The scene dollies/zooms its own camera. The option is 100, so the sweep stays inside
`fov_mismatch()`'s +-10% band, the mismatch never latches, and `cinematic_active()` stayed 0
through the whole sequence - the session-28 claim-substitution branch correctly never fired.
Worth knowing for BS2: a cutscene is a place where the two lenses legitimately differ, so a
`lenses=2` report there is not automatically the session-28 defect.

**A camera animation can scale the lens too (2026-12-28).** The rescue of a Little Sister opens the angle of view from 100 to
150 degrees and back. On a monitor that is a rush; in the headset the whole world shrinks and smears. The factor comes from the
native `APlayerController::GetCombinedCameraAnimationsFOVScale`, found by its name. `lens_effects.cpp` returns 1 from it while
the player looks through the headset's own view, and leaves it alone for a scene on the flat screen.

### 7. The aim dot: dot == shot by shared DATA, not shared algebra

The laser re-derives its ray on the RENDER thread from the controller pose; the fire seam
substitutes `g_ray` built on the GAME thread in game space. Those agree by shared algebra
(`xr_math.h`) but differ in pose instant and origin-offset basis. The aim dot closes that gap by
converting the FINAL fire-seam ray point back into XR space with `game_point_to_xr` - the exact
inverse of `xr_pose_to_game`'s position half, which is affine and yaw-only:

```
forward: loc = base + Rot(gameYaw - recenterYaw) * xr_to_ue(pos - recenterP) * scale
inverse: pos = recenterP + ue_to_xr( Rot(recenterYaw - gameYaw) * (loc - base) / scale )
```

The dot is published only when `ray_for()` would succeed, so its presence proves the fire
substitution is live - the sight is also an instrument. The first publish logs the forward/inverse
round-trip error in UU and says in words whether it is exact, because a transform wrong by a yaw
term looks entirely plausible in the headset until you fire.

No trace exists anywhere in the mod (`kExpectedActorTraceRva = 0x547BD0` in patterns.h is
declared and never referenced), so the distance is a slider. BioVRDev's dot has the same shape
and the same limitation. A dot and a bullet hole only fuse in stereo at matching depth, so the
calibration flow is: set the distance to the wall, fire, nudge the trim onto the hole.

### 8. Harness notes

- The A-press loop in `boot.ps1` does **not** activate the main menu on this build, and
  `game-click.ps1` hovers the entry without activating it either. Menu navigation currently
  needs a human; in-game triggers (`vrinput test press A`) are unaffected.
- The revert-Options `#32770` "Message" dialog blocks the first Present entirely - the game
  reports alive and responding with `presents=0/s` until it is dismissed.
- `presents=0/s` with `calcview in=~2800/s` is the normal UNFOCUSED state, not a hang. Focused,
  the same scene reads `presents=443/s 2nd=222/s`.
- The Electro Bolt sequence is many short letterbox phases (313/350, 380/401, 313/298, 313/345
  px of 2048), not one - so an edge-triggered capture fires repeatedly through it.

### 9. The save-load hang: releasing bones from the wrong call site (session 29, in-headset)

A save load hung the game. `responding=False`, log dead. The last four lines name the defect
without ambiguity - all in the SAME millisecond, with the camera already at the NEW level's
coordinates:

```
19:13:33.618 [b1r] camera: loc=(-24927.1 4802.5 8275.3)   <- new world
19:13:33.618 [b1r] cine edge ENTER (barDraw=0 letterbox=0 cineQuad=1) | bones: hiddenHand=0
                    cacheAge=3281ms refValid=1
19:13:33.618 [bones] released to the engine (cinematic started): hidden hand 0 restored ...
19:13:33.618 [hands] world changed - actor caches cleared
19:13:33.618 [bones] world changed - skeleton cache cleared
```

`bones::release()` ran from the CAMERA-side cine-edge block, which sits ABOVE
`hands::on_calcview` - and `hands::on_calcview` is what detects a world change and calls
`bones::on_world_change()`. So the release wrote `restore_hidden()`'s ~1.8 KB (cluster + sleeve,
12+16+12 bytes per bone over ~47 bones) plus `set_dirty(1)` through the PREVIOUS level's
skeleton, which the engine had already freed and the loading level had already reused.

**Why it hung instead of crashing, and why that is the trap.** `write_n` is `__try/__except`
guarded, so a write to unmapped memory returns false harmlessly. That guard is worthless here:
the pages were still MAPPED, just owned by something else. SEH catches access violations, not
silent corruption - so the safety net made the failure quieter, not less likely.

**The rule was already written down.** `hands.cpp`'s world-change block says it verbatim: *"the
old actors died with the old world, and recycled heap addresses must never be written to. The
scale bookkeeping is dropped, not restored - restore would write into a stranger."* The bug was
not a missing insight; it was a new call site that bypassed the insight. **Any function that
writes engine memory must be called only from below the world-change check, or must interlock
against it itself.**

Fixed three ways, deliberately overlapping:

1. The camera-side edge block no longer writes bones at all - it only logs. `hands.cpp` releases
   at its gate, which runs AFTER the world-change check.
2. `release()` now refuses to write unless `g_skelInst && g_bones && g_boneCount > 0`, and in
   that case clears its own bookkeeping instead. `on_world_change()` nulls those, so the
   interlock holds from ANY call site, including ones not yet written.
3. `on_world_change()` also clears `g_wasCollapsed`/`g_collapsedHand`. Hoisting that latch out of
   `drive()` (so `release()` could reach it) silently made it outlive a world change; a stale
   `true` would have written a dead world's sleeve from a dead world's reference.

**Carry for BS2 and for any future drive:** the pattern "stop driving" and "hand state back" are
different operations with different safety requirements. Stopping is always safe. Handing back
writes, and writes need a live-world interlock.

## The Flash movie stack - WHICH interface screen is up, by name

**Ported from BRVR, 2026-08-21.** Consumed by `src/game/bioshock1r/screens.cpp`
and published into the cinematic verdict via `bvr::vr::publish_ui_pause`.

### Why a render-side signal cannot answer this

The pause menu and the machine flows draw OVER a live world, which defeats every
signal the verdict had. CalcView keeps firing, so it is not stale. The view actor
is still the player pawn, so it is still strict. The game renders and claims the
same fov. The frame is not pure gameswf, so `screen_only()` is false. The main
menu and loading screens moved to the anchored cinema quad while the pause menu
stayed on the head-locked HUD panel.

### The chain

The whole interface is a stack of named Flash movies. The engine exposes
`GetTopPlayingMovie`, which BRVR decoded by eye rather than calling (it is an
exec native taking an FFrame). Both getters are pure field walks:

```
GetFlashGUIController, ecx = LevelInfo:
    mov eax,[ecx+0xFC]      ; XLevel
    mov eax,[eax+0x5C]
    mov eax,[eax+0x4C]
    cmp [eax+0x48],0        ; TArray ArrayNum - the getter bails when zero
    mov eax,[eax+0x44]      ; TArray Data
    mov eax,[eax]           ; data[0]
    mov eax,[eax+0x7C]      ; the controller

GetTopPlayingMovie, ecx = FlashGUIController:
    mov edx,[ecx+0x15C]     ; count
    mov eax,[ecx+0x158]     ; array data
    mov ecx,[eax+edx*4-4]   ; data[count-1] == the TOP
```

The movie's filename is a **string** at `+0x40` on the movie object, so it needs
no name table. `+0x4C` also carries it but degrades to `"NoFileSpecified"` on
some entries; `+0x40` held on every sample.

**`AActor::Level` is derived at runtime, not assumed.** The controller and the
pawn must agree on the offset, both must point at the same object, and that
object's own copy must point at **itself**. Nothing but LevelInfo passes all
three. Measured `+0xF8` on this build, but the code never trusts that literal.

### Measured, first run of the probe, 2026-08-21

| Top movie | Meaning |
|---|---|
| `HUDRadial.swf` | ordinary gameplay |
| `PausePC.swf` | the pause menu |
| `craftingstation.swf` | a vending machine |
| `Fadeout.swf` | a loading transition |

Pause, vending and hacking screens were all confirmed anchoring in a headset the
same day.

### Fail-closed behaviour

- The LevelInfo self-reference is re-proved every frame, so a level change
  re-finds rather than depending on a reset hook nobody remembers to call.
- Array data is checked as a **buffer**, not an object. This is not pedantry: the
  object test demands a vtable whose first entry is executable, and a TArray
  buffer's first word is element 0, whose own first word is a vtable POINTER
  living in read-only data. Running the object test there rejects a correct
  pointer every time, and it cost BRVR a session. Fail closed is right; failing
  closed on the wrong predicate is not.
- The walk reports **which step** it stopped at. A six-deep chain decoded from
  instructions has six ways to be wrong and "did not resolve" distinguishes none
  of them. That cost BRVR a session too.
- An unreadable name leaves the previous verdict standing rather than dropping
  the panel out from under a screen the player is reading.
- If the chain never resolves, placement behaves exactly as it did before.

### LevelInfo::Pauser

**On the Legacy Edition it is there, at `Level+0x668`**, found by name with `script::property_offset(level, "Pauser")`
on the level that the PlayerController's `Level` points to. It is null in play, and set while the pause menu, the
weapon wheel or a `SetPause` call holds the game; the level's clock stands still for as long as it is set. The F10 menu
pauses through `PlayerController.SetPause(bool)` (`camera.cpp menu_pause`), which returns whether the game accepted it.
The same call holds the game while the OpenXR session has lost FOCUSED: the headset's own menu is open, or the headset
is off. A menu, a machine or a wheel already stops the world, so nothing is called under one (`pause_hold.h`). The hack
board is a movie, and its flow runs on the movie's clock whatever the world does: while the session is unfocused its
advance gets a zero step (`menu_pointer.cpp advance_detour`).
Why the sweeps below missed the field is not known. They are kept for the screens code that was built without it.

The first attempt used `Level+0x668`, which BRVR recorded as the pause field and
its source called "the one reliable signal". **It read null through three real
pauses on this build** and is not used.

That offset was never a measured result in BRVR either. Its detector shared one
dependency with two other features (`FindLevel`, which needs the pawn) and all
three were silent for a whole 16-minute session with their switches on. The
comment claiming reliability outlived the evidence for it.


**RE-TESTED PROPERLY 2026-08-24, and now falsified on evidence rather than on a
borrowed number.** The original test above used BRVR's `0x668` - a copied
offset, which the hard rules forbid for exactly this reason - so it could only
ever have shown that ONE slot was wrong. BRVR did not guess that number either;
it hunted it (`GameState.cpp HuntPauser`), and `0x668` is what its hunt returned
on its build.

The same hunt now exists here (`screens.cpp`, always-on, rides the panel edges)
and was run against a real pause in ordinary gameplay:

| Sweep | Filter | Result |
|---|---|---|
| `Level+0x0..0x1000` | slots going `null -> object` (the Pauser shape) | **nothing** |
| `Level+0x0..0x2000` | ANY slot that changes | 32 slots, **none of them a flag** |

Every one of those 32 is a `TArray` growing by one element - they arrive in
triples, `{Data, ArrayNum, ArrayMax}`, with the two counts stepping together:

```
Level+0x1560 changed (8ADC5F30 -> 8B34B0D0)
Level+0x1564 changed (00000015 -> 00000016)     ArrayNum
Level+0x1568 changed (00000015 -> 00000016)     ArrayMax
```

That is menu allocation churn, not a pause flag. **The pause state is not on
LevelInfo on this build at any shape, within 8 KB.** (Superseded, see the top of this section.)

**What is used instead: the composed pad.** The mod composes the gamepad, so it
knows when the PLAYER pressed menu; the game's own `PausePC` during a ride or a
scripted scene arrives with no press at all. `camera.cpp` latches on the press
and holds it until the panel closes, and that is what lets a real pause taken
mid-scene keep the anchored quad while the scene's own panel does not. It fails
towards today's behaviour: a pause opened by keyboard Escape misses the window
and behaves exactly as before rather than flattening a ride.

**Also falsified in BRVR, as sway fixes:** `AdditiveHandBobAnim` and
`WeaponBobDamping`, both observed inert. Do not revive either.

### Rejected alternative, on the record

BRVR first tried a **draw-signature heuristic**: in-game menus issue 20-31
non-indexed draws per frame against gameplay's 120+, because menus hide the HUD.
The gap looked clean at 4x with no overlap across seven captures. In practice it
**flipped twelve times in one spot during ordinary gameplay**.

## 2026-10-15 - The HUD's pieces: what the HUD movie draws, and where

For the per-element HUD (`hud_elements.cpp`, the Dishonored VR mod's HUD anchors on BS1's own
pieces). Everything here is read offline from the shipped movies and the UnrealScript corpus;
nothing was measured in a capture yet. F10 > HUD > Element rectangles > Dump the HUD is the
measurement.

**Which movie: `HUDRadial.swf`, not `HUDPC.swf`.** `Gui.ini [HUD]` names both (`PCFilename=`
HUDPC, `Filename=` HUDRadial); the VR build drives a pad, and the screens log has always read
`top = "..\FlashMovies\HUDRadial.swf" -> gameplay`. The two carry the same clips and the same
ActionScript functions (HUDPC adds only `ShowWatermark`); HUDRadial's stage is 1280x720 and its
placements differ by a few pixels. The section below was first read from HUDPC; the rectangles
in `hud_elements.cpp` are HUDRadial's. Machines are likewise the pad movies (`craftingstation`,
not `craftingstationPC`); the pause menu is `PausePC.swf` for both.

**The movie.** `Gui.ini [HUD]` loads it full-screen at (0,0),
`BackgroundAlpha=0`. HUDPC's stage is 1280x719 (25600x14380 twips). `SetRes(XRes,YRes)` picks a branch:
at exactly 4:3 the root boxes sit at x 0; otherwise `centerBox`, `HandsIcons` and
`PhotoDisplayBox` move +160 and `rightBox` +320 - the 4:3 layout centred in a 16:9 stage. The
VR eye is near-square but not 0.75, so it takes the 16:9 branch. How gameswf maps the stage onto
a near-square capture (stretch or fit) is the open question the dump answers.
**2026-10-16, the first headset run:** the capture is **1664x1792** (aspect 0.929, the eye's
backbuffer: `[hud] capture RT created 1664x1792`). **The stage is STRETCHED onto it**, measured on
the automatic dump (`dumps\hud-20261016-003628`): the red bar's frame is 65 capture px tall where
the stage has 26 (x2.49 = 1792/720) and the gauge pair 211 for 91, while x scales by 1.3
(1664/1280). So stage fractions are capture fractions, and the rectangles land where the art is
(Health content 0.056..0.229 x 0.064..0.137, inside its row). The art is round on a 4:3 screen:
on a 2750x2850 capture the weapon wheel is 1085x1510 px, 1.39 times as tall as wide, where a 4:3
layout stretched over it gives 1.38. The panel is therefore shown 4:3 (`vr::set_hud_aspect`).
The menus, the loading screens and the videos in Flash containers use the same canvas (1440x1080 in
`Gui.ini`'s `Bink*Override` units), so the flat screen is 4:3 too while one is up (`vr::set_screen_aspect`).
The main menu's backdrop movie has no override and is fitted to the width; `screens.cpp` sets 1920x1080
at -960,-540 on the GUI controller to fill the height.
The provider now also dumps once 600 ms into the first wheel opening of a session.

The boxes were too big: the bar clips reach stage x 413 at most (`healthBar` 55..413,
`bioAmmoBar` 111..400 across all frames, `tools`-side bounds walk of the merged movie), so the
rows now end at 0.325 instead of 0.594. Clip bounds are no use for the rest - most clips park
off-screen in some frame - so the other rows wait for in-game dumps.
**The goal's box and the pickup lines (2026-12-26).** Their rows began at x 0.660 and 0.600, inside the art, so with
the HUD spread on the left end stayed on the panel while the rest left with the top right group. Dumps give the box
0.565..0.989 x 0.008..0.152, so its row starts at 0.560. The lines ("Collected ...", "You cannot carry ...") are centred
at 0.71 in a field from 0.40; six of them rest at y 0.21..0.37 and scroll up 60 px while they fade. No box at the right edge
holds them, so their row is as wide as the field and stays on the panel.


The pieces on a hand are placed on a physical wrist (#202, 2026-12-21).
Core's hand slots are roles, 0 the plasmid hand and 1 the gun hand, and handing the gun over swaps which controller fills them (`openxr_input.cpp`, `left_handed`).
The planner builds each hand group for a physical side: the back of the wrist, the reading direction, the forearm from that shoulder and that wrist's own placement.
Read by role, the left group jumped to the right controller on a hand-over and was built there as a left wrist, out of place.
`hud_elements.cpp` now gives the planner the poses by controller while the roles are swapped, so every piece stays on the wrist it was placed on whichever hand holds the gun.
Checked in the headset by the tester.

The boss fight's needle meter (#203, 2026-12-21).
The HUD movie's `NeedleHolder` (HUDPC.swf, placed at 289,154 on the 1280x720 stage) holds the title, four vials (`AH_Coin_Unlit` from sharedlibrary.swf at half scale) and a plate, about 106..471 x 122..203 in the 4:3 layout the capture holds, which is 960 wide.
Those x were first divided by the stage's 1280, so the row ended in the third vial (2026-12-26): with the HUD spread on the fourth stayed behind on the panel.
Measured in a HUD dump of the fight: the title 0.226..0.377 x 0.176..0.197, the vials and the plate 0.111..0.490 x 0.197..0.280 of the capture.
The script shows and hides it with the HUD movie calls `ShowNeedleMeter` / `HideNeedleMeter` (ShockHUD), which reach the call routine `wheel_state.cpp` hooks; a save loaded in the fight sends `ShowNeedleMeter` again.
It sits inside the EVE box and its hand margin, and Escort (the Little Sister's health) draws in the same place, so it is its own row (`Needles`), active only while shown.
An edge or hand group used to own every overlap with a panel row; a row with `overGroups` set now owns by priority even then, so the meter stays whole on the panel and is carved from the watch.
With the spread on, the meter travels in the top left group with health and EVE, without the group's margin, which would reach into the target's box.
The third and fourth vials lie in the wheel's rectangles and went to the hand with it, so the meter is hidden while a wheel is up, with the movie's own pair (both only set `_visible`).
A load clears the meter in the movie without a call, so a new player controller clears the mod's state too: left set, the second wheel closed after the load showed the meter in any level.
Its region is two columns: left of x 200 it starts at y 139, below the EVE gauge's cog spikes, which the simulator showed past the gauge's columns.
Checked in the simulator at the headset's render size and in the headset by the tester.
### The movie's fscommands, and the wheels' hand swap (2026-10-16, tools\ida\fc1/fc2)

gameswf implements `fscommand(cmd, args)` as `getURL("FSCommand:<cmd>", args)`: the action
executor (+0x8020B0) tests the "FSCommand:" prefix (+0x8040F2, +0x804813) and calls ONE global
function pointer, `void __cdecl cb(movie_interface*, const char* cmd, const char* args, void*
user)`, slot at **RVA 0x1380D68**, user data at the dword before it (`patterns.h kFsCallback*`:
the slot is read from the code at +0x804105 `cmp [slot]`, +0x804118 `push [slot-4]`, +0x80412E
`call [slot]`, and all three must agree). The engine turns the command into a movie EVENT: its
names are registered by FName (+0x43B620 for the GUI controller's set - TriggerEffectEvent,
RunConsoleCommand, LaunchMainMenu, ...; +0x1CE1B0/+0x1DD370 for ShockPlayer's - SelectWeapon,
SelectAmmo, SelectPlasmid, ...) and reach `FlashGUIController.OnMovieEvent` (script:
RunConsoleCommand -> `ConsoleCommand(Data.Command)`) and ShockPlayer's native `OnMovieEvent`.

**The plasmid arm during the wheel.** HUDRadial's `OpenAbilityMenu` runs
`fscommand("RunConsoleCommand","Command=SwitchHandModes")` BEFORE the wheel shows when the
other hand is up (`AutoSwap`; without it the wheel refuses to open), and `ContextSelectAbility`
sends `fscommand("SelectPlasmid","class=<name>")` every time the stick lands on a plasmid.
`ShockPlayer.SwitchHandModes` from weapon hands is `SetActiveAbilityClass(LastAbility, true)`.
So the plasmid hand equips the moment the wheel opens and again at each landing, and the open
wheel pauses the game - the arm freezes in the equip pose, which the hands mode then carries to
the controller. `swap_hold.cpp` swaps the callback pointer (no code patch) and, while a wheel is
open, holds the SwitchHandModes command and the last SelectPlasmid, then sends them through the
engine's callback, in that order, when the release call (LBReleased/RBReleased) reaches the
movie - before the movie's own release handling, so the game sees its usual order.

**A weapon picked without the wheel (2026-12-19, simulator).**
The weapon wheel's commit is `fscommand("SelectWeapon","class=<name>")` (Pistol, Wrench, ...), seen in the log of a weapon-wheel pick.
Sent through the engine's callback with the HUD movie and user data of the last command it passed, it equips that weapon as the wheel does; the hip holsters (`holster.cpp`, through `swap_hold::send`) draw the wrench and the pistol this way.

### The blur behind the menus (2026-10-16, tools\ida\mb1_menu_blur.py)

While paused the game keeps rendering the world (AFW eye frames and CalcView carry on at full
rate). A frame dump with the weapon wheel open shows, after the tonemap on the eye's LDR target,
two extra full-screen passes from return +0x7C9E8C: copy the image to a 1664x1792 target, draw
(sampling the depth copy), copy, draw. They come from the camera's **post-effect runner**
`void __thiscall Run(this)` at **+0x7C9CB0** (`patterns.h kPostEffectRunRva`, prologue verified
around the relocated SEH push; one caller, +0x7BCEEB), which loops over the effect list at
`this+0x28` and draws each. The list is empty in play (no +0x7C9E8C draws in a gameplay dump); the
paused game puts its blur in it. No UnrealScript pushes it, so it is native. The normal final
composite is a separate call (+0x7BCF13 -> +0x7CA05F) and keeps running. `menu_blur.cpp` returns
from the runner while a menu the player opened or a wheel is up, if F10 HUD > Menus > Hide the
blurred backdrop is on (off by default). The depth-of-field route is View, so the drawn blur covers
the eye images; on the HUD panel it was a blurred box that followed the head.

**The art is not in HUDPC.** 93 symbols (bars, frames, icons, reticles) are imported from
`sharedlibrary.swf`, and every bitmap in both movies is DXT in a gameswf custom tag (512) FFDec
cannot draw. `tools\flash-decode.py` turns them into standard bitmaps (MODEL_WORKFLOW). Decoded,
the art confirms the pieces: `HUD_HealthBar` (red) and `HUD_EveBar` (blue), `HUD_HealthEve_Cover`
(the two hypo gauges), `HUD_PlasmidBG` / `HUD_Ammo_Base1` / `HUD_Ammo_Base3` (the plasmid and
ammo slots), `Adam_Counter` ($ frame), `Radio_Anim` / `Logs_Anim`, `GH_Icon_Lit` (Little
Sister), `EnemyHealth_RedBar` (the arc above the crosshair), `Big_Box_Frame` (quest box),
`TrainingBackground` (the paper), `HUD_Ret_<weapon>` (one crosshair per weapon).

**The pieces** (root clip -> what drives it -> rest position on the 16:9 stage):

| Piece | Clips | Driven by (HUDPC function; UnrealScript caller where there is one) | Where |
|---|---|---|---|
| Health / EVE | `healthBar`, `bioAmmoBar`, `hypoScrollBar`, `BioAmmoBankHolder` | `SetHealth`, `SetBioAmmo`, `*BarFlash`, `HighlightHypo` (native) | top-left, bars y 61-87 / 94-120 px |
| Crosshair | `centerBox.ReticleHolder` | `SetReticleType/Info/Underlay`, `ShowHackUnderlay` (`ShockHUD`) | centre, 606-670 x 331-395 |
| Enemy | `centerBox.EnemyType`, `FrozenHealth` | `ShowEnemyTypeInfo`, `SetHealthOfFocus`, vulnerabilities | above the crosshair |
| Prompt | `centerBox.focusArea` (use/hack/item/take, container list), `ReRoll`, `Gatherer*Focus` | `HUDMessage` UseFocus, HackFocus, Focus, FocusNoUse, ReRollFocus, Gatherer*; `OpenContainer` | right of and below the crosshair |
| Equipment | `HandsIcons` (weapon/plasmid selectors), `ammoScrollBar`, `CurrentAbilityName` | `AddWeapon/Ammo/Ability`, `Select*`, `ShowPCWeaponSelector`, `SetActiveHands` (`Hands.uc`) | bottom-left (ammo slots ~91-131 x 563-667) |
| Subtitles | `centerBox.subtitleTextHolder`, `AreaNameMovie` | `HUDMessage` Subtitle / MapHUDRegion, `SetDialogSubtitles` | bottom centre, 304-973 x 556-663 |
| Tutorial | `centerBox.trainingTextHolder` | `HUDMessage` Training, `ShowHelpTagInfoNow` | lower centre, 304-973 x 466-533 |
| Objective | `rightBox.chatBoxMovie.importantTextHolder`, `centerBox.GPSArrow` | `HUDMessage` Quests, `ShowGPSArrow` | top-right |
| Messages | `rightBox.chatBoxMovie.ChatMovie0-5` | `HUDMessage` Radio, AISpeech | top-right, under the objective |
| Money | `rightBox.CreditCount`, `AdamCount`, `UnreadLogsIndicator` | `Show*CountAndAutoHide`, `Update*Count` | right edge, y ~336-398 |
| Audio log | `rightBox.logHolder` | `HUDMessage` Log, `SetLogPhoto`, `SetRadioPhoto` | bottom-right, ~1135-1280 x 645-677 |
| Escort / timers | `GathererHealth`, `NeedleHolder`, `flipTimer`, `dlcTimerMovie` | `EscortedGathererHealth` (`ShockPlayer`), `ShowNeedleMeter` (`ShockHUD`), `SetTimer` | top-left, under the bars |
| Camera | `CameraOverlay`, `FocusAnimationTweener`, `PhotoDisplayBox` | `ShowCameraOverlay`, `AddPhotoInfo` | whole view / centre |
| Full screen | `WidescreenBars` (skipped since s29), `ShutterMovie`, `DeathScreen`, `TempWatermark` | `ShowWidescreenBars`, `ActivateShutter`, `ShowDeathScreen` | whole view |

**Traps found reading it.** (1) The HUD hides its own pieces by state: `HideAllExceptMessages` /
`ShowAll` (busy) and `ShowWidescreenBars` hide the bars, ammo, selectors and crosshair - visibility
is game state, never a reason to classify draws. (2) `HUDMessage` lifts `logHolder`,
`ammoScrollBar` and `CurrentAbilityName` by `SubYOffset` while a subtitle shows (only at 4:3, the
shape the mod draws the HUD in; wider, it dims them), so those pieces have two heights. (3) Several clips rest OFF the stage and animate in
(`ammoScrollBar` y 901, `hypoScrollBar`, `SubDrop`, the selector bars), so authored bounds are
not screen rectangles. (4) A movie's static frame is placeholder art; the game fills it at run time.

**How the split works without the Dishonored mod's costs.** Dishonored routed every HUD draw by
its rectangle (a per-draw probe: ~11 ms of CPU a second, plus locks and target switches). Here
the HUD is still captured whole (one target, unchanged); the pieces are rectangles OF that
capture, cut on the HUD swapchain image after the per-present copy: one `CopySubresourceRegion`
per moved piece into a strip below the capture, one `ClearView` for the places they left, and
one quad layer per piece sampling a sub-rectangle of the same image. No per-draw work, no new
capture target, no readback; the plan is arithmetic over 13 rows. The cost is that two pieces
whose rectangles overlap cannot be separated - the rectangles are chosen not to.

**Fixed places in the strip (2026-12-29).** With the HUD spread out, the HUD blinked once when an audio diary started.
The strip was packed from the pieces shown in that frame, so the diary moved its corner's group, moved it in the quad list as its "new diary" box went, and made the strip taller.
A strip taller than any before it recreates the HUD's swapchain: in the simulator that happened 9 ms after the diary was started.
Otherwise the group's new rectangle covered rows that were not cleared, and SteamVR can show a new rectangle before its new picture ("The use prompt beside the thing it names", `world-interaction.md`; not measured).
Each corner's group now has a place for every piece set to it, shown or not, and keeps its quad while it is empty.
The place is sized by the longest ammo name, not by the one shown: sized by the shown name, choosing a weapon with a longer one moved the open wheel's discs in the picture, and in the headset they flickered and showed up in other places.
In the simulator the strip then changed between 1472 and 1792 rows with the chosen weapon; it now stays at 1792 while the wheel is open.
Every real ammo name keeps the layout, up to the longest Italian one (368 movie pixels).

**The chosen item's name (2026-12-29).** With the grenade launcher chosen, a light speck stood below the right end of the health bar: the top of the name's first letter.
The health and EVE group is copied with a margin that reaches 0.355 x 0.217 of the picture, a centred name wider than about 0.26 starts left of that, and an edge group keeps what it overlaps of the centre.
The name's row now owns its pixels (`overGroups`).
Its box is as wide as the longest name in the five Latin languages, the French camera's (0.466 of the picture); by the font's widths the old one, 0.369, cut even "Hypnotize Big Daddy 2".

**The speaker's photo (2026-12-29).** The headset still showed a blink when a recording started.
The photo of the radio and of a diary slides in from below the screen for about 0.2 s, and the piece's box ended at 0.950 of the height.
What was below it stayed on the panel, away from the rest of the photo by the spread.
The box now goes down to the screen's edge, and over a subtitle its part right of the text does.
With the area name up at the same moment, the photo's lowest part still shows on the panel.

**What each piece draws now (2026-12-27).** One rectangle per piece with a safety margin cut its
neighbours: the radio, long hints and subtitles, the ADAM count, the Little Sister's health, a
diary's title, the "new diary" box. The table (`hud_elements_rows.h`) now holds the drawn box of
each, measured in HUD dumps, and `on_movie_advanced` asks the movie after each of its steps where
its clips are (`get_variable`, about 60 us a step):

| Read | Tells |
|---|---|
| `rightBox.logHolder._y` against `logHolderDefaultY` | how far the ammo, the plasmid and the radio are lifted |
| `_currentframe` above 1 on `logHolder`, `flipTimer`, `centerBox.{subtitleTextHolder,trainingTextHolder,AreaNameMovie}`, `rightBox.chatBoxMovie.ChatMovie0..5`, the three `*UnreadLogsIndicator*` clips | the piece is up; frame 1 is its rest |
| `_visible` on `GathererHealth`, `dlcTimerMovie`, `ammoScrollBar` | the same, for clips with one frame |
| `textWidth` of the hint's and the subtitle's field | how wide the centred text is (it stays set after a hint is gone) |
| `textWidth` of `ammoScrollBar.SelectedAmmoIcon.description.holder.nText`, `CurrentAbilityName.holder.abilityName` | where the name ends |

**The ammo's box (2026-12-27).** A weapon with one kind of ammo (the camera) draws one gear. With more kinds
the gear moves to the upper, middle or lower one of three rings, so the art reaches from 0.757 to
0.951 of the height, not 0.807 to 0.904. The name runs past the clip: "Armor-piercing Auto Rounds"
ends at 0.446 of the width while `ammoScrollBar._width` stays at 238 pixels for every such weapon, and
`CurrentAbilityName._width` at 165 for every plasmid. The name's `textWidth` is exact for the
ammo and up to a quarter too wide for a plasmid. Measured over six weapons and five plasmids.

`get_variable` answers no `textHeight`, `getBounds` or `localToGlobal`. A piece that text runs into
stays on the panel until the text is gone: two pictures over each other have no line between them.
`SubYOffset` is set from 100 to 120, which clears a diary's title of the first subtitle line. Known
limit: a hint of three lines with a last line over nine tenths of the field reaches the radio.

**Thin strokes (2026-12-27).** The capture is 2048 rows and the 4:3 panel shows it about three
times smaller in height (2.4 x 3.2 capture pixels an eye pixel on a Quest 3 at the default size),
through a swapchain with one mip level. One bilinear tap skips rows, so level strokes of the hint
could disappear and the text looked cut in height. `smoothed_hud` averages the capture over that
footprint before the pieces are cut from it; near full size it does nothing.

### The pieces rendered whole, and how each pair separates (HUDRadial, merged with its art)

`tools\flash-merge.py` puts sharedlibrary.swf's 370 symbols into HUDRadial so FFDec draws the
real clips. Measured on the merged movie, stage pixels (1280x720):

- **Health and EVE.** `healthBar` (55..413 x 47..139) is the red bar AND both hypo gauges: the
  gauge pair is ONE bitmap (`HUD_HealthEve_Cover`, 76x91) whose two gear rims interlock (rows
  88-95, x 66-116, never under 38 of 75 columns covered), so no straight cut separates first-aid
  from EVE hypo. `bioAmmoBar` (111..400 x 96..122) is the blue bar alone; its clip starts at
  x 111 under the lower gear and is drawn over it. The bars themselves are cleanly apart: rows
  90-95 are empty for x >= 118. The gauge pair is one shape (1153) with one bitmap fill (atlas
  77), centres first aid (104.0, 78.0) and EVE hypo (85.4, 111.7); the first-aid ring passes in
  FRONT of the EVE gauge's top. Geometry alone (nearest centre, radius-weighted, ring-then-tooth
  rules) left tooth fragments on the wrong side - three cuts were rejected in review. What works
  is a SEAM: the cheapest left-to-right path at 8x through the transparent gap between the gears
  (cost = coverage; never through either disc; held to y 88.5..98 right of x 88, where the
  first-aid ring runs along the top of the EVE drop box with no gap). It crosses drawn art for
  63 of 544 eighth-columns, only where the rims touch. Above the seam is first aid, below it
  EVE, and the EVE bar's own clip (from x 111, drawn over the gauge) is EVE. As one-pixel
  columns that is 51 rectangles, 113 of 580,044 first-aid eighth-pixels inside them. Hence:
  **Health = 71.6..760 x 46..98.9 (red bar + first-aid gauge); EVE = the columns (bar + EVE
  gauge)**, EVE owning the overlap. When Health moves, two bits of its gauge that hang below
  its ring (the lower-left tooth, x 72..87, and the ring's tail under the + box, x 109..118)
  are trimmed per column from just below the gauge's own edge, so it sits flush; on the panel
  nothing is trimmed. Both pieces run to x 760 because the bars lengthen with
  the maximum (`setHealthBar`/`setBioAmmoBar`: BGMid width x max/100, the end cap follows).
- **Ammo and plasmid share ONE slot.** `ammoScrollBar` (the three-ring ammo holder, ~55..290 x
  552..668) and `CurrentAbilityName` (the plasmid gear and name bar, 58..483 x 591..670, frame 2)
  sit on top of each other. `SetActiveHands("Weapon"|"Ability")` (called from `Hands.uc`) shows
  one and hides the other (`ammoScrollBar._visible`, `CurrentAbilityName.gotoAndStop(1|2)`), so
  they are separated by STATE: two rows on one rectangle, the active one chosen from the held
  item (`aim.cpp`'s profile hand: plasmids are hand 0).
  Every hands actor makes that call from `Hands.SetHandsMode`, so the mod's second hands, and one of theirs left in a save, told the movie "Ability" with a gun in the game's hands.
  The movie then sent `SwitchHandModes` when a weapon wheel opened and hid the slot, and no ammo count showed until a shot made the game's hands call again.
  `keep_ammo_with_gun` answers such a call with "Weapon" while the game's hands are in weapon mode.
- **The weapon and plasmid wheels** are `HandsIcons`' two 8-slot radials (`weaponScrollBar`,
  `abilityScrollBar`, "SELECT WEAPON" / "SELECT PLASMID"), both at (-393,209) inside HandsIcons
  (root 19.2+160, -25.95, scale 1.75): the wheel's centre is stage (662, 340), open size about
  366 x 466. The pad opens it while a bumper is HELD (a tap only swaps the raised hand).
  A machine's prompt (`centerBox.focusArea`, `ReRoll`) starts inside that rectangle, between the discs, so its start went to the hand with the wheel, enlarged.
  No rectangle parts the two, so the prompt's clips are hidden in the movie while a wheel is up and for 300 ms after it closes (`ClipOffWheel`).
  The goal's text (`centerBox.trainingTextHolder`) runs behind the lowest slot and is hidden the same way.
  The button line's clip (icon and words) has no instance name in HUDPC.swf, so at the hand it is hidden by its box.
  Its icon is 0.345-0.385 x 0.750-0.803 and starts above the end of the lowest slot (0.443-0.530, down to 0.752): the ring's box took the icon's top and a long ammo name's box its left part.
  The ring, the button line and the ammo are therefore two columns each.
- **The area name crosses the ammo, the plasmid and the radio.** `HUDMessage` with `MapHUDRegion` shows `AreaNameMovie`:
  the name at y .88-.90 on a dark backing 604 px wide, .165-.805 x .81-1.0 of the movie. No rectangle parts them, so the
  mod makes the room the movie makes for subtitles: while the area name is up, `rightBox.logHolder`, `ammoScrollBar` and
  `CurrentAbilityName` stand `SubYOffset` (120 px) above their `...DefaultY`. The movie does not raise them for the area
  name itself, and shows no area name while a subtitle is up. In a group beside the view such a piece is shown where it
  rests, so the player sees nothing move.
- **The radio and the audio diary stand on black** (sharedlibrary.swf, 2026-12-27): `Radio_Anim` and `Logs_Anim` each
  start with one unnamed shape (DefineShape3 1521 and 1531) of black linear gradients, a ribbon under the name and a block
  that darkens towards the right edge of the screen. It is the same for every portrait, and no script path reaches it.
  `button_icons.cpp` makes its gradient stops transparent as the game reads the file; nothing on disk changes.
- **The area name's backing is cut by the bottom of the screen**: one shape of two radial gradients, the upper half 56 px
  high, the lower 248 px high and centred 12 px lower, so it is still dark at the last row of the movie. The mod makes them
  the halves of one ellipse, in the same way as the radio's backing. The shape is in HUDRadial.swf (126) and in HUDPC.swf
  (144). The one on screen is HUDPC's, although the movie stack names HUDRadial: with only HUDRadial's changed the picture
  stays the same.
- **Other gameplay pieces found and left on the panel:** the Little Sister rescue/harvest prompt
  (`centerBox.Gatherer{Save,Kill,Collect}Focus`: harvest 0.361..0.437, rescue 0.570..0.646, both 0.572..0.653 - it stands on
  both sides of the crosshair, so no rectangle takes it alone; each clip is fully shown on frame 10, fades out to frame 42 and
  then rests, unseen, on 43), the unread-log indicator (`rightBox.
  UnreadLogsIndicator`, right edge, mid height), "search again" (`ReRoll`, inside the tutorial's
  band), the research camera overlay and photo grade (`CameraOverlay`, `PhotoDisplayBox`), the
  death and Vita-Chamber screens (`DeathScreen`, `ShutterMovie`).
- **Menus are other movies on the same stack**: `PausePC` (pause), `Maps`, the machines
  (`craftingstation`, `PlasmiNow`, `PlasmidEquip`, `GeneBank`), `Hacking` (its Gui.ini entry sets
  `ShouldPauseGameRenderingWhileActive`, so the world stops - it can only be a flat screen),
  `ingamemanual`, `PlasmidTraining*`, `Warning`, `ComboLock` (the keypad of a door). `screens_plan.h` lists them: a movie
  it does not know is taken for the HUD and cut into the HUD's pieces, its dark backing with it.
  The pause menu and the machines draw over a live
  world through the same gameswf path, so they land in the HUD capture: that is why they can ride
  the HUD panel or the world instead of the flat screen (F10 > HUD > Menus).
- **The button in the "New Diary" prompt is stretched in the game's own file.**
  `HUDPC.swf` places `UnreadLogsIndicatorButton` (character 388, in `rightBox.UnreadLogsIndicator_console`) at 0.703 wide and 0.790 high; every other button in the HUD movies is placed evenly.
  `button_icons.cpp` makes the height follow the width as the game reads the file.
- **`PlasmiNow` cuts its own LB glyph.** Its `SetRes` puts the whole movie at x = -160 in the 4:3 branch, the one the VR
  build gets, and moves only `centerBox` and `rightBox` to suit. The prompt for choosing a slot (`LBRB`, characters
  123 and 124, and its text in `LBRBInfo`) stands on the root from x = 146, so its first 14 px were off the screen.
  `button_icons.cpp` moves these three placements (characters 125, 122, 116) 24 px right as the game reads the file.
  Moving the root by less instead does not work: the slots and texts follow, their frames do not.

## 2026-10-15 - The weapon and plasmid wheels: slots, stages, input

Read from HUDRadial.swf's ActionScript (`UpdateRadialAxis`, `WeaponSelectionMenu`,
`AbilitySelectionMenu`, `ContextSetPendingWeapon`, `ContextSelectAbility`, `RBReleased`,
`LBReleased`, `AddWeapon`, `AddAbility`, `RemoveWeapon`) and the UnrealScript corpus, and
rendered in every stage from the movie itself (a test SWF built from the merged HUDRadial: the
open wheel frame, each slot's real icon from sharedlibrary.swf, the selection glow). Not yet
compared with a capture.

**Two wheels, one shape.** `HandsIcons.weaponScrollBar` (RB, "SELECT WEAPON") and
`HandsIcons.abilityScrollBar` (LB, "SELECT PLASMID") are the same 8-position radial, both centred
at stage (662, 340) (HandsIcons at 179.2,-25.95 x1.75; the bars at -393,209 inside). Frames 1-5
open it (the slots scale out from the centre), 5-10 hold it open, 11-14 close it; frames 15-78
are the PC "top bar" layout, which the pad build does not use. The title ("Do Not Translate" in
the movie) is the highlighted item's name, filled at run time; the centre disc is
`SelectedWeaponIcon` / `SelectedAbilityIcon`.

**Slots fill in a fixed order** - `AddWeapon`/`AddAbility` put each new item in the first empty
index (`findEmpty`), `RemoveWeapon` splices the list closed:

| Index | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| Position | up | down | left | right | up-left | up-right | down-right | down-left |
| Icon `_rotation` | 0 | -180 | 90 | -90 | 45 | -45 | -135 | 135 |

An empty slot (`contents` frame 2) draws NOTHING - no ring, no spoke - so the wheel's shape is the
stage: 2 items = a vertical pair, 4 = a cross, 6 = a cross plus the two upper diagonals, 8 = the
full ring. Each slot (`wpnMenuN` / `abilityMenuN`) idles at frame 1 (contents at half
brightness, glow alpha 0), plays 2..38 to the selected glow, 39/40 out.

**Stages.** `MaxWeapons = MaxAbilities = 8`. Weapons: wrench, pistol, machine gun, shotgun,
grenade launcher, chemical thrower, crossbow and the research camera (the HUD files the camera as
a weapon; `SelectWrench`/`SelectResearchCamera` exist) - up to all 8. Plasmids: the wheel shows
the EQUIPPED active slots: `ShockPlayer.BasePlasmidSlots = 2` (4 in the DLC challenge maps),
grown by "Plasmid Slot" upgrades (`ActiveGeneticSlotUpgrade`, Gene Bank) to 6 - indices 6 and 7
stay empty. With 0 items the wheel never opens (`slotsFilled == 0` returns); with 1 the bumper
just selects it (no wheel).

**Input, exactly as the movie reads it.** `UpdateRadialAxis(x, y)` gets the stick; thresholds
`RadialCenterThreshold 0.5`, `RadialThreshold 0.2`, `RadialMidrangeThreshold 0.9`,
`RadialFarThreshold 0.901`. Diagonals win first (|x|,|y| > 0.2 and both inside 0.9), then the
cardinals need the far ring (> 0.901) with the other axis centred (< 0.5). An index beyond
`slotsFilled` is ignored. WEAPONS are PENDING while RB is held (`ContextSetPendingWeapon` ->
`MGPendingWeapon`) and committed on release (`RBReleased`: plays 39, `SelectedWeapon`,
`SelectWeapon`, "UISelectedWeapon"); PLASMIDS switch the moment the stick lands
(`ContextSelectAbility` -> `SelectAbility`). A bumper TAP with no stick cycles to the next
(down) or previous (up) weapon that has ammo (`AmmoTotal > 0`), or the next plasmid. Opening the
other hand's wheel swaps hands first when `AutoSwap` (`SwitchHandModes`). Release sends
`UnKillLook` and `ForceUnPause` - the wheel holds the look and the game while it is open (the
opening half is native). The ammo-type selector is separate: `ammoScrollBar`, three
`ammoMenu` rings, bottom left.

### The HUD movie's call routine - the wheels' stage seam (2026-10-15, tools\ida\fw1/fw2)

Every call into a gameswf movie BY NAME goes through one routine:
`void __cdecl CallMethod(UFlashMovie* movie, const char* method, const char* printfFormat, ...)`
at **+0x427220** (`patterns.h kFlashCallMethodRva`, prologue verified on both sides of the
relocated SEH push). It returns at once unless `movie+0x114` (the gameswf movie interface) is set,
formats the arguments and invokes the ActionScript function. **Both kinds of caller reach it**: the
C++ HUD updaters (158 literal method names at 277 call sites - `AddWeapon "%ls, %ls, %d, %d, %d"`,
`AddAbility "%ls, %ls"`, `RemoveWeapon "%ls"`, `SelectWeapon "%ls"`, `SetHealth "%d, %d"`, ...)
and the UnrealScript natives `execCallMethodVoid/Int/Float/FloatFloat/String/...` (+0x427480 ..
+0x427CA0), which pass the FName's ANSI text. So `CallHUDFunction('OpenWeaponMenu' | 'RBReleased' |
'OpenAbilityMenu' | 'LBReleased')` - what `OpenWeaponMenu`/`CloseWeaponMenu` (the XENON_RB / LB
bindings) send - arrives here too. Movies are fetched by name through `GetPlayingMovie` (+0x43E220:
a linear search of the GUI controller's playing list comparing the FName). The movie's filename is
the string at `movie+0x40`, the same field screens.cpp reads; the HUD is `HUDRadial.swf`
(`HUDPC.swf` on mouse and keyboard). Another trap: `AddAbility` is ALSO sent to the
`PCWeaponSelection` movie, so a mirror must filter on the movie.

`wheel_state.cpp` hooks it (observe, then forward every call unchanged: the routine reads only what
its format asks for, at most 27 dwords at any known site) and rebuilds both wheels' slot lists and
open state (`wheel_mirror.h`). The wheels ignore the stick until their open animation reaches frame
5 (`weaponScrollCycling`/`abilityScrollCycling` = false, about 210 ms) and act only when the stick
crosses into a wedge (`CheckRadialForChange`), so the hand dial holds neutral for 250 ms after the
wheel shows and then steps to the slot.
**2026-12-11 (headset + sim):** a wedge only counts when the stick enters it FROM THE CENTRE.
Before this fix the dial stepped straight from one slot's vector to the next. Only the first pick
of a press reached the game (6 slot changes, 2 `UpdateRadialAxis`), and the wheel committed that
first pick. Now, on each change, the dial sends neutral for `Config::reenterMs` (60 ms) before
the new vector. Sim, same hand path: before, 2 calls and the first pick equipped; after, 6 calls
and the last one (Shotgun).

### The menu's version line, through the same call routine (2026-12-18)

- **Who writes it.** The menu movie asks for it with the console command `GetVersionInformation` (its `RefreshVersionInformation`).
  `FlashGUIController.GetVersionInformation` joins the localized `VersionText` ("Version") and the native `GetVersionNumber`, then calls `SetVersionText` on the playing `Pause` movie through `CallMethodString`.
  On the Legacy Edition exe the text is `Version 1.0.29852` followed by a line break.
- **Where it lands.** `SetVersionText` fills the text field `version_txt` (`pause.swf` and `pausePC.swf`), in the main menu's bottom-left corner.
- **What the headset view shows of it.** Only the end of the line: the vanilla text reads as `1.29852` in the simulator, and every line we tried lost the same width at its start.
  A second line of ours (after the game's break) kept only its last characters, so the mod's version goes on the game's own line.
- **How the mod adds its own.** The call reaches the movie call routine (`kFlashCallMethodRva`) with the format `%ls`, so `wheel_state`'s detour on that routine passes another first argument.
  `menu_version.cpp` builds it: the game's text without its trailing break, three spaces, `VR mod` and `BVR_VERSION`, then the break again.
  Simulator, both eyes: the line reads `1.29852   VR MOD 1.3.0` (the menu font has capitals only).
  Nothing is allocated in the engine: the movie copies the text, and the buffer is static.
- **Simulator caveat (CrossOver + DXMT).** In some runs the main menu draws with missing glyphs or a black logo, the game's own version line included.
  Judge this line on a run where the menu items and the logo draw whole.

### The main menu's 2K services (2026-12-26, Ghidra and the menu movie's bytecode)

- **What it is.** The Legacy Edition connects to 2K's service (the "DNA" library) from the main menu. `PausePC.swf` shows it in four places:
  the box with "connecting" in the middle (`MessageBoxGroup`), the account status with the 2K logo at the bottom right (`NXAccountOption`), the panel titled NEWS (`PromoUI`), and full-screen messages before the menu (`PromoUIPopup`).
- **What starts it.** The movie's title page sends the console command `CheckHasProvidedProfile`, whose handler (+0x63E3A0) calls the service's start (+0x648280), and then goes to the main menu by itself.
  The start reads the rewards of a linked account from the offline cache (+0x640490, `Entitlement\UserEntitlementB1.cache`), and only then connects: `int32_t* __cdecl CreateContext(out, key, secret, options)` at **+0x96BBA0** (`patterns.h kCreateOnlineContextRva`, found from the log text "Unable to create DNA context" after its call).
  It returns the address of the service's handle. On -1 the start skips every request and the "connecting" box: this is the game's own path for a failed connection.
- **After that** the service's tick (+0x63EF50) returns first thing while the handle is -1, so nothing connects again, and no news, message or account page comes.
- **How the mod turns it off.** `menu_online.cpp` hooks `CreateContext` and returns -1 without calling it (F10 Display > Main menu > Turn off 2K services, on by default).
  The setting is read once a run, at the game's first try to connect.
  Saves and Steam do not use this service, and the pause menu keeps "2K account rewards" for an account linked before. Linking an account and getting new rewards need the setting off.
- **The account status** is not up to the service: the movie's main menu page (frame 28 from 0, `kMainMenuPage`) shows the clip each time it opens, and the clip has no empty frame.
  The mod sets `_root.NXAccountOption._visible` to 0 after each step of the movie on that page, with the movie interface's `set_variable(path, value)`: slot 22 (+0x7D7D90), which jumps to the same slot of the movie's root (+0x7DE980).
- **With the live lighthouse** the stock game shows the "connecting" box over the scene: replaying the title page connects again, and the tick, which works on the menu only while the map is Entry, is late to take the box off. The account status then reads OFFLINE.
- **Testing it.** Compare a start with the setting on and one with it off, about 1 s after the menu shows. The log has one `[menuonline] 2K services:` line a run.

### The crash while a save loads (2026-12-27, a minidump and Ghidra)

A heap failure (0xC0000374, a block freed twice) on the loading screen's own thread, while the game thread was
loading the HUD movie. No code of the mod is on the stack.

- **The list.** `FD3DGameSWFRenderHandler11` (vtable `0x11B60EC`) keeps every Flash texture in an array: data at
  `+0xDC`, count at `+0xE0`, capacity at `+0xE4`. A texture's `+0x2C` is 1 while a movie holds it;
  `~FBitmapInfoD3d11` (`0x7712A0`) sets it to 0.
- **The purge, `0x772290`,** walks the array from the end. For each texture with `+0x2C` at 0 it calls the deleting
  destructor, moves the rest down and then lowers the count. The start of every draw (`0x772BA0`) and the
  handler's destructor (`0x771620`) call it.
- **The appends** are inline in the texture creators (`0x772590`, `0x772710`, `0x7728B0`, `0x772A00`): read the count,
  write count + 1, store the pointer in the old last slot. Neither side takes a lock.
- **The loading screen, `0x590700`,** is the Run of `FShockLoadingMovie`'s thread (slot 1 of its vtable). It draws its
  movie every 33 ms while the game thread loads the level and its movies, so the purge and the appends overlap.
- **What the dump proves.** The purge reached the free through `0x3F0B40`, the deleting destructor of the base class
  (vtable `0x1169FD0`), not through the texture's own (`0x770B20`, vtable `0x11B15C0`). A texture carries the base
  vtable only after its own destructor has run, so the list named a texture that was already deleted.
- **What is inferred.** The order that gets there: the game thread reads the count, the purge removes an entry and
  lowers it, the game thread writes its old count + 1. The slot the move left behind counts again, and it still
  names the texture that was last: that one is in the list twice.

The fix (`swf_purge.cpp`) hooks the Run to learn its thread, and the purge to skip it on that thread. The next draw
from any other thread deletes what has gathered. The creators found are called from the game thread only during a load.

Addresses: the crash stack gave the purge and the Run by return address; the creators are the other users of
`+0xDC`/`+0xE0` in the same class; both prologues are checked before the hooks go in.

### The quest arrow (2026-12-28, Ghidra and the UnrealScript corpus)

The arrow to the current goal is not part of the HUD movie: it is an actor of the class `GPSArrow`, a mesh drawn in the foreground depth like the hands.

- **The direction.** `0x1EED00` finds the way to the goal, turns the arrow, and shows or hides it.
  It was found through its reference to the string `ShowGPSArrow`.
- **The place, `0x1F0C90`.** Every frame it puts the arrow at the view's position plus one of four vectors of `ShockPlayer`, turned with the view: `GPSOffsetWidescreenPC`, `GPSOffsetPC`, `GPSOffsetWidescreen` and `GPSOffset`.
  It was found as the only function that reads all four offsets together.
  They are 20 to 29 uu ahead and 7.5 uu up, and 100 uu are a meter.
- **The size, `0x20A010`,** is the native `UpdateAnimation`.
  On every step of the appearing and the hiding it writes `DrawScale` as the class default times the progress, plus the pulse times `PulseSizeModifier`.
  A size written on the actor alone would therefore last only until the next animation.
- **Why the headset shows two.** Stereo draws both eyes from one placement, made for the left eye's camera.
  The left eye has the arrow in the middle and the right eye far to the left: 16.6 degrees apart, measured in the simulator.
  AFW gives every frame the camera of its own eye and a placement of its own, so there both eyes see it in one direction.

The fix (`quest_arrow.cpp`) multiplies the four vectors, the class's `DrawScale` and its `PulseSizeModifier` by 8, by name through the property lookup.
The arrow looks as big and as high as before, and in Stereo the eyes see it 2.1 degrees apart, like the wall behind it.
It is still drawn over the world, so a wall nearer than the arrow does not hide it.

## 2026-12-12 - Enemy health arc mask, and the death sequence in the headset

- **gameswf masks were leaking into the HUD capture.** `hud_capture.cpp` `fix_blend_alpha` forced the alpha write
  on, including on the blend states gameswf uses for MASKS, which have every channel off and go to the stencil only.
  Each mask's shape was then written into the capture as a dark, half-transparent patch. The enemy health arc's
  `Darkener` (HUDPC sprite 154, an animated clip mask over a dark fill) showed as a polygon. Alpha is now forced
  only on states that already write colour. Accepted in the headset.
- **The death, as the headset shows it.** The pawn's `Dying` state, then `Teleporting`, then back to
  `ShockPlayer`, lasts about 7 to 8 seconds. The first death of a game also pushes a popup, `Warning.swf` ("being
  sent to a Resurrection Station"), which is kept as a readable panel; full-view it was too large to read.
  - **The Vita-Chamber camera** renders with its own field of view, which trips the core's fov-mismatch leg.
    `screens.cpp` `death_watch` turns on stereo cinematics for the stretch.
  - **The effect's full-screen draw** samples a texture of its own size, so the HUD capture redirected it to the
    HUD panel, where it floated as a screen in the middle of the view. `bvr::hud::set_all_in_frame` keeps every
    HUD-target draw in the frame. The first death's `Warning.swf` opens in the middle of this, so the routing lets go
    while a screen is up: in the frame the message filled the whole view (2026-12-27).
  - **The resurrection's white fade** is the depth-of-field pass (it samples a copy of the depth buffer), which the
    core draws over the whole view by itself. The in-frame routing ends with the death states: held longer, it drew
    the HUD of the next seconds over the whole view too, the prompt for the chamber's doors with it.
  - **The closed Vita-Chamber.** The pawn is back in `ShockPlayer` while its chamber is still shut.
    The pawn's `ClosestResurrectionStation` names that chamber, and the chamber's own state is `DoorClosed` until the
    player opens it (`DoorOpening`, then `DoorOpen`).
    The aim lasers stay hidden from the death until that state changes (`menu_hands.h` `out_of_play`).

## 2026-12-28 - Films and fades over the live view

- **Two movies cover the whole view during play.** `GenericBinkContainer.swf` plays a film over it, such as the green one of a
  harvested Little Sister. `Fadeout.swf` and `FadeIn.swf` darken it, such as before a bathysphere leaves.
- **On the HUD target they were cut up with the HUD's pieces,** so the player saw black or green rectangles.
  `screens_plan.h` `is_view_film` names them, and while one is on top of the movie stack `set_all_in_frame` keeps the HUD
  target's draws in the eye images. The lasers hide meanwhile. A screen that opens over a film still gets its panel.
- **A fade has the HUD under it, which the game goes on drawing.** In the eye images it was laid out over the whole view until
  the fade grew dark. So a fade over the live view stays on the HUD target, and `hud_elements` `fill_fade` shows only a few
  texels of its corner, where nothing but the fade draws, stretched over the view. The HUD hides until the fade is over. On the
  flat screen a fade is still drawn into the frame, as the game has it.
- **The fade out of the main menu** has its own path (`set_full_view`), so the rule leaves the menu's scene alone.
- **`Bathysphere.swf`, the board of stations, is a screen with a list to choose from,** so it gets a panel like the pause menu.
- **The ending movies, the credits and the brightness screen are panels too.** Opened from the main menu, the credits and the
  brightness screen stay on the flat screen: the menu's sign would hang in front of a panel.
- **The ending and the credits after it always stand on the flat screen** (`panel_plan`), whatever the Menus row says and also in
  a scripted scene. `ActionEndGame` hides every movie, the HUD too, before it plays the film, and the world is not drawn under
  it. With the HUD gone there are too few swf draws for the test that finds a screen without a world, and the film was stretched
  over the view. To see it: `exec hideallmovies`, then `exec playmovie EndingMovieSavedGatherers` (about a minute, then the
  credits by themselves; the menu button ends them).
- **The room snapshot is not taken while the HUD is drawn into the eye images.** It would otherwise keep a darkened picture and
  show it behind the loading card.

## 2026-12-28 - The film of a plasmid's preview

- **`PlasmidTrainingContainer.swf` holds only the frame and the subtitles.** The engine draws the film first, as one draw of 4
  vertices with blending off and only the colour channels written. Then comes the frame from `sharedLibrary.swf`, whose inside is
  glass of about half alpha.
- **The film's shader returns alpha 0.** The HUD capture stored that value, so on the panel only the glass covered the world and
  the film looked see-through.
- **A draw with blending off covers what is under it,** so `fix_blend_alpha` reports it and `blit::opaque_alpha` repeats it,
  writing alpha 1. No blend state can write a fixed alpha in the same draw.
- To see it: A at a Gatherer's Garden, then Y on a plasmid. In the simulator send `vrinput test press Y 250` through `game-cmd.ps1`.
