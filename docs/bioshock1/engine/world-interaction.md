# BS1 engine notes - World interaction

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## 2026-12-14 - Hands in the world: true depth, line checks, Havok pushes

What `hand_contact.cpp` depends on. The tuning values are in its constants.

**Viewmodel depth.** The arms and weapon draw into viewport depth [0, 0.010] (measured 2026-10-10), so they cover
everything. `before_draw` widens each such DrawIndexed to [0, 1], and `after_draw` puts the game's viewport back;
the second callback is core `DrawTap::after_draw_indexed`, a purely additive change. Two consequences:
- `gun_flip::is_gun_draw` keys on the squeezed range, so the widening has to run after it in `tap_draw_args`.
- The squeezed range no longer reaches the depth buffer. `temporal.cpp` stops re-expanding it, so the DLSS/AFW
  hands mask, which keyed on that range, is empty while the widening is on.

**Script traces by name write nothing.** `Actor.Trace` and `FastTrace` called through ProcessEvent return success
but leave the parameter block untouched, even for a ray that must hit the floor. Both are native
(`intAActorexecTrace`/`FastTrace` exist), and `Spawn` and `SetLocation` work through the same path; the cause is
unknown. Call the C++ instead.

**Loading a saved game by name** (`quick_boot.cpp`): `UGameEngine::Exec` takes `LOADGAME <file name without .bsb>` and
only stores the name; the engine loads it on a later tick. It works from the map Entry, before the menu is used.
`LOADGAMEFROMINDEX <n>` indexes the Load Game screen's list and faulted from the main menu, with that list not yet filled.
`open <map>` starts a level. `-NOINTRO` on the command line is read where the engine plays `IntroMoviesList`.

**ULevel::SingleLineCheck** (`patterns.h`; derived with objdump from the Legacy exe):
- **How execTrace was found.** Its native table entry `intAActorexecTrace` holds no code pointer in the file; a
  static initializer writes the exec thunk (+0x55A440) into it.
- **What execTrace does.** The thunk reads its nine parameters by `Step`. Missing optionals fall back as follows:
  TraceStart to Location, bTraceActors to a bool of the actor at +0x304. It then calls XLevel (actor +0xFC) through
  vtable +0x168, the slot 0x34 after DestroyActor's, which holds +0x5461B0 (`ret 0x1C`).
- **The call.** thiscall(FCheckResult&, AActor* Source, const FVector& End, const FVector& Start, DWORD flags,
  const FVector& Extent, int 0).
- **FCheckResult:** +0x4 Actor, +0x8 Location (the box centre where it stops), +0x14 Normal, +0x20 Primitive,
  +0x24 Time (init 1.0), +0x28 Item (init -1), +0x2C Material.
- **Flags execTrace uses:** 0x86 for the world, 0xBF with bTraceActors, | 0x1000 for material, | 0x80000 always.
  Havok props (`PhysicalReactiveActor`, Physics = PHYS_Havok 1) are hit only with the actor flags. World flags pass
  through them, so a prop never blocks a hand.
- **Guard.** The slot must hold that RVA or nothing is called, as with `second_hands.cpp`'s DestroyActor.

**Pushing props** uses Actor's Havok script API through `script::call`: `HavokActivate`, `HavokGetLinearVelocity`,
`HavokSetLinearVelocity` and `HavokImpartImpulse` (impulse, position). In the sim, a swept hand moved a prop off the
spot a ray had just hit.

**Solid hands.** Each hand is a chain traced against the world: head to wrist, wrist to knuckles, knuckles to the
weapon's tip. A link that hits geometry moves the whole hand back by what went in.
- **Getting the correction to every consumer.** The correction is turned into an XR offset through the linear part
  of `xr_pose_to_game`, read from three probe steps. Core then adds that offset to every hand-pose consumer
  (`set_hand_offset`), so the drawn arm, the aim ray and the laser all follow; `get_hand_pose_raw` reads the
  controller without it.
- **Order.** `hand_contact::on_calcview` must run before `aim::on_calcview`.
- **Tip length.** A gun's tip is its drawn muzzle, taken from `aim::barrel_offset_cm`, plus the F10 "Weapon reach".
  The wrench has no muzzle socket, so it uses a fixed length.
- **Latch the gun's length.** The muzzle is read off the drawn gun, which sits where the correction put it. A live
  value therefore feeds back into the correction and the gun shakes along its barrel at a wall. The length is
  measured only while the hand is free and held while it touches.

**Head in walls.** CalcView traces from `baseLoc` (the body's eye, inside the pawn's collision) to the head, after
the HMD and anchor offsets and before the eye shift. The result either stops the head at the trace's end, or drives
core's comfort veil: a head-locked 32 x 32 quad whose opacity follows the depth. Testing note: a sideways lean in
the sim barely reaches a wall, because the body follows the head and the pawn's collision stops it first. Test with
the floor (`head pos 0 0.1 0`).

