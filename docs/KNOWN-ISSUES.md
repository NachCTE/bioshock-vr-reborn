# Known issues and review findings

The technical record of defects: what was seen, what was tried and what fixed it.
Whether a defect is still open, and who works on it, lives on the
[GitHub Project](https://github.com/users/NachCTE/projects/3): every OPEN entry names its board issue.
Fixed entries stay for one release so a tester log can be matched to the
build that closed them; then prune.

## BioShock 1

### Aim laser over everything and a frame behind without DLSS or AFW - FIXED (#141)

With DLSS, DLAA and AFW off, the laser and reticle were XR quad layers: drawn over guns and walls, and trailing the gun.
They are now drawn into each eye image in every mode and hidden behind the gun and walls (`docs/bioshock1/engine/aim-and-fire.md`), accepted in the headset (2026-12-28).
With the `LaserInImage` setting off they are quads again, whatever the render mode.

A first attempt (d2fea45, reverted in 9747b64) showed the beam in one eye at a time and trailing in the headset.
One flag for both eyes could switch off the quads for an eye that drew nothing; it is per eye now.
The simulator never reproduced the trailing: read the 5 s `in-image laser draws` log line after a headset run.

### The main menu turns flat after an item is chosen - FIXED 2026-12-18 (#71)

With the lighthouse scene on, choosing Continue (or any entry that loads a level) put the view on the flat screen over the
blurred room snapshot until the level was up. Seen on the Steam Frame on 2026-12-14.
The fade that the game puts up then was read like the credits, a movie for the flat screen. It now keeps the stereo scene,
and the loading board's flat screen stands on the scene's last stereo frame instead of the room.
Simulator, 2026-12-18: during the load the layer under the board is a projection with a different image per eye, where it
was a cube layer (one picture for both eyes).

### Start menu background changes shape on Continue - FIXED 2026-12-17 (#48)

Choosing an option on the start menu changes the aspect of the background behind the menu in the headset. Reported
2026-12-16, with the lighthouse scene off only.
Simulator, 2026-12-16: Load Game and the other pages of `PausePC.swf` keep the backdrop as it was.
Credits opens `CreditsContainer.swf`, the backdrop fill stops (`fill_menu_backdrop` asks for the pause panel) and the
movie goes back to the engine's fit.
Keeping the fill there was tried and reverted: the credits' text is laid out with the movie and lost its left side.
Only Continue showed it in the headset: it puts `Fadeout.swf` on top while the backdrop still shows, and the fill stopped.
Since 2026-12-17 the fill also holds under `Fadeout.swf` on `Entry`; in the simulator the fade keeps the backdrop's framing.
Confirmed in the headset on 2026-12-17.

### A square frame between loading and the game - WONTFIX (#49)

When a save finishes loading, the view turns 1:1 for a moment between the loading screen's last frames and the game's
first. Reported 2026-12-16; it only shows when the save is loaded with the research camera in hand.
The log shows the cause: the HUD becomes the top movie about 0.12 s before the flat screen gives way to stereo, and on
that change the screen drops the 4:3 shape for the frame's own, which is near square at 2750x2850.
Tried 2026-12-16: hiding the flat screen when the HUD takes over from another movie, first for 0.5 s, then until
stereo (3 s at most).
The headset still showed the square with the research camera in hand.
Judged too rare to be worth the code; reverted, and the issue closed, on 2026-12-17.

### Reticle flash as the grading card opens - FIXED 2026-12-28 (#142)

Taking a photo can show the camera's reticle in the middle of the HUD for a few ms. Patching the reticle's rect for
the card's first 200 ms did not help in the headset and was reverted.
Cause found 2026-12-28: the game hides its camera lens at every shot, and hiding an already hidden lens plays its
closing from fully visible.
The repeated call is dropped now (#332); reproduced and checked in the simulator, and not seen in a headset test.

### Research camera screen is the eye's scene re-projected - OPEN (#143)

The screen on the camera's back (since 2026-12-16 f) samples the scene of one eye along the lens rays, and both eyes see
that one picture (since 2026-12-28). It is not a render from the camera: what that eye cannot see behind a pillar is
missing, and past the edge of its image the picture goes out of focus. What the hands and the
camera cover is in it since 2026-12-28: they are set aside in the picture's eye until the world is drawn, which costs a
depth copy, two colour copies and two full-screen passes a frame. The model's texture is lit by a fixed term (no scene lights), and in the left hand it is
mirrored. The fingers take the game's own camera grip (its CameraFire still), not a grip solved against this mesh,
so they may cut into the body or stand off it until the placement is tuned (F10 > Hands > Research camera). The
photo's cone sits on the controller's aim pose, turned by hand to match the drawn lens. The grading card is shown as
the whole HUD capture, not cropped to the card; it showed blocks missing in one simulator capture, not looked into.
The photo on the card (2026-12-28) is the same re-projection, taken without the hands.
A real render from the lens was measured on 2026-12-30 and not built: the engine takes a third scene build (about 1 ms of CPU on 1-Medical, no fault), but its Present reaches the headset and halves the tick rate, so an option needs that frame hidden from the core and every per-frame pass of the mod first (ENGINE_NOTES, "A real render from the lens").

## BioShock 2

### Left-eye flicker (issue #31) - FIXED in s74, headset-confirmed

The hand/weapon "snap" in the left eye was the engine's dirty-flagged skeleton
update re-evaluating the hands inside pass 1 (never pass 2), after every repaint
site and before the mesh was drawn. Fixed by hooking that update and repainting
the driven pose the moment it returns (`vrbones wfix`, ships ON, F10 checkbox
"LEFT-EYE FLICKER FIX (s74)" is the in-headset A/B). Mechanism, evidence and
derivation: `docs/bioshock2/ENGINE_NOTES.md` session 74.

Review findings on the fix, all closed in the same PR (s74 code review):

| # | Finding | State |
|---|---|---|
| 1 | Hook thread id latched once at install; 0 if the rig resolved before the first Draw (fix silently inert, still reported hooked) | fixed: refreshed at every Draw entry |
| 2 | Saved-return slot never self-healed after a swallowed exception (fix silently dead for the session) | fixed: cleared at Draw entry and on world change |
| 3 | Hook installed from inside a hooked Draw / from the F10 render thread; one enable failure stuck forever | fixed: rig resolve and the checkbox POST; the game thread's poll lane installs; ALREADY_CREATED retries the enable |
| 4 | Six-point race probe ran unconditionally (~18 syscalls per stereo pair) | fixed: off unless `vrbones race on` / `diag31 on` |
| 5 | `pe_repaint` paid a VirtualQuery before the 48-byte sentinel compare on every ProcessEvent | fixed: compare first, validate on a hit |
| 6 | `vrbones status` invariant always read BROKEN (new repaint phases not summed) | fixed: all 8 phases summed; phase 4-7 window max drained |
| 7 | Engine numbers (update slot 0xA4, call site) lived in `bones.cpp`; log printed the call site off by one | fixed: `patterns.h` (`kSkelInstUpdateSlot`, `kSkelInstDirtyOffset`, `kSkelInstUpdateCallSiteRva`) |
| 8 | `[hudgate]` logged a false burn on re-arm and flooded with stereo off; `[pairEdge] unheld-right` flooded with pair pacing off | fixed: unconditional delta tracking, eye-tagged presents only, transition latch |

### Weapon scale flicker (big/small) - OPEN, not reproduced (#103)

Reported once on the flat window with the hand drive off (s74). A 74-frame
weapon-region sweep on a fresh boot was flat in both eyes. Suspects: foreground
FOV write cadence, weapon-profile / `wscale` writes, or long-uptime state.
Needs a long soak with `hash every 1` + the weapon-region metric.

### Game FOV option baked by a hard kill - OPEN (#102)

While the mod's game-FOV write is live, a crash or power loss leaves the written
value in `Shared.ini` as if it were the user's option (seen twice in s74:
`saved option 138`, real option 100). The restore only runs on a clean exit.
Candidate fix: write the restore value to a sidecar at write time and repair
on the next boot.

### Menu-transition HUD burn - REAL BUT NOT PERCEIVED, parked

Every pause open/close draws the HUD into both eyes' world images for ~3 pairs
(`[hudgate]` witnesses it 5/5). The user does not perceive it in the headset,
so it is parked; the instrument stays.

### Menus, loading screens and the pause menu off their 16:9 shape - FIXED 2026-12-17
The main menu showed stretched sideways, the loading screens cut on the left, and the pause menu sat low with its backdrop filling the near-square frame.
The flat screen now keeps the frame's shape, every gameswf menu and loading movie is letterboxed into a 16:9 band, and the pause menu's backdrop is sized into that band (`docs/bioshock2/ENGINE_NOTES.md`).
A thin line of the pause backdrop still shows above and below the band, because its vertical unit is measured, not read from the engine; accepted.

## Cross-game (core)


### Context-vtable detours ran on the OpenXR runtime's threads - FIXED 2026-10-10 (unverified in the headset)

The frame inspector's D3D11 context detours (draw, clear, set-RT, map/unmap, copy) fire for
every context in the process because the vtable is shared; Virtual Desktop's compositor
threads were found inside them. Any adapter seam on those detours (BS1's AFW depth tap, the
HUD and GFx classifiers) then ran on the runtime's device with our resources: seven identical
driver crashes under BS1's alternate frame warp. Fixed in `core/gfx/frame_inspector.cpp` (the
detours act on the game's device's contexts only). If a driver crash on a worker thread
recurs under any game, scan every thread of the dump for mod frames before reading anything
into the faulting one (`docs/TOOLS.md`, the dump row).