**Blocking volumes.** `BlockingVolume` has bWorldGeometry on and bBlockZeroExtentTraces off (its script defaults), so
a box trace with the world flags stops at it and a line passes through. The head's box therefore met invisible walls:
on 1-Medical, camera (-21781.7, 1806.8, 7654.8), one stands 33 UU behind the body and the drawn wall about 170.
`surface_stop.h` looks past a volume with a line, for the head, the hands, the gun's box and the swing that pushes props.

**Measure frame rate on Release only.** The Debug DLL ran the sim at about 80 fps against Release's 90 cap.
Against that cap, these features cost nothing visible. `[contact]` logs its own game-thread cost every 5 s.

## 2026-12-14 - Pickup size: which actors, which size, what saves keep

`item_scale.cpp` resizes the pickups in the world (F10 Hands > "Resize pickups", on by default, and
"Pickup size", default 0.76). It sweeps the level's actor list every 250 ms from the hands tick.

- **Which actors.** The class name decides: a name ending in `Pickup` (every placed or dropped subclass
  of ShockGame's Pickup), `Smoking_Pipe`, or a name starting with `NarrativeCollectibleItem` (the
  collectibles). The list comes from `attach_census::level_actors`, read through the live hands actor;
  with no hands (the main menu, a load) the sweep waits and tries again.
- **Which size.** The target is the class default DrawScale times the setting times the hands' size
  over 0.78: `class_defaults(cls)` + `kActorDrawScaleOffset` (Actor +0x2AC, the field derived in
  "DrawScale, finally"), x setting x `bones::m4_arm_size()` / 0.78. So the pickups follow "Hands and
  arms size" as the weapons do. A class default outside 0.01-20 is not trusted and the class is left
  alone. The write goes through `bones::write_draw_scale`, the same dirty protocol as the weapons.
- **Weapons larger than the one in the hand** (2026-12-27). Some weapons lie about as the player's own model at
  another size, so `item_size.h` gives them the held weapon's length instead of the pickup size: the held weapon's
  size times the player's mesh over theirs. In UU, longest side: `WrenchPickup` 100.6 and the splicers'
  `SpawnedMeleeThugWrench` 61.0 against 49.8, `GrenadeLauncherPickup` 124.7 against 82.4, both also as their
  `...And...Pickup` class. `PistolPickup` and `PistolAndStandardBulletPickup` draw the splicers' `WP_AI_Pistol`, 31.4
  against 48.0; the first has a class DrawScale of 2 and came out too long, the second has 1 and came out too short,
  so the class default is not used. The pickups of the other weapons come out no longer than the held ones and keep
  the pickup size (Tommy Gun and shotgun are the same length as the held mesh).
- **The research camera** (2026-12-28). The mod draws the pickup's own mesh, `WP_Camera.Pickup`, in the hand, so
  `ResearchCameraAndFilmPickup` takes the size of the camera in the hand times the hands' size and ignores the pickup
  size. At 0.55 of the mesh and hands at 0.72 both are 15 cm tall. Before, the camera was 11 cm in the hand (0.4) and
  25 cm on a table. From about 0.7 the hands sink into the body.
- **A splicer's weapon** is an `AIWeapon`, not a Pickup, and the game keeps it at DrawScale 1.0. Its mesh's origin is
  in its grip, so a smaller one stays in the splicer's hand. The flashlight (`SpawnedMeleeThugFlashlight`) is 62.4 UU
  long, far more than a real one, and the player holds none: it takes the pickup size. Left alone: the pistol and machine gun, shorter than the
  player's (31 UU, 65), and the pipe and machete (66, 64), which the player never holds and which are of a real size.
- **Never from the live value.** The game saves an actor's DrawScale, so a save made with resizing on
  holds the written size. Scaling the actor's own value would shrink the item again on every load;
  scaling the class default gives the same target every time. Shortcut: a pickup a mapper gave its
  own size gets the class size instead. Keep a per-actor record of the authored value if one of
  those looks wrong.
- **Turning it off.** From then on the sweep writes nothing. Once, it puts back the class default on
  each pickup in the loaded level whose DrawScale still equals what the sweep last wrote. A pickup
  at any other size is left alone. Levels not loaded now are not touched: a save made with it on
  keeps the written size there, also when the level is visited later with resizing off.
- **Checking it.** `vrhands iscale <f>` sets the size and logs every pickup with its DrawScale now and
  its class default (TESTING "Visible hands + weapon").

## 2026-12-15 - The whole gun against walls

`hand_contact.cpp` stopped a gun at walls by one line, from the knuckles to the muzzle. The stock, the magazine and
the sides went through. Now the gun's box is traced as well (F10 Hands > "Whole gun collides", on by default;
`vrcontact gun box|line`).

- **The box** holds every LOD-0 vertex of the gun's skeletal mesh at its reference pose (`gun_geometry.h` `kBounds`,
  measured by `tools\bsmesh\gun_bounds.py` from `BakedScripts\pc\ShockGame.U`). Its frame is a bone the engine's
  GetBoneCoords gives on the drawn gun (`muzzle::bone_coords`): the bone the `muzzle` socket hangs on, or `R_grip` on
  the crossbow, which has no muzzle socket. `R_grip` itself is no good as the frame of the others: its rest rotation is
  15-25 degrees off the barrel, so a box in it is far wider than the gun.
- **The size** is the drawn distance between the frame's origin and a second point over the authored one: `R_grip`;
  the muzzle socket on the shotgun, whose root is the frame and whose other bones (the pump, the shell) move; the limb
  bone `X_Larm` on the crossbow. The same distance checks the frame: the second point predicted from the table must land
  within 15% of the drawn one, or the gun keeps the line alone. The first frame of each gun logs
  `[contact] <class> box: drawn at <scale>x the mesh, frame check <err> uu off`.
- **Held like the muzzle's reach:** the eight corners are taken into the aim pose's frame while the hand is free and
  held while it is against a wall, since the drawn gun is where the correction put it. Each corner is traced from the
  knuckles with a 1 uu box, after the chain. A corner in geometry moves the hand out along the surface's normal (the
  check result's `Normal`) by its depth: moved back along the trace, as a link is, a side or the stock against a wall
  pushed the gun backwards (headset, 2026-12-15).