### The right eye trembles on head turns after a save - FIXED 2026-12-27 (#218)

Seen on a Steam Frame through SteamVR, in Stereo and in AFW, and gone after a resolution change.
Each eye has its own swapchain with 3 images, and a flat frame (a save, a load, a menu) went through the left one only.
The two rings then stood on different images until a resolution change rebuilt them.
In the headset, holding the rings one or two images apart starts the trembling and bringing them level stops it.
The simulator never shows the trembling, but its capture JSON gives each eye's `image` index, which must match within a frame.
`core/vr/eye_step.h` counts the difference, and the right eye's swapchain takes the missing turn before the next stereo frame.

### The left eye stands still while the headset's own menu is open - FIXED 2026-12-28 for BS1

Seen in the simulator in Stereo: after `focus lose` the left eye kept its old picture for seconds and showed black edges on a head turn, while the right eye was live.
While the session is not focused a present waits only 20 ms for the headset's next frame.
When a frame takes longer than that, the left present gave up and the right one took the frame alone, and at some rates every pair went the same way.
At `refresh 30` the left eye was 118 frames old after 4 s.
`core/vr/pair_drop.h` drops both presents of such a pair, so the next left one opens the frame for both.
BS1 alone turns it on; BS2 and Infinite keep the old behaviour (`docs/port-candidates/a-missed-frame-is-missed-by-both-eyes.md`).
`eyeAgeL` and `eyeAgeR` in the simulator's `state.json` show it: a healthy pair stays at 0/0.