- **Not covered:** the wrench (a static mesh, still a line), the Tommy Gun's drum (a separate model on a socket), theper
  upgrades, and the reflection of a gun drawn in the left hand (the box is read off the engine's bones, which are not
  reflected; the boxes are nearly symmetric across the barrel except the chemical thrower's tank).

**Only a gun that is in the hand is measured** (2026-12-27). The box is read from the drawn gun. In the first frames
after a scripted scene, a hack or a teleport the gun is still drawn where it was before, and a box taken there reached
into a wall far off. While a hand counts as held at a wall its box is not measured again, so the hand and the gun stayed
up to 75 m away, still firing, until another weapon was drawn. `box_in_hand` (gun_geometry.h) refuses such a box.

## 2026-12-27 - The thing to use follows the eyes

F10 Controls > "Look at things to use them" (`GazePickup`, off by default; `gaze_pickup.cpp`, rules in `gaze_focus.h`).

- **How the game chooses.** `ShockPlayerController.UpdateFocus` is native and runs every 0.125 s (`FocusTestInterval`).
  It asks `eventPlayerCalcView` (`+0x1C37D0`) for the view, clears the controller's focus fields, and traces one line without
  width along that view, about 256 units long.
  What the line meets goes into `CurrentUseFocus`, `CurrentHackFocus` and `CurrentFocus`.
  `Use()` acts on `CurrentUseFocus` and traces nothing itself, so the button takes what this look found.
- **The game's help with aiming.** With `bUseStickyBasedFocus` (on by default) the controller's `ActionTarget` (`+0x8B8`), when
  there is one, is taken instead of the line.
  `GamepadPlayerInput.UpdateTargets` picks it: the usable thing nearest the middle of the view within `ActionTargetRadius` (0.4,
  about 20 degrees in the headset), from another `eventPlayerCalcView`.
  The script calls it only while the look stick moves, so the last choice stands while the head turns away; in the simulator a prompt
  stayed up that way with the head pointing anywhere.
- **Derivation.** The wide string `intAShockPlayerControllerexecUpdateFocus` is named by the native table entry at
  `+0x1688170`, which the static initializer at `+0x20828` fills with the exec thunk `+0x2C5A10`; the body is `+0x2C5A40`.
  Its call to `eventPlayerCalcView` is the `E8` at `+0x2C5AAD`, so the view hook sees the return address `+0x2C5AB2`
  (`patterns.h` `kUpdateFocusViewReturnRva`).
  `UpdateTargets` was found the same way: `intUGamepadPlayerInputexecUpdateTargets`, table entry `+0x168B158`, exec thunk
  `+0x49EB80` with the whole body in it, its call for the view at `+0x49EC81`.
  It writes only `AimTarget`, `ActionTarget` and five dwords after them in the controller, and the two previous targets in the input
  object (`+0x1D4`).
  At start the mod checks that those five bytes are a call to the function it hooks, and leaves the option without effect if not.
- **What the mod changes.** The view hook answers that one caller with the eyes' direction from the head's centre.
  Every other caller, the rendered view among them, gets what it got before.
  The fields are cleared after the view is asked for, so at that moment they still tell what the previous line found.
- **The same help for the eyes.** Without it the eyes had to be within about 2 degrees of a small pickup, while the head got it from 7.
  After answering the look, the mod runs `UpdateTargets` itself with the eyes' view and a radius of 0.15 (about 8 degrees), and keeps
  only its `ActionTarget`.
  `AimTarget`, which steers bullets and shows an enemy's health, is put back.
  When the head takes over again the eyes' `ActionTarget` is cleared, or it would stand until the look stick moves.
- **Keeping the choice.** An eye never rests on one point, and a thin line over a small pickup blinks its prompt.
  Once the eyes' line finds something to use, the line stays on the spot it met until the eyes have been more than 1.5 degrees
  off for 0.35 s, or more than 4 degrees off on two looks in a row.
  The eyes unseen for less than 0.4 s is a blink; longer than that, the head chooses, as in the original.
- **Where the eyes come from.** `XR_EXT_eye_gaze_interaction`: core turns it on when the runtime offers it and locates the
  pose only while the option is on (`vr::get_gaze_pose`).
- **Log.** `xr: eye gaze:` says whether the runtime and the headset have it.
  While the option is on, a `[gaze]` line every ten seconds of play counts the looks, those with the eyes tracked, and how far the
  eyes were from the held spot.

## 2026-12-27 - The use prompt beside the thing it names

F10 > HUD > "Use and hack prompts" > "At the thing" puts the name, the button and a container's list beside the thing the
button would take, chosen by the head or by the eyes. Off by default.

- **Which thing.** The controller keeps it: `CurrentUseFocus`, or `CurrentHackFocus` when there is only something to hack.
  Both are plain object pointers, read every frame (`focus_spot.cpp`).
- **Where on it.** A thing under 50 units in every direction: the middle of its render bounds (`Actor.GetRenderBoundingBox`),
  at their right edge as the head sees them.
  A pickup's `Location` is no use for that: it is the middle of a collision cylinder 44 units tall that the mesh lies in.
  A larger thing: the spot the look meets, when it meets that thing, kept until the look is 30 degrees away from it; a vending
  machine's `Location` is at its foot, about 120 units under the screen the player looks at.
  Otherwise its `Location`, as the game also takes what is only near the middle of the view.
- **The head anchor.** The camera stands the head-offset sliders' anchor away from the pose map, so a game point goes through
  `seen_point` before `game_point_to_xr`.
  Without it the prompt hung 28 units above the thing.
- **The placement.** The words start about 1.5 degrees right of that spot, with the name and the first button level with it, as
  large to the eye as on the panel and level with the head (`thing_pose` in `hud_elements_plan.h`).
  A thing nearer than 35 cm gets its prompt at 35 cm.
- **What it takes along.** The piece's rectangle is 0.525..0.850 x 0.300..0.620 of the capture, and the pickup lines, the "new
  diary" box and the dollars reach into it.
  Away from the panel those were cut in two, so the prompt takes only its own text and buttons (`prompt_parts`): the name starts
  at x 0.530, y 0.342, and an open container's button line above it ends at x 0.690.
- **Depth.** SteamVR depth-tests quad layers against each other, also where they are clear; the simulator does not.
  Two quads in one plane flicker, and a prompt behind the panel's quad is hidden when the panel is listed first.
  So the prompt lies wholly before or behind the panel (`clear_of_panel`), and is listed before the panel or after it to match.
- **Its own place.** In the headset the ammo count showed at the thing for a moment before the prompt did, although each submitted
  frame had the picture and the rectangle that belong together.
  The pieces off the panel share one image below the capture, and the prompt took the place there that the ammo had one frame before.
  The likely cause is that SteamVR can apply a quad's new rectangle and place before its new picture; this was not measured.
  So the prompt always has the same place in that image, empty while it is on the panel, and two places in the list of quads,
  before the panel and after it (`ElementCfg::held`). The one not in use is behind the head.
- **An open container** keeps its list up while the look is elsewhere and the focus is gone.
  The thing is then the `Owner` of the pawn's `InventoryManager.CurrentContainer`, and the list stays beside it.
- **The choice at a Little Sister** (harvest or rescue) stands on both sides of the view, and the prompt's rectangle ends at y
  0.620, between the rescue button and its word: the button went to her and the word stayed.
  While the choice is shown the prompt does not leave the panel, nor does any other piece that runs into it (`kChoice`).
- **After the focus is lost** the prompt keeps its place for 0.4 s, while the movie fades it out.