### F10 panel swallow of the right trigger and stick - FIXED in s74 for BS2

The s63 controller-driven panel zeroed RT and the right stick for the game while
the overlay was visible. On BS2 the panel cannot be closed from inside the
headset (no F10 key), so one F10 visit killed fire and turning for the session.
Now gated to pad-drive mode (BS1 opt-in), the only mode where the swallow has a
purpose; the overlay logs SHOWN/hidden.

Left as-is, noted:
- BS1, pad drive on, right hand untracked, panel open via keyboard: RT and the
  right stick are still swallowed although nothing can click. Pre-existing s63
  behaviour; a `wants_pad_input()` predicate on the overlay would be the right
  home if it ever matters.
- With the panel open on the desktop, a BS2 wrench-swing pulse can still fire
  (the swing pulse was only ever swallowed by the same gate). Design question
  for the controller-navigation work, not a regression anyone hit.

## Simulator and tools (diagnostic-only)

- `hash every 1` copies each eye's full source texture and Maps it synchronously
  on the present thread every frame - a GPU drain that perturbs the pacing it
  measures. Nothing in s74 rests on it (the fix was A-B-A'd by counters and
  captures), but treat hash-mode timing numbers as approximate. Cheaper form if
  it ever matters: double-buffered staging (Map the previous frame) or a GPU
  downsample.
- `tools/eye-seq-diff.ps1` builds its line array with `+=` (quadratic); fine for
  minutes, slow for a multi-hour TSV. Stream the rows if a long soak needs it.
- Cleanup deferred to the healing session: `module_range()` in `bones.cpp`
  duplicates the image-range lookup that `capture_main_module` already returns;
  ad-hoc `eip - g_gameBase` RVA math could share a range-checked `to_rva()`;
  the two staging-copy paths in `xrsim_compositor.cpp` could share a helper.

## Repository hygiene (s74)

- Three s74 commit subjects run 73-75 characters (limit 72); the fix commit
  bundles the diagnosis levers with the fix. Left in history (rewriting a
  pushed draft branch was not worth it); split and shorten on the next one.
