# BS1 engine notes - Held guns and reloads

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## 2026-10-20 - A hand the clip puts on the gun is on the AUTHORED gun

The hands' clips (the two-handed hold, the reload) put the other hand where the gun's parts are at
the gun's authored size beside the game's own hand - the rig actor's DrawScale (0.8). The mod draws
the two at different sizes: the hands at the hand size (rig bone translations at size / DrawScale),
the gun's skeleton scaled about its grip socket (bone 43, the weapon's `R_Grip` at its origin) by
whatever `wskel_compose` wrote (Weapon size, times hand size / 0.8 while it follows the hands; 1.0
when the lane is dropped). So a clip point on the gun sits at `ratio = drawn weapon scale x rig
DrawScale / hand size` of its distance from socket 43 on the DRAWN gun (`two_hand_math.h
gun_ratio`, `on_drawn_gun`). At Weapon size 0.88 the ratio is 0.88 and the Tommy Gun's fore-grip
sat ~3.5 cm behind where the clip held the front hand (the tester: "an inch or two forward"); the
shotgun's long pump hid the same error. `m4_compose` maps the two-handed grab point and both carries
(the hold, the reload at the gun) through it every frame, so any size slider keeps the hand on the
drawn grip; `[twohand] the gun is drawn at ...` logs the ratio and the correction per gun and on
every size change. Derived from `wskel_compose` and the s86/s91 compose; not yet headset-measured.

## 2026-10-20 - A rigid holdable's centre, from its render bounds

The wrench has no skeleton (holdable +0x3FC null), so the gun-in-the-left-hand mirror had no centre
line to flip it about and used the grip socket's origin - and every weapon socket aliases bone 43 with
no offset (Session 91), so a mesh built off its own origin moved sideways by twice that offset into the
left hand. `Actor.GetRenderBoundingBox()` (native final, called by name; its FBox return is the parms
block's first 25 bytes: Min, Max, IsValid) is the drawn mesh's world bounds; taken back into the
actor's own frame through its Location (+0x1D8) and Rotation (+0x1E4, an FRotator) its centre is a
constant of the mesh, mirrored or not, since the engine draws the mesh with that rotation.
`bones.cpp rigid_centre` averages 16 frames per actor; the plane is its coordinate along the socket
axis the mirror flips, over the rig's DrawScale. Derived statically; not yet measured live.

## 2026-10-20 - A physics prop made at runtime (the dropped magazine)

From the UnrealScript corpus; not yet seen live. The visible magazine is `Weapon.AmmoModel`, a
`VisibleAmmoModel` actor (DrawType static mesh) attached to the gun at `AmmunitionModelSocket`, its
mesh the current ammunition's `VisualAmmoModel` (Tommy Gun `WP_TommyGun.TG_AmmoModel`, pistol
`WP_Pistol.PI_AmmoType`, shotgun `WP_Shotgun.shotgun_shell`; `ShowAmmoModel` swaps it per ammo type).
Dead enemies drop weapons natively (`ShockAI.DropWeapons`; an `AIAttachment` is
`bIsHavokPhysicsEventually` with a `StaticMeshAttachmentHavokDataClass`). For a prop made by the mod:
`Engine.HavokActor` is `bNoDelete` (level-placed only); `ShockGame.PhysicalReactiveActor` (a
ReactiveActor: static mesh, `HavokDataClass` `Engine.HavokSimplePhysicsData`, `Physics=PHYS_Havok`,
`bBlockActors/bBlockPlayers` false, telekinesis-able) is spawnable. The calls, all on Actor by name:
`Spawn(class, owner, tag, location, rotation, bNoCollisionFail, label)` (return after 52 bytes of
parameters), `SetStaticMesh`, `SetDrawScale`, `SetPhysics` (EPhysics: PHYS_None 0, PHYS_Havok 1),
`HavokSetLinearVelocity` / `HavokSetAngularVelocity (vector, optional name bone)`, `HavokIsActive`;
`LifeSpan` (property) removes it. The class comes from `Object.DynamicLoadObject("ShockGame.
PhysicalReactiveActor", Class)`, the class of classes being any class's own class. `dropped_part.cpp`
turns physics off before the mesh and size change and back on after, so the Havok body is built for
the magazine and not for the class's default cube.

**Live (12:21 headset run): `Spawn(PhysicalReactiveActor)` returned nothing every time**, though other
natives called by name work (GetRenderBoundingBox, the animation API). Unexplained; the game itself
spawns `NonPhysicalReactiveActor` at runtime (`SecurityCamera.OnKilled`, then `SetStaticMesh`), so the
drop now tries that class too, and `Hands.ApplyScriptedHandAttachment(class, bone)` - a SCRIPT function
whose bytecode calls Spawn itself, the spawned actor left in `Hands.ScriptedAttachment` - as the last
resort (cleared there, detached, `DrawPriority` 0 so it leaves the hands' foreground layer).

## 2026-10-20 - The first-person weapons, and how the reload clips hold their parts

The player's weapon meshes are NOT in the maps: they are in the script package
`Build\Final\BakedScripts\pc\ShockGame.U` (`ShockGame.WP_Pistol.WP_PistolMesh`,
`WP_TommyGun.TommyGunMESH`, every other gun, the ammo and upgrade static meshes, `SpentShell`).
UModel lists it (`-path=<BakedScripts\pc> ShockGame.U`) and exports its static meshes; our
`tools\bsmesh\bs2gltf.py --bsm <ShockGame.U>` reads its skeletal meshes and their clips (TommyGunMESH:
6 bones R_grip, TG_TommyGunBody, TG_AmmoClip, TG_PistonSOCKET, TG_Trigger, TG_Bolt, clip `Reload`;
WP_PistolMesh: 8 bones R_grip, pistol_body, hammer, trigger, barrel, over, DrumParent, drum, clip
`FastReload`). `PI_AmmoType` is the pistol's six ROUNDS (its cylinder is the gun's own bones);
`TG_AmmoModel` is the Tommy Gun's drum (the gun mesh itself has no drum).

`tools\blender\reload_pose.py` puts a gun's glb on the hands' `R_grip` and poses both by their reload
clips (hands `TommyGun__ReloadTommyGun`, `Pistol__FastReloadPistol`). The part bone's distance from
`Bip01_L_Hand`, units: Tommy Gun TG_AmmoClip 25 (0.267, the hand at the seated drum), 95 (0.567), 78
(0.933, the fetch - the clip has tossed the new drum), 50 (1.023), 18 (1.113, the hand pushing it into
the well), 20 (1.222, seated); pistol DrumParent 26 (0.466), 71 (0.756, the fetch - the new cylinder in
the air above the gun), 52, 36, 30 (0.89, the hand gripping it into the open frame), 30 (0.934). The
manual reload carries a part as the clip's hand holds it at the clip time it is held at, so the fetch
and insert now hold the clip at 1.113 (Tommy) / 0.89 (pistol) instead of the fetch time.

## 2026-10-20 - The held weapon's bone reads land before or after the size write

`manual_reload.cpp weapon_space` turns weapon space into the world from two bones of the held gun,
read with GetBoneCoords (`muzzle::bone_coords`), and their clip poses (`bones::weapon_bone_pose`, the
engine's own, before the weapon size). The factor between the two was measured every frame - and in
the 15:33 headset run it FLIPPED between 0.800 (the rig's DrawScale) and 0.708 (DrawScale x the
written weapon size 0.886), frame to frame, on the pistol (the Tommy Gun's reads were steady at
0.708). GetBoneCoords reads the skeleton instance's matrices, and those are sometimes the engine's
fresh evaluation and sometimes the skeleton lane's scaled write (`wskel_compose`). The drawn gun is
always the written one, so every carried part placed through the 0.800 frames sat ~11% of its
distance from the grip toward the grip - the pistol's carried cylinder "oscillated" between two
places, with Stereo as well as AFW, and never sat in the fingers (the captures afw-...153433 /
153712 show it 5-12 cm off the hand). The factor is now DrawScale (Actor +0x2AC) x
`bones::weapon_written_scale()` (what the lane last wrote); a disagreeing read is counted and logged
(`[reload] the gun's space: N bone read(s) disagreed with the drawn scale ...`). The hold time was
not the fault: `reload_pose.py` at 0.53 s shows the clip's left hand wrapped round the cylinder
(thumb over, fingers under), and the carry log puts the part ~14 units from the palm there.

**No separate cylinder mesh exists.** UModel's listing of `BakedScripts\pc\ShockGame.U` has these
static meshes for the guns: `TG_AmmoModel`, `shotgun_shell`, `PI_AmmoType` (the six rounds),
`SpentShell`, the upgrade attachments (`PI_UpgradeA/B/Balt`, `TG_upgradeA/B`, ...), `WP_WrenchMesh`,
`WP_RPG_Projectile`, ammo pickups - and no cylinder: it exists only as `WP_PistolMesh`'s own
`DrumParent`/`drum` bones. The UnrealScript corpus names no other pistol mesh
(`ShockGame.WP_Pistol.*` only). So a cylinder that falls as a WORLD object (out of the hands'
foreground layer, where the gun's own bones flicker and float on the floor - the 12:49 run) needs a
world actor that draws `WP_PistolMesh` with every bone but DrumParent/drum collapsed - a skeletal
mesh on a spawned actor, its own SkeletonInstance resolved and written like the held weapon's - and a
fall the mod moves itself (or Havok on a box around it). Not built: it is new engine work that cannot
be checked without a run. Until then the pistol's world prop is its rounds.

## 2026-10-20 - The reload clip shows and hides the magazine itself

`ShockGame.AnimNotify_SetAmmoVisible` (an AnimNotify_Scripted with one bool, `Show`) calls
`Weapon.ShowAmmoModel` or `Weapon.HideAmmoModel` on the clip's owner. `ShowAmmoModel` sets the
AmmoModel's static mesh to the pending ammunition's `VisualAmmoModel`, triggers its `AmmoUnHidden`
effect event and `SetHidden(false)`; `HideAmmoModel` is `SetHidden(true)` (Weapon.uc; only
`ShouldShowAmmoModel` is overridden, by the crossbow and the grenade launcher). So the gun's visible
magazine during a reload is the clip's notifies - and a notify fires only when the clip PLAYS across
it. The manual reload sets the clip's time as well as playing it (backward to the pouch after a
drop, forward over the stretch between the drum seating and the bolt), so a hide could fire and the
show after it be skipped: once in the headset a Tommy Gun fired with no drum on it. The mod now calls
`ShowAmmoModel` by name itself when a new part is taken from the pouch (the drum in the hand is the
AmmoModel, on TG_AmmoClip's socket) and once any manual reload that ejected has ended, refilled or
not (`[reload] ...: its magazine shown`). The notify times in each clip are not yet known (the
glTF export carries no notifies); a run with Weapons logging would list them.

## 2026-10-20 - Half-Life 2 VR's shotgun pump (prior art, concepts only)

Studied for parity with BS1's shotgun pump: Half-Life 2 VR's `hlvr\bin\server.dll` (Steam's
`Half-Life 2 VR` install), its strings and a headless-IDA decompile of the shotgun's post-frame,
primary attack and stroke handlers (the databases and output stay in the local IDA workspace; no
code is copied). What it does, in our words:

- **The pump IS the fore-grip.** The shotgun spawns a separate grabbable entity for its fore-end
  (`hlvr_shotgun_slide`, model `vr_shotgun_foregrip.mdl`, a kind of its `CBaseVRWeaponForegrip`). The
  off hand grabbing it is both the two-handed hold and the pump: there is no second grab and no "let
  go if the hand moves along the gun" - the grip button alone lets go. The hand is drawn on the
  fore-grip, which rides the gun along its axis.
- **A stroke is a ratchet, not a path.** The pump's position is one number, the fore-grip's distance
  from a point on the gun. While a back stroke is wanted, the weapon remembers the farthest-forward
  position reached and completes the stroke once the pump is `hlvr_shotgun_pump_distance` (default
  2, inches) behind it; then it remembers the farthest-back position and completes the forward
  stroke the same distance ahead of it. Going the wrong way only moves the reference. Each stroke's
  completion plays the weapon's stroke animation and sound and a controller rumble.
- **The stroke starts at the shot.** Firing sets a "needs a pump" flag and, if the fore-grip is held,
  sets the ratchet's reference to the pump's position at that moment - the hand can pump the instant
  the shot is out; nothing waits for an animation.
- **Fire is gated by the chamber, not queued.** With "needs a pump" set, the trigger plays the empty
  click and pushes the next-attack time on a little; it fires nothing. The forward stroke clears the
  flag and sets the next-attack time to the end of the stroke animation.
- Its pistol slide (`CBaseVRWeaponSlide`) completes a rack the same way: the grabbed slide's
  displacement toward the muzzle direction from where it was taken, a 0.8 threshold.

**What BS1's shotgun takes from it** (`reload_rig.h` Pump, `manual_reload.cpp`, `two_hand.cpp`): the
two-handed fore-end hold is the pump; while a stroke is in progress the hold lets go only when the
grip comes up (the 15:37 run lost it mid-stroke - "the hand slid off along the gun" - and the gun
pumped itself); strokes are ratchets of 6 cm in the DISTANCE BETWEEN THE TWO CONTROLLERS (as HL2VR
measures its pump from a point on the gun; from the farthest apart / closest since the stroke began,
re-based at each shot's clip), the clip following the hands over 9 cm and playing the rest of the
stroke at the catch; hands 2.5 cm closer during the recoil start the stroke (the clip is played on to
the pump); a trigger pulled while the pump waits buzzes the gun hand and fires nothing (the game is in
its Fire clip). The reload's own last pump (two Slides) completes at 6 cm too. Not taken: a
free-floating fore-grip entity (BS1's pump is a bone in the gun's own clip, so the clip's time IS the
pump's position).

**The first version read the front hand in the drawn gun's grip frame, and pumped itself** (19:33 run:
every pump "completed" 0.2 s after the shot, untouched). The Fire clip moves the drawn gun - the recoil,
and the pump's own motion as the clip is played on - so the grip frame moved, the measured hand moved
with it, and the clip advanced on its own motion. A stroke must be read from the controllers, never from
anything the clip animates.

## 2026-10-20 - A carried part goes back to the clip through the gun's ratio, not the hand's

After the scale fix above the pistol's carried cylinder stopped jumping but still sat ~8 cm off the
fingers, toward the gun (capture afw-...193041), while the carry's own target was in the palm (~16
units, the log's `carry` lines). The step that takes the part's drawn position back into the clip's
space (`manual_reload.cpp carry`) undid only the gun hand's placement - its palm, turn and the hand's
size - but the drawn gun is a further `gunRatio` (0.92 here: weapon 0.886 x rig 0.800 / hands 0.770)
of the clip's gun about the grip socket (bone 43; "A hand the clip puts on the gun is on the AUTHORED
gun" above). So a part at arm's length came back 8% short, toward the grip; the Tommy Gun's drum,
held near the well, barely showed it. The carry now undoes the ratio about the drawn socket
(`HandPlacement::socket`, `gunRatio`, filled where bones.cpp places the gun hand).

## 2026-10-20 - Half-Life: Alyx's throw (prior art, concepts only)

From `game\hlvr\bin\win64\client.dll` (strings and the convar registrations, headless IDA; the
database stays in the local IDA workspace): a released object's velocity comes from a short history of
the hand's recent frames (about ten), not from the release frame - the frame with the highest speed is
found, and when it is at either end of the window the frame next to it is used ("0 frame is max
velocity, using -1 frame", "-9 frame is max velocity, using -8 frame"), so one noisy or decelerating
frame never sets the throw. The result is scaled by `vr_throw_velocity_scale`, default **1.6**, and the
spin by `vr_throw_ang_scale`, default 1 (WMR controllers have their own scale). BS1's dropped Tommy Gun
drum does the same (`manual_reload.cpp throw_feed / throw_velocity`): the carried part's world position
each frame, a microsecond clock, ten frames, the peak's inner neighbour, x1.6, handed to the Havok
copy's `HavokSetLinearVelocity` (`[reload] ... left the hand at N m/s`). Spin is not taken (the copy
keeps its fixed tumble).

## 2026-10-20 - Set, don't play, from a carry hold onto an insert; the shotgun's Fire clip after its recoil

The manual reload carries a new part with the clip held BEHIND its insert, where the clip's hand grips
it (Tommy Gun 0.30 s, pistol 0.53 s). Reaching the insert's first time by PLAYING the clip (`hold(...,
chase)`) runs it through everything between - for the Tommy Gun the spent drum pulled 63 units down and
the new one tossed up from the waist: "the mag teleports to the floor and shoots up into the gun in
under half a second" (19:57 run), and its AnimNotify_SetAmmoVisible hide/show could leave the drum
hidden. That first step is now SET (reload_rig.h `from_hold`, Output::seating), `ShowAmmoModel` is called
at it, and the clip plays only from there.

The shotgun's Fire clip after the recoil (about 0.25-0.40 s) is the game's ONE-HANDED pump: the gun hand
swings the gun up to present the pump (renders sgf-t0.750). The hand-back layered that gun-hand motion on
the controller for the whole clip, so the gun tilted up "in expectation" of the pump. It is now faded out
over 0.25-0.40 s of the Fire clip (`manual_reload::gun_motion_keep`): the recoil plays, the rest does not.
The fade times are read off the renders, not measured live.

## 2026-10-20 - Correction: the reload renders had the gun at a wrong angle

Every `reload_pose.py` render before this evening attached the gun to Blender's REORIENTED pose bone
(docs/MODEL_WORKFLOW.md, Traps), so the gun sat at a wrong angle against the hands; the hold times
chosen from those pictures are revised here. The tool now uses the game's bone frames and checks the
hands against the live recordings (0.1-0.9 units).

- **Pistol: the carry hold is 0.80 s, not 0.53.** At 0.53 the cylinder is still in the open frame
  and the clip's hand is only beside it; at 0.80 the hand holds the new cylinder between thumb and
  fingers on its way in (DrumParent 8 units from the palm). The "wrapped round the cylinder from
  below at 0.53" read above came from the wrong render.
- **Tommy Gun, 0.30 s:** with the drum (`TG_AmmoModel`) on its socket the gun now sits correctly in
  the right hand; the tester reports this hold good, so it stays.
- **The shotgun's Fire clip, gun hand against its first frame:** a kick 0.06-0.15 s (to 16 deg and
  35 units back), settling until about 0.45 s (still 16 deg, 19 units), then the swing up to pump one-
  handed (50 deg at 0.70). The gun-motion fade is 0.30-0.45 s.
- **The shotgun's reload clips do not move the gun:** `SG_Body` stays at (10.1, -3.7, -1.7) in model
  space through the start and every loop, and the gun hand turns at most 3 deg.

The live-game Tommy Gun change of the same evening: a dry gun's own reload does not drop the drum (the
hand pulls it, the program's first step); a reload the game begins with rounds still in the gun
(switching ammunition) still drops it.

## 2026-10-20 - The shotgun when it empties, and its last pump

Measured with the corrected `reload_pose.py`: `Shotgun__EmptyFidgetShotgun` and `Shotgun__FidgetShotgun`
hold the gun identically (the grip socket at the same place in the right hand, the left palm at the same
point on the gun, 49.8 / 15.4 / 16.0 in the grip's frame), and the reload clips move neither the gun's
`SG_Body` nor the gun hand by more than 3 deg. So "the empty weapon position" was not the game's: the
shotgun's own reload begins the moment it empties, its clip takes the free hand from the fore-end to the
pouch, and the two-handed hold - which aims from where the clip has that hand - let go and the gun
swung to the one-handed angle. Now (bones.cpp): while no reload runs, the free hand's bones are kept
relative to the gun hand's wrist; while one runs and the two-handed grip is still squeezed, they are put
back there, so the hold and the drawn hand are unchanged until the grip is let go
(`manual_reload::two_hand_allowed`). The reload's last pump is the pump between shots: a PumpHand phase
leaves the grip to the two-handed grip, and the same Pump ratchet works the end clip's pump (0.409-0.487
back, 0.532-0.676 forward), waiting for the hands instead of pumping itself. The recoil the gun hand
plays from the Fire clip is halved.

## 2026-10-20 - From the 21:07 run's recording: the grab lost after each pump; the grip pose

The shotgun recording (`poserec-20261020-211137`, 1567 frames, replayed with `pose_capture.py --record`)
puts the drawn free palm 5-6 units from `SG_Pump` through every shot and stroke (the hand IS on the
pump), and 26-35 units from it within 0.1 s after each pump completes - the log's "let go - the hand
slid off along the gun" each time: the hold's slide-off test came back on at the catch while the clip
was still returning the pump. The whole Fire clip (and 0.4 s after) now counts as the pump's.

The free hand's fingers are the clip's, and a clip can open them on the gun (the reload's end clip puts a
flat hand on the pump). Whenever the two-handed grip holds, the fingers are now the curl that grip had on
that gun at rest (latched while it idles held, per gun, on the free wrist) - "gripping should always make
it the grip pose". The replay also takes the IK arms now (each sleeve's palette affine is in the capture;
older captures carry the arm with the hand), so its wrists are no longer torn.

A dry Tommy Gun's reload waits at the drum; switching ammunition then (PendingAmmoSelection changing)
drops the drum as X does, and the game loads the new type when the clip ends.

## 2026-10-20 - A designed grip for a carried part (the pistol's cylinder)

The pistol's carry hold (0.80 s of FastReload) is the game's own pose, replayed exactly from a capture: an
open hand mid-toss, the cylinder resting on the fingers - and measured on the meshes the clip's index and
middle are 4-6 units INSIDE the cylinder there, so no curl of the clip's fingers can grip it.
`tools\blender\grip_solve.py` designs the hold instead, by the meshes: the part as an exact cylinder fitted
to its skin (the pistol's: length 7.97, diameter 9.55 - a puck, wider than long, and shorter than the hand
is wide, so laid across the knuckles the index and pinky miss it); `--hold rim` puts its face in the palm
under the fingers' bases, seats it out of the palm's skin, then closes each joint, base first, until its
own segment touches (a capsule sized from the finger's skin), backs off any joint whose skin goes deeper
than 0.3 - and checks the result on the deformed meshes. The pistol's: middle, ring, pinky and thumb on the
cylinder along 57-63% of their length, the index 37%, nothing deeper than 0.3. It emits each finger joint's
rotation against its parent and each part bone's pose against the wrist (`grip_pistol_cylinder.h`).

The mod applies it while the new cylinder is carried (`manual_reload::carry_grip`): bones.cpp sets the
left fingers to the solved rotations with the clip's own joint offsets, carry() places the part against the
clip's wrist and moves it with the hand's placement - and draws it at the HAND's size. The simulation
(`pose_capture.py --grip`, the mod's own math on the real capture) found that last part: the gun is drawn
at weapon size x DrawScale, the hand at the hand size, so the carried cylinder came out 15% small (radius
4.07 for 4.77) and every finger stopped ~0.3 short of it; at the hand's size (`set_weapon_part_scale`,
the hand's actor x placement scale over the gun's drawn factor) every finger and the thumb touch it
(nearest 0.00-0.05, nothing deeper than 0.28). It returns to the gun's size as the clip seats it.

## 2026-10-20 - A spare magazine in the hand, and catching a thrown one (the Tommy Gun)

The spare drum is a prop, not the gun's: `dropped_part::make_held` spawns the same runtime prop the drop
uses (ShockGame.PhysicalReactiveActor / NonPhysicalReactiveActor, the weapon's AmmoModel mesh and
DrawScale) with its physics OFF and the AmmoModel's DrawPriority (the hands' layer), then writes its
Location/Rotation fields every frame - with physics off nothing else moves it - and keeps its LifeSpan at
20 s while it is moved, so a spare the mod loses track of removes itself. Let go, it is released exactly as
a drop: physics off, SetLocation, then Havok with the hand's throw velocity, LifeSpan 90 s.

Where it is drawn: the reload clip's own hold of the drum (TG_AmmoClip against Bip01_L_Hand at 0.30 s of
TommyGun__ReloadTommyGun, `tools\blender\game_frames.py`: p 20.84 -14.71 -8.09, q 0.611 0.345 0.208 0.682,
Unreal axes, clip units) put against the drawn free wrist as the designed grips are, and the visible
magazine against TG_AmmoClip as it sits on the gun - measured in game while the gun is idle and steady
(`[reload] MachineGun: the visible magazine against TG_AmmoClip: ...`, AmmoModel's Location/Rotation
against the bone's drawn pose). So when the spare goes into a reload, the gun's own drum - carried from the
same 0.30 s hold - takes its place where it was.

Identity across loads: a prop handle is the actor, its class, its name index and its Level; it is used
only while all four read back the same AND the weapon in hand is in that Level (`dropped_part::alive`).
After a level change both are new and the old memory is never written.

Rounds to take a spare with: PlayerWeapon.Reload compares the gun's RoundsRemaining with
Holder.GetNumberOfItems(PendingAmmoSelection), and FireWeapon reloads an empty gun while that count is
above 0 - so the count includes the rounds in the gun; a spare is there while it is GREATER than them.

Catching: a thrown spare (or a new drum let go short of the well) is tracked 4 s; while the reload waits
at its Fetch with the well open, one whose drum bone (the prop less the measured AmmoModel offset) comes
within 15 cm of where the spent drum sat (the latch, recorded at the eject) is removed and the machine
seats the gun's own drum from the insert's last stretch, as a slap does.

## 2026-10-20 - The cock poses, frame by frame (the 21:11 recording)

`pose_capture.py --csv` now writes the free wrist's turn against the gun's attach bone and each finger's
curl. Across the recording's pumps: every shot's Fire clip keeps the free wrist at the rest turn (140, -7.5,
-60 deg, within 2) and the palm on SG_Pump (5-6 units) through the stroke - but its FINGERS open flat from
0.40 to 0.85 s (index/middle/ring curl 72/103/108 deg at rest -> 17/14/15), exactly the stroke, and the
pump waits at 0.75 with the hand flat. Which cocks looked wrong depended on where each stroke caught the
clip. The reload's last pump held the clip at 0.409 s, where its free wrist is turned 27 deg off the rest
grab (113, -18, -74) and 4 units over, its fingers half open (76/48/55) - the cock after a reload grabbed
differently. Both are now the rest grab whenever the two-handed grip holds: the fingers latched at rest
(the earlier fix), and the wrist at the rest turn against the attach bone, turned about the palm so the
palm stays on the pump (bones.cpp, the free-hand substitution).

## 2026-10-20 - The palette skins the game's bones, not the drive's: per-bone fixes

The 22:54 pistol captures had the solved cylinder grip in every bone the drive composed (each finger joint
0.0 deg from grip_solve.py's, the cylinder 0.02-0.04 units and 0.0 deg from the table, at the hand's
scale) - and the frame itself showed an OPEN hand with the cylinder on the palm. The palette route hands the
skinner the ENGINE's skin matrices with one rigid correction per hand composed on; the drive's substituted
pose (the grip pose's fingers, a designed grip, the free hand kept on the gun, the shotgun's wrist at its
rest turn) only fed the placement math. So the fingers never moved, and a substituted WRIST was worse: the
hand's correction was computed from it while the mesh kept the game's, putting the hand off its grab (the
22:57 shotgun "regrabbed way under the handle").

`palette::HandXform` now carries per-bone rigid fixes, composed on before the hand's correction:
fix_i = D_i * inverse(E_i), the drawn bone D against the evaluated bone E the skin matrix was made from.
bones.cpp fills them for every free-hand bone the substitution changed (`A` against `A0`).

## 2026-10-20 - The shotgun's clip motion, the spare's Havok body, a caught drum

- The 22:57 recording: the moment the shotgun emptied, the reload clips turned the gun in the gun hand
  ~40-60 deg and moved it 18-25 units (held there through the whole reload); the idle fidget moved it
  ~20. Only the Fire clip's recoil is layered now; every other clip's gun motion is 0 for the shotgun.
- A held spare is spawned at the gun's magazine and moved by its fields; its Havok body stays where it
  was built, so turning Havok on dropped it from the gun. Let go, the held prop is removed and a NEW drop
  is made where it is (drop()'s order: placed, mesh, Havok).
- Destroy on a caught drum left it falling from the well. Removal is now physics off, moved 100000
  units down, LifeSpan 0.1, then Destroy (`[drop] prop ... removed (Destroy ok|REFUSED ...)`).
- After an ammunition switch the game ends its reload and begins another for the new type; with the gun
  dry that one waited at the drum. A reload begun while Pending != Current ammunition now drops the drum.

## 2026-10-20 - The 23:21 run: the barrel axis, the kept free hand, the mirrored grip

- **The reticle 90 degrees left (Tommy Gun):** the aim's barrel axis is chosen once per weapon as the gun
  bone axis nearest the aim ray. At 23:21:57 it was chosen mid equip (`gun body -Y (0.77 with the aim
  ray)`) and kept until the weapon changed. It is now chosen only from a gun lined up with the ray (dot
  >= 0.9); until then the direction stays the controller's and the next frame tries again.
  Superseded (#217): the axis is always the gun body's +X (aim-and-fire.md).
- **The shotgun's left arm stretched as it emptied:** the free hand kept on the gun through a reload's
  start was kept against the gun hand's WRIST, and the reload clip moves the gun in that hand - the kept
  palm landed 27 units off the pump, past the muzzle (capture afw-...232138: palm in the grip frame 59.6
  19.1 -9.4 for the pump's ~45 14 15), 20 cm from the controller. It is kept against the gun's attach
  bone now.
- **Left-hand mode (mirrored hands):** the designed grip was solved for the left hand and only applied
  to it. Mirrored, the free hand is the right mesh drawing the left clip pose mirrored (m4_pose); the
  grip's joints are applied to the game's unmirrored left fingers and mirrored into the right ones, and a
  part pose against the left wrist becomes Mb^-1 * rel * F against the right one (W_R = mx W_L Mb, the
  mirror cancels; F flips the part's local Y, a symmetry of a cylinder or a drum) - the pistol cylinder
  and the Tommy Gun's spare alike.

## 2026-10-21 - The 00:17 run: the kept hand's first frame, the pouch's reach, the shell's hold

- **The shotgun's arm stretched as it emptied, still** (the 00:20 recording, frame 1879): the free hand
  kept on the gun through the reload's start was re-recorded FROM the reload clip on its first frame -
  the game's clip is live a frame before the manual reload says so (it starts in the gun hand's tick,
  after the substitution). The palm jumped 49 units off the pump and was kept there. The hands' own state
  (Reloading, which covers ProceduralWeaponReloading - the ammunition switch's) now decides: no rest is
  recorded while the game reloads, and the hand is kept from that first frame.
- **No spare from the pouch, all run:** the grip arbiter gives the squeeze to the nearest grab within
  reach. Idle, the Tommy Gun's reload offers its reach to the drum in the gun (1.6-2.2, out of reach), and
  the pouch's 0.5 was only used when no reach was set - so the pouch never won. In the pouch it is now 0.25.
- **The shell "above the middle finger knuckle":** carried at the palm (Phase::atPalm) by its bone, the
  shell's model (a separate static mesh on SOCKET_AmmoSocket at SG_Shell's origin) reached out through the
  back of the hand (the recording replayed with it hung on the bone). It is now a designed grip
  (`grip_shotgun_shell.h`, grip_solve.py `--part-mesh`): across the fingers, middle and ring on its side,
  the thumb over its end, nothing deeper than 0.16. The shell is 8.21 long, about the knuckle span (8.39),
  so the index and pinky pass its ends.

## 2026-10-21 - The 00:43 run: the hand-back's own "at the gun" carry, the spare's draw layer

- **The shotgun's free hand at the waist as it empties, still:** the earlier fix kept the substituted
  pose, but a second path draws the free hand: the hand-back's "reload at the gun" carry, which puts it
  where the clip has it against the gun - the clip's hand at the pouch. It stands down for a manual
  reload, by `manual_reload::active()`, which is a frame late on every reload's start (it begins in the
  gun hand's tick) and false between the clips of an ammunition switch's restarted reloads (00:45:27 and
  00:45:36: "the reload ended", a new SingleFrame the next frame). Each time the carry blended in (250 ms).
  `manual_reload::handles_reloads()` - the gun in hand has a manual-reload program - now stands it down
  from the first frame.
- **The Tommy Gun's spare invisible in the hand:** it took the gun magazine's DrawPriority (the hands'
  foreground layer), and an actor of its own there is not drawn; every drop that shows is in the world's
  layer. The spare is in the world's layer, its collision off while held, and moved by SetLocation and
  SetRotation (its zone and render bounds follow).
- **The shotgun shell:** the 00:45 recording has the gun's SG_Shell bone in the solved grip. If the shell
  still shows elsewhere, the shell actor is not following that bone; the pose files now carry the
  engine's own placement of the visible magazine (`ammo` line) and the replay reports its distance from
  every gun bone (`ammo_from_*`, `ammo_nearest_bone`).
- **01:29 run: the visible spare stayed where it was grabbed.** A prop made through the hands' script spawn
  (ApplyScriptedHandAttachment, then DetachFromBone) is still BASED on the hands: every SetLocation on it
  is refused (each one logged "now" at the hands actor's own location), and writing its Location field
  does not move what is drawn. `SetBase(None)` after the detach (`[drop] taken off the hands: ...`).

## 2026-10-21 - The 09:30 run: the front hand slides in a reload, the start clip, the spare as a driven body

- **The stretched arm, again (capture afw-...093344):** the kept hand was right this time - the palm on
  the pump, 6.8 units off - but the two-handed hold draws the front hand at the gun's anchor, and with the
  shotgun empty the real hand was 17 cm behind it and 14 up (pumping a dry gun, reaching to load). The arm
  was drawn out to the pump. While the gun reloads the front hand now slides along the gun with the
  controller (`s_reloadSlide`: the real hand's place along the anchor's line, within 30 cm), and sliding no
  longer lets the hold go (two_hand.cpp: slide 0 through a manual reload).
- **The hand pose flashing on an ammunition switch** (the 09:32 recording, frames 383/420/501/534): each of
  the four restarted reloads began with the 'SingleFrame' start clip, which put the free hand in its start
  pose, then the pouch's. Through a start clip the free hand holds as it was the frame before, against the
  gun (`manual_reload::start_clip`).
- **The gun in the gun hand** stays within 2 degrees of the idle hold through every reload clip (measured
  bone 43 against the right wrist over the whole recording) - the reload clips do not turn the gun in the
  hand; only the free hand moved.
- **The held spare (09:31):** SetLocation stayed refused with the base cleared, and the Location field is
  not what is drawn. The spare is now a live Havok body the hand DRIVES: each frame the velocity that brings
  it to the hand in one frame (HavokSetLinearVelocity) and the spin to the hand's turn
  (HavokSetAngularVelocity, the quaternion error over the frame time). Let go, it keeps the throw - no fresh
  drop in its place (that flashed a second drum at the gun's magazine). A removed prop is shrunk with
  SetDrawScale(0.001) before Destroy, which was refused.
- **The Tommy Gun's ammunition switch (09:32:15):** the switch ended the dry gun's waiting reload on the
  frame the drop was asked for, and the game's next reload already had Pending == Current. A reload begun
  within 1.5 s of a seen switch now drops the drum.

## 2026-10-21 - The 10:07 run: the approach to the free hand in a reload, re-evaluated

What the recordings say, together (the 09:32 and 10:09 shotgun recordings, the 09:33 capture):
- The gun never turns in the gun hand through a reload (bone 43 against the right wrist within 2 deg);
  the gun hand follows its controller (the palette correction takes the clip's 74 deg wrist turn out).
- An ammunition switch first runs **ProceduralLoweringHands** (the Offscreen state) - the hands lowered
  procedurally - and only then the reload. The free hand's rest on the gun was recorded in every state that
  was not a reload, the lowering included, so it was taken from the lowered pose and then kept. It is now
  recorded only while the hands idle (held, or the first idle on that gun), and kept through the game's own
  states (a reload, the lowering) while the grip holds.
- The front hand slid along the gun with the controller through a reload (to stop the stretched arm), but
  the hold had been told never to let go then; with the real hand gone to the pouch and the grip still held,
  the drawn palm slid 30 cm back - behind the gun's grip, at the waist (10:09 recording, palm -35..-46 along
  the gun). The hold lets go of a hand that far again (20 cm, as between shots); the slide stays inside it,
  and the reload's last pump rides the pump itself.
- **The Tommy Gun's dip as it runs dry (10:08:56):** the last burst sat in the firing state a second, its
  clip pointing the gun down. For guns that reload by hand only the first 0.30 s of a firing clip's own
  motion is layered (faded out by 0.45), none once the gun is empty.
- **The spare in the hand:** a world prop judders in the hand under alternate frame warp and a driven
  Havok body fought its physics. It is now the hands' own scripted attachment left ON a hands bone (drawn
  with the hands), placed each frame by its relative location and rotation against that bone's engine
  coordinates; let go, it comes off the hands (DetachFromBone, SetBase none), its Havok body is built where
  it is and it is thrown. `[drop] spare on the hand: N uu from where it is asked to be` reports the fit.

## 2026-10-21 - The shotgun's hold: only the grip lets go; a fresh grab settles before it pumps

- The two-handed hold let go when its slide measure exceeded the release distance - and a frame with no
  measure (a frame the gun hand's branch published nothing, as after a shot) read as slid off. For the
  shotgun only the grip coming up ends the hold (`manual_reload::sticky_grip`), and it can be taken hold of
  at any time, a reload included (two_hand_allowed), but while the hand carries a shell to the port; its
  reload claims the free grip only at the pouch, so away from it the squeeze is the two-handed grip's.
- The reload's last pump "cocked itself" (12:17:18: grab at 18.353, pumped at 18.679): the hand coming back
  from the pouch was taken hold of inside the 12 cm grab radius, and its last centimetres of approach and its
  settle were read as the two 6 cm strokes. A fresh hold counts no stroke for 0.30 s (`PumpConfig::settleS`,
  PumpInput::heldS), its reference taken once it has settled - between shots too.

## 2026-10-21 - The shotgun cocked only by hand; the empty gun's idle

- **The cock and its sound.** Between shots the Fire clip now waits right after the recoil (0.45 s) - before
  the pump - for the hands, held or not (`shot_pump_cfg`: waitT 0.45, waitForHands), and plays on through the
  pump only once a stroke has begun, so the clip's own pump sound (its notify lies between 0.45 and 0.75:
  "it always plays the cocking sound after shooting even if you haven't cocked") fires with the player's pump.
  It never pumps itself. The notify times are not exported; that bracket is from the tester's report.
- **Firing during a reload.** The game cuts a shotgun reload short and fires the shell it just took when the
  trigger is pulled ("it lets you shoot the first bullet without cocking"). The trigger reaches the game
  nothing while the shotgun reloads, nor while it waits to be cocked: a reload begun from empty leaves the gun
  uncocked until its last pump is worked by hand; cut short, the hands cock it dry - the same Pump with no
  clip, SG_Pump drawn moving with the strokes (18 units along the gun's -X) - `[reload] Shotgun: cocked dry`.
  (A dry cock plays no sound: no clip plays it.)
- **The empty gun's idle (EmptyFidgetShotgun)** holds the free hand away from the pump - the grab's target
  followed it ("it doesn't let me grip when it's empty", 12:54: every squeeze ~3.5 grab radii off) and a held
  hand rode it away. The grab's target is the hand's place on the gun when it holds it; held, the free hand
  keeps its rest whenever a clip has taken it more than 4 units off (a shot's pump stroke aside). The gun's
  grip and tip sockets (43, 44) stay against the gun hand's wrist as at idle through every clip but a shot's
  ("the tilt-up for a split second" on running out of an ammunition type).

## 2026-10-21 - Gun geometry as constants: the fore-grip, the grip pose, the mirror axis and plane, the seat

Step 1 of the held-gun redesign (docs/bioshock1/HELD_GUN_AUDIT.md 2.3, 2.8). Everything the two-handed
grip, the left-hand mirror and the reload need to know about where a gun's parts are is now a constant of
the gun in its grip bone's frame (bone 43), read from a table (`gun_geometry.h`, the generated
`grip_rest_poses.h`), and nothing is latched from a live frame any more.

**The fore-grip point (the two-handed anchor)** is the free hand's FIST CENTRE (`hand_grip.h`, the point the
controller's grip pose pins) against bone 43 in the gun's idle clip. Measured in Blender on the hands rig
(`NEWPlayerHands-all.glb`, which carries every clip; the hands' bones in engine index order, `game_frames.py`
giving the game's own frames) at 0, 0.5, 1, 2 and 3 s of each `Fidget*` clip - every clip holds it within
0.3 units, and the `EmptyFidget*` clips hold the same point (it is the engine's blend INTO them, not the
clip, that takes the hand off the pump). The live check: a Python pass over the six shotgun pose recordings
of the day (`poserec-20261021-19..21*`, 2946 frames in `WeaponIdling` with `FidgetShotgun`, the grip not
held) puts the live fist centre at 54.03 14.69 14.31 with a spread of 0.2, against 54.08 14.75 14.29
offline. Unreal axes, rig units at the authored size; `two_hand_math.h on_drawn_gun` maps it to the drawn gun.

| Gun | Fist centre vs bone 43 (idle clip) | Wrist vs bone 43 |
|---|---|---|
| Shotgun | 54.05 14.70 14.30 | 45.27 7.43 14.98 |
| Tommy Gun | 45.0 5.5 3.0 | 34.83 0.24 1.91 |
| Grenade launcher | 51.4 20.6 15.2 | 47.07 10.62 11.44 |
| Chemical thrower | 12.5 -10.8 22.5 | 8.23 -19.21 29.02 |
| Crossbow | 26.9 8.7 -3.4 | 23.11 -1.60 -0.03 |

**The same recordings show the latch it replaces failing.** In the two last recordings of the day (20:55,
21:14) the HELD idle frames have the substituted free hand 60-100 units from the pump (mean -62 -44 26, spread
57) while the unheld ones sit at the constant - the rest latched from an equip's end frame, drawn by the
kept-on-gun rule, and copied into the anchor (the audit's bug 5). The 19:12-20:36 recordings' held frames
are at the constant: the regression came in with the per-hand latches of the 20:54 run.

**The grip pose** is the free hand's whole rest on the gun from the same clip at 0 s: each left-hand bone
(7-21) against the wrist and the wrist against bone 43, 15 rows per gun, generated into `grip_rest_poses.h`
by a Blender pass (the rows are the game's own quaternions: Blender's conjugated by the reflection diag(1,-1,1),
i.e. (-x, y, -z, w)). The check that the rows are in the engine's frame: the five palm bones' mean lands at
9.215 0.119 0.313 in the wrist on every gun - the rig's rigid palm (`palette.cpp`) - and the fist centre
rebuilt from the rows' finger bases and carried to bone 43 by the wrist row lands on the fore-grip point
within 0.3 (`gun-geometry-tests.cpp`, both tables from one clip agreeing). The hold applies it whenever it
holds: the wrist at the rest turn with the palm where the clip has it, or, kept on the gun (a reload, the
lowering, an idle that takes the hand off), the whole hand at its rest; for the left-hand hold it is built
on the game's own left hand and mirrored into the right by the rig's pair mirror, as `m4_pose` mirrors
every pair. Removed with it: `s_freeRel`, `s_fingerRel`, `s_wristRel`, `s_palmLocal`, their resets on a
hand-over and a weapon switch, and the first-idle latch.

**The sideways axis and the centre plane.** The socket record on bone 43 (floats 3-11, the weapon's own
axes in the bone's frame) is a constant of the hands rig per weapon socket name, and the row that lies
across the gun is Y on every gun (read at rest on every gun in every 2026-10-21 run: Tommy -0.341 0.940
0.000, shotgun -0.377 0.925 -0.059 in the grip's frame); the wrench, with no record, uses the grip bone's
Y. The plane is the median of the weapon skeleton's REST bones (`g_wRef`, the bank captured at bind) along
that axis, a root at the origin left out, times the weapon's DrawScale over the hands' - the same
arithmetic as before, now in `gun_geometry::centre_plane` and written to `g_mirU`/`g_mirPlane` EVERY frame,
mirrored or not (they were written only on mirrored frames, so a reflection asked for with the mirror off
used the last mirrored gun's). `gun_side_axis` and the rest/provisional axis latches are gone; the log line
is `[bones] mirror: the held weapon's sideways axis is its SOCKET axis Y (...); its centre plane is N along it`.

**The Tommy Gun's drum seat** is `TG_AmmoClip`'s pose in the weapon skeleton's rest bank
(`bones::weapon_rest_bone_pose`), not a read of the live bone at idle every 0.5 s keyed by nothing.

Still latched, on purpose for now: the shotgun's gun-in-hand rest (sockets 43/44 against the wrist,
`GunRest`, per gun per hand with its 0.5 s settle), the AmmoModel-against-bone offset (`g_amRel`, to be
derived from the ammunition socket record once a live measurement confirms it), and the free hand's
last-frame pose through a reload's start clip. The barrel axis is always the gun
body's +X (#217).

## 2026-10-21 - The gun's state as one record; the dry click as one rule

Step 2 of docs/bioshock1/HELD_GUN_AUDIT.md 2.8 (`gun_state.h`, pure; `manual_reload.cpp` assembles it once
per tick after the machine and the pumps have run). The record: kind, the game's counts (rounds, magazine
size, spare rounds - the 4 Hz read `can_reload` already made, plus a fresh read of the rounds on the frame
a reload's clip first appears, which replaces a script call every idle frame), switching, the magazine
(in, out, in hand), a spare in hand, the reload's stage, a part carried, the reload waiting for a free
hand, the last pump's wait, the shotgun's cocked, a shot's pump held for the hands, two hands on the gun.
`[reload] <gun> state: ...` logs it on every change of stage or of fire-allowed.

**One rule for the trigger and the click.** `fire_allowed` = no manual reload in progress, a magazine in,
cocked, no pump held for the hands. The XInput thread zeroes the trigger exactly while it is false, and
every trigger rise while it is false plays the game's own `DryFiring` on the weapon (the ammunition's name
as the tag) - the pull never reaches the game, so the game never clicks for it, and the game's own click
stays the game's for the one case the mod lets through: an empty gun with no reload running (the game then
reloads it or clicks itself). This replaces `g_blockFire` (the shotgun reloading or uncocked; the Tommy
with no drum), `tommyDry`/`noDrum` (the Tommy's magazine-out stages), the Pump's `deny` click and
`g_dryClick`. The audit's bug 2 - the dry Tommy waiting for the hand to pull its drum, nobody clicking -
is closed by it, and so is the pistol's reload wait, which never clicked at all.

**Uncocked per weapon.** The shotgun left uncocked was one bool, cleared whenever another gun was in hand
(`if (!shotgun) g_needCock = false`), so a reload cut short by a weapon switch came back cocked - against
the rule that only a pump by hand cocks it. It is a weapon pointer now (`g_uncockedGun`), set when a
reload's clip begins with the rounds at 0 (`reload_begins_uncocked`; unknown rounds never block a gun on a
guess), cleared by the end pump or the dry cock, and it survives a switch.

Host tests (`gun-state-tests.cpp`, 39 checks): fire refused and clicking in every reload stage, with no
magazine, uncocked, with a pump held, and allowed on a loaded idle gun and an empty idle gun; the
two-handed permission per gun and stage; uncocked only for a shotgun reload begun at 0 rounds.

## 2026-10-21 - The grip arbiter on the owner table; the reload's reach is a distance in every stage

Step 3a of docs/bioshock1/HELD_GUN_AUDIT.md 2.8, specified by HELD_GUN_MATRIX.md rule R4. `grip_owner.h`
(pure, 20 host checks) decides the owner of a squeeze of the free grip from four reaches - the hand-over,
the two-handed grip, the reload and the spare magazine, each a distance over its own radius, -1 when not
on offer - the nearest in reach wins, nothing in reach is the game's, and on a two-handed gun the fore-grip
beats the reload when within a quarter radius of it (3 cm at 12). `dial_input::grab` calls it on the rising
edge; the spare's squeeze is routed to the reload's pad as before. `[grab] the free grip goes to ...` now
prints four reaches.

**What changed underneath:** the machine's `Output::reach` is set in EVERY stage (`phase_reach`, the same
measure `near_phase` tested; the pouch zone 0.5 at a fetch; -1 while a part is in the hand, during the drop,
the seating, the clip playing and the last pump), and the glue reports it as it is. It used to report 0 -
an absolute claim - whenever the machine claimed, so inside the drum's 12 cm the two-handed grip could never
win on a dry Tommy Gun (the audit's bug 1), and the 0.7 s drop and the seating, which claim without wanting
the hand, swallowed every squeeze (G1). The spare's pouch zone (0.25) is its own offer (`Output::spareReach`)
instead of overwriting the reload's. Nothing changes for a squeeze the reload already holds: `claim` still
withholds the bumper until the grip comes up.

## 2026-10-21 - Ending a reload early through the hands' own interrupt (UNVERIFIED)

Step 3c (HELD_GUN_MATRIX.md G2, G3). From the UnrealScript corpus, not a run: the Hands actor runs its
weapon actions as a state-transition SEQUENCE (`ExecuteStateTransition('ReloadWeapon')`, a native map of
state names walked by `TransitionToNextStateInSequence`), and its `WeaponReloading` state calls the weapon's
latent `PlayReloadingAnimations` from state code (the shotgun's loop-per-shell lives inside it). The one
script lever that ends a sequence is `Hands.InterruptStateTransitionExecution()`: it clears the sequence index
and goes to `HandsOffscreen`, which ends the latent code - what a weapon switch does. No script caller of
`Weapon.OnReloadInterrupted` exists; it is called natively on an interruption and, for the three-part
shotgun, restores `CurrentAmmoSelection` (none through the loops) and removes the ammo contexts.

`manual_reload::abort_reload` calls, by name, `OnReloadInterrupted` on the weapon, then
`InterruptStateTransitionExecution` and `EquipWeapon` (`ExecuteStateTransition('EquipWeapon')`) on the hands,
logging each result, and resets the machine. Used by: the shotgun, a pump stroke on the two-handed hold while
the reload waits for a shell (the same `Pump` as the dry cock; the gun is cocked by it), and the pistol, X
while the reload waits for a cylinder (the gun comes back closed with the rounds it had - the game refills
only at a clip's end, so "open and empty" is not available). F10 Controls > Manual reload > "End a reload
early" (`Reload.Abort`, default on). Open until a run: whether `EquipWeapon` is honoured from `HandsOffscreen`
(if not, the hands stay down until the weapon wheel re-equips), and whether the loops' shells are counted
(`RoundsRemaining` is set per loop by the game; the log's state line shows the count after).

## 2026-10-21 - The hand pose engine: one decision for the free hand, blended sources

Step 3b (HELD_GUN_MATRIX.md section 10). `hand_pose.h` (pure, 29 host checks) decides per frame what the
free hand is drawn from - a wrist source (the controller, the gun's rest point, the part the clip's hand
grips) and a finger source (the clip's, the gun's rest pose, a designed grip, a relaxed hand) - from the gun's
state record, the hold, and the reload's "dragging" / "hand on the part" asks, in a fixed priority: a clip the
hand-back owns; two hands on the gun; a carried part with a designed grip; the bolt; a part being pulled; a
hand holding nothing (relaxed); anything else the clip's. `bones.cpp` has one builder: the left hand in the
game's own frame, the wrist blended toward the rest point and each finger bone (against the wrist) blended
toward the rest / designed / relaxed table by that source's eased weight (120/150 ms the wrist on the gun,
100/200 the bolt, 150/150 the fingers; `hand_pose::ease`, smootherstep, continuing from wherever a reversed
transition was), re-rooted on the blended wrist, then copied into the left cluster or mirrored into the
right by the rig's pair mirror. `[hands] free hand: wrist ..., fingers ... (rule N; ...)` logs each decision
change.

**Gone with it:** the kept rest and its `offRest` rule (the hand is at the rest point whenever held, full
stop - the matrix's rule R5), the grip pose's "palm where the clip has it" branch, the two designed-grip
branches, the start-clip hold (`s_lastRel`: a restarted reload snaps nothing while held, and a hand that
holds nothing is relaxed), and the bolt lock's own ease in `manual_reload::hand_lock` (the engine's
`Wrist::OnPart` weight drives the same placement). The shotgun's socket rest (43/44 at the gun hand's idle)
now runs BEFORE the free hand is built, so the hand is placed against the gun as drawn; mirrored, it is
built against the game's own 43 and carried by the pair mirror.

**The relaxed hand** (gap P1): a free hand on its controller holding nothing wore the gun's idle clip's
fingers (a grip on nothing) or the reload clip's reach to the pouch. Its fingers are now the game's own
lowered hands' (`Default__HandsDown` at 0.5 s, measured as the rest poses were: `grip_rest_poses.h
kRelaxedFingers`, 15 bones against the wrist; the palm centre checks at 9.215 0.119 0.313). The gun hand
is unchanged by this step: the controller plus its recoil window and the two-handed aim.

## 2026-10-21 - The suppression record: what the game may not do, per gun

Step 4 (HELD_GUN_AUDIT.md 2.4). `gun_suppress.h` (pure, 25 host checks) is one record per gun kind: X is
the hands' (and ejects, on the pistol and the Tommy), a reload the game begins is adopted, the free hand
never follows a reload clip, the magazine's visibility is the mod's, the gun hand follows no clip but a
shot's, a shot's clip motion curve (the kick, its fade window, whether an empty gun keeps any), and the
effect events the mod fires itself. `manual_reload::tick` reads it for every one of those where a flag or a
branch used to decide: `g_handsReload`, `ejectable`, `in.adopt` (the "not within 1.5 s of X" test was a
constant: X never reaches the game on such a gun), `g_handles` (the hand-back's manual-reload case), the
`ShowAmmoModel` calls, and the two clip-motion branches, which were one curve for the shotgun (half the kick,
none past 0.45 s) and another for the pistol and Tommy (all the kick, none past 0.45, none once empty) in two
places with a script call for the rounds every firing frame - now `clip_motion_keep(record, fireClip, t,
rounds)` with the 4 Hz count. `sound_engine` takes the record's muted list with its context instead of its
own table. A gun with no program has the record that leaves everything to the game.

## 2026-10-21 - One pump, its stroke along the barrel

Step 5 (HELD_GUN_AUDIT.md 2.5; the audit's bug 4). The shotgun's pump between shots, the reload's last
pump, the dry cock and the loop-ending pump (G2) were three `Pump` instances in three `if` blocks of the
reload glue, and every one read its stroke as the bare DISTANCE BETWEEN THE CONTROLLERS. The 21:14 run
showed what that measures: a back stroke completed in 43 ms, then the hands closed 10 cm while the drawn
hand slid 20 cm forward along the gun, and the forward stroke read 1 cm until the hands opened again -
the gun hand's own motion and anything sideways were strokes too.

Now ONE `Pump` (`g_pump`) with a USE chosen per tick (shot, the reload's end, dry, loop) that picks the
clip handles and the config; a change of use starts the ratchet afresh. Its input is the front hand's
position ALONG THE BARREL from the gun hand (`reload_rig::along_barrel_cm`): the free controller against
the gun controller, projected on the gun controller's aim forward (the OpenXR aim pose's -Z;
`get_hand_pose` takes the role slot, the physical hand is the slot swapped when left-handed). Back is
smaller; the ratchet, the 6 cm strokes, the 0.3 s settle and the 9 cm follow are unchanged. Host tests
(`reload-rig`, 136): sideways motion, up and down, and the gun hand moving with the gun are no stroke; 6 cm
back along the barrel is. The log's stroke lines now carry `along N cm` and the use's name
(`[reload] Shotgun pump|reload's last pump|dry cock|pump while loading: ...`).

## 2026-10-21/22 - The six steps on the simulator: what held, what the run found

One simulator run (xrsim, the 11:01 save; the log's 23:51-00:02), every step driven from the sim's hands
and read off the log. Verified: the mirror constants log once per gun on equip (pistol plane -1.73, Tommy
-3.54, shotgun -3.63, the wrench's rigid centre 1.88); the grip pose on the first frame of a hold and the
relaxed hand on release (`[hands] free hand` rules 2 and 6); the owner by distance - a squeeze between the
Tommy's drum and its fore-grip read reload 0.83 / two-handed 0.92 and went to the grip (the tie rule), at
the drum 0.03 and went to the reload; the state record through a whole Tommy reload (starting, waiting,
dropping, carrying, seating, finishing, none); the spare drum from the pouch, X with it in hand, the swap in
at 0.2 s, the latch at the seat, the bolt skipped with a round in; the dry Tommy's click on every pull
while its reload waits; the shotgun's fore-grip to 0.3 cm, its pump along the barrel (a 7 cm head-local
move read 5.4 cm along the 40-degree-down aim, 9 cm read 6.9: the projection, not the span), both stroke
parts, the click while the pump waits, UNCOCKED set on the reload from empty, the shell's designed grip
(rule 3), the shell pressed in; the LOOP-ENDING PUMP (3c): all three interrupt calls honoured, the hands
back to WeaponIdling in 0.3 s, the shell kept (the next pull fired); the hand-over and the mirrored
fore-grip (the right hand 1.8 cm from the reflected point, the hold mirrored, rule 2).

**What the run found, fixed in the same commit:**
- `gun_state::two_hand_allowed` refused the hold through the drop (and the seating, the finish): a squeeze
  at the fore-grip during the Tommy's 0.7 s drop went to the GAME, opened the plasmid wheel, swapped the
  hands into ability mode and ended the reload (the gun left without a drum; the game then refused three
  re-asks, being in ability mode). Now the hold is refused only while the hand carries or pulls a part.
- The drum-out sound part played twice: at the eject and again when the drop ended (the phase jumping from
  the pull's to the fetch). The action fires only for a pull completed by the hand (phase +1).
- The dry Tommy dropped its drum instead of waiting for the hand: the eject rule read the 4 Hz round count,
  a shot stale (1 of 40); it reads the rounds taken fresh as the clip began.
- The reload machine kept its last program after a reload ended, so the glue's "a reload begins now" test
  was true once per weapon: the rounds at a reload's start were not read again (the Tommy's bolt was
  skipped on a reload begun at 0), and the state record named the old phase during the next start. The
  machine clears its program on the end.
- The state record read "dropping" through the pouch (a part lying where it fell reports the fall's carry
  code), and `dragging()` was true for the eject's frame: the drop is the fall in the pull's phase only.
Not reached in the sim: the Tommy's bolt rack (the stale-program bug skipped it), the pistol's X cancel at
the pouch (G3), a sideways pump on a loaded gun. The sim's hands jump, so no ease was watched.

## 2026-10-22 - The pump by need, the hand on the slide, the ionic buck's takes (the 09:31 headset run)

**What the run said.** The tester's three shotgun findings, read off `bioshockvr.log` 09:29-09:32: (1) with the gun
run empty and held two-handed, the game's own reload began, waited at the pouch, and the aim's drift (3 cm began a
stroke, 6 completed it) ended it as a "pump while loading" - three times in four seconds (09:31:57.771, 59.454,
09:32:00.917), each time with no shell in, so nothing was cocked and the reload only restarted; (2) the two-handed
anchor is a constant of the gun (`gun_geometry.h foreGrip`), so the drawn hand stayed at the fore-grip while the
pump bone went 18 units back; (3) every `ShotgunReloadEnd` the mod fired for a stroke on the default buck cut a
3552 ms sound (FMOD's length of it), but with the ionic buck selected (09:30:50-09:31:24) the same event answered
with one of SIX takes at random - 757, 809, 835, 862, 1097, 1175 ms - whose timelines the parts (580-710,
780-1060 ms) do not fit: the forward part began past the take's end and played it whole, both strokes, after the
back part. No other event name appeared (the ammunition variant is the response's choice, not the cue's).

**What the pump is for decides its stroke** (`gun_state::pump_need`, host-tested). Required - the gun cannot fire
until it is worked: a shot's pump with shells left (or the count unknown), the reload's last pump, the dry cock;
the quick 6 cm stroke as before. Optional - a pump while the reload waits for a shell, once one or more are in:
`reload_rig::kDeliberateStrokeCm`, 12 cm each way, the clip following the whole of it. None - not offered: a shot
that ran the gun empty (the Fire clip pumps itself, its `PumpShotgun` cue plays as the game's - the cue is muted
only while the pump is the hands', `gun_suppress::Record::mutedByHand` - and the game's reload follows), and a pump
while the reload waits with no shell in yet. The shells in are counted per reload as the loop's Play phase ends
(`[reload] Shotgun: N shells in this reload`); the rounds a shot leaves are read fresh as its clip begins
(`GetRoundsRemaining`, the 4 Hz count being a shot stale). `[reload] Shotgun <use>: the quick|a deliberate stroke
(N cm), N shells in, N rounds` logs each use as it begins.

**The hand on the slide.** The free fist's travel in `Shotgun__FireShotgun` (NEWPlayerHands-all.glb, the same
measure as the fore-grip): 54.05 14.75 14.32 at 0.75 s, 46.00 11.52 10.99 at 0.80, 38.54 8.38 7.85 at 0.85 (held
to 1.05), 52.00 14.05 13.37 at 1.15, home by 1.30 - 17.97 units, SG_Pump's 18. `gun_geometry::Gun::pumpBack` holds
it and `grip_point(gun, back)` is the anchor with the pump `back` (0..1) of the way; `manual_reload::pump_back()`
publishes it each tick - from the clip's time (held, chased or running on, `reload_rig::pump_position`) for a shot's
pump and the reload's last, from the ratchet's time for the dry cock and the loop-ending pump. The mirrored hold
reflects the whole point. Unverified in the headset.

**Another take plays whole, once.** A part row (`gun_sounds::Row`) now names the FMOD length of the take it was cut
from (reloadEndwav 3552, tommy reload_01 2847) and whether it is its action's first part. Inside `play_part`, a
sound of another length (2% tolerance) is another take: the first part lets it play whole, every later part stops
it at once (`[sound] another take of ...`). So the ionic buck's pump sounds whole on the back stroke and nothing on
the forward - the game's own way - and the Tommy's ammunition variants would do the same for its reload. The polish
would be a timeline per take, keyed by that length (`tools/fsb-probe.ps1` on each exported variant); the lengths
are in the log.

## 2026-10-22 - The 10:14 run: what the first cut of the above got wrong, and the electric buck's two responses

The 10:14 headset run, on 223bbe5, was worse than 09:31. Each cause, from its log:

- **"The shotgun cocks by itself."** 10:18:06.681: `event PumpShotgun on the hands` UNMUTED - the shot that ran the
  gun empty, which the first cut let pump itself (its `PumpNeed::None`). The tester's rule from 10-21 stands: the
  gun never pumps itself, every shot's clip waits for the hands. `pump_need` takes the use alone now; a shot's pump
  is always Required; the by-hand mute list is gone (PumpShotgun is muted whenever the manual reload is on, as
  before).
- **"It does not let me cock whenever I want."** The loop-ending pump was refused until a shell was in. Removed: it
  is offered at every wait, deliberate. The shells-in count is gone with it.
- **"The hand still does not follow the slide."** 223bbe5 moved the two-handed GRAB POINT (`grip_point`), which the
  grab distance and the aim turn use - but the hand pose engine draws the on-gun wrist from the rest pose's own
  `wristP`, a constant of its own (bones.cpp, the builder). That wrist now rides `pumpBack * pump_back()` too.
- **"The sound is the same."** The package lists two electric responses to the reload end:
  `HandsShotgunReloadEnd_ammoElectric` and `HandsShotgunReloadEnd_ammoElectricDefault`. With the ionic buck
  selected, the mod's event starts the electric layer INSIDE the call (one of six takes, 757-1175 ms - what the
  09:31 entry above took for "another take of the action") and the base 3552 ms take a moment LATER, outside the
  call, where no cut reached it: it played whole, both strokes, on each stroke, under the layer. Now a part that
  meets the layer inside the call keeps a 150 ms watch for a sound of its take's length and cuts that one to the
  part (`[sound] the take started late: ...`); the layer itself plays whole with the first part and is stopped on
  the later ones, as before. Unverified: the 150 ms, and whether the Default response starts the base on the same
  thread (the hook sees every thread; the watch is under the engine's mutex).
- **The Tommy Gun: "grab the mag and switch to plasmids at the same time."** 10:17:15.228: the squeeze at the pouch
  with the drum still in went to the spare (`the free grip goes to the spare`) and the same frame opened the
  plasmid wheel (`open: PLASMID wheel`, closed 15 ms later on the hand swap, `SelectedAbility`). The spare is a prop
  outside the machine, so nothing claimed the press and its first frame reached the game as a bumper tap. Older
  than 223bbe5 (207956d's arbiter): a squeeze the arbiter gives the reload or the spare is now withheld from its
  first frame until it comes up, claimed or not.

## 2026-10-22 - The 10:31 run: the pistol's dry reload, the forward stroke's shell cue, the loop clip let go

- **The pistol opened by itself as it ran dry.** The game's own reload on an empty gun is adopted, and the adopted
  reload ejected at once (`the gun ran dry: it opens and the magazine drops`) - as it had since 10-20; only the
  Tommy had the rule that a dry gun waits for the hand to pull its part (`ejectAdopted` off, the 23:57 sim run).
  The pistol has it now too: dry, it waits with the cylinder in for the hand to pull it (or X).
- **Shells ejected without end.** 10:33:49-10:34:00: the forward stroke of a shot's pump, chased 1:1 by the hand
  between the rear stop (0.85 s) and the catch, was SET back to 0.85 each time the hand retreated and chased
  forward again - over the Fire clip's `shelleject` cue (between 1.05 and 1.063 s) every pass: 20 shells in 11 s.
  The clip never goes back along the forward stroke now (`Pump::fwdT_`); the ratchet's reference still does, so the
  6 cm are measured from the farthest back as before. Host-tested.
- **A shell went into the gun on its own after every pump out of a reload.** The loop-ending pump interrupts the
  game's reload and lets the held clips go: the hands move on to the equip, but the WEAPON's loop clip, held at its
  fetch (0.034 s), resumed from there and animated its shell home (the log: the weapon's handle stays the loop's
  after the equip, `hands clips 2411 / 2413`). With the gun empty the game begins its reload again on each pump,
  so every cock showed it. The weapon's loop clip is set to its end before it is let go.

## 2026-10-22 - The crossbow has no muzzle socket: the round's seat is its barrel origin

The 17:53 run (`[muzzle] weapon mesh ... has no 'muzzle' socket (3: XB_UpgradeA, XB_UpgradeB, AmmoDummy)`):
every other gun's equip logs a barrel origin, the crossbow's never did, so its bolt left from the game's own
fire start while the reticle sat on the controller ray - the tester's "reticle off to the left". Without a
`muzzle` socket `muzzle::locate` now takes `AmmoDummy` (the crossbow's `AmmunitionModelSocket`, on
`X_BoltSocket` 22 units along it: the bolt's seat), logged as the barrel origin. The direction logic is unchanged
(the axis of the socket or its bone nearest the ray, within 0.9); the first crossbow run says which axis it took
and how far the origin sits from the ray. MANUAL_RELOAD_PLAN.md step 1. Unverified in a run.

## 2026-10-22 - The chemical thrower's spray is an emitter on the muzzle socket: aimed along the ray

Weapon.uc: `OnSpawnedDamageEmitter` keeps the spray's `DamageEmitter` actor in `CurrentDamageEmitter` and
`AttachToBone`s it to `DamageEmitterSocket` ("muzzle"); the game spawns one per trigger pull and clears it when
the spray ends. Attached, it points where the socket points - on the 18:03 run the socket was 12.7 deg off the
gun body (`muzzle socket +X (0.90)` against the body's 0.97 with the ray) and sat 34 cm left of and 21 cm below
the ray: the spray missed the reticle by that whole offset, while every bullet of the other guns leaves along the
ray through the fire-start seam, which an emitter never passes. `aim.cpp aim_spray` (in the barrel-origin block,
the thrower only): the emitter's forward in the socket's frame is set to the line from the socket to the ray's
point at the reticle distance (the laser reach with the reticle off), through the game's own
`Actor.SetRelativeRotation`, at most 20 times a second and only on a change of about a degree; once per emitter
`[aim] chem spray: emitter ... aimed along the ray` says the angle it took off the socket's X (~27 deg
expected). Unverified in a run: if the spray is still off by the socket's own 12.7 deg, the attachment composes
on the socket's bone rather than the socket, and the bone's axes are the frame to use. MANUAL_RELOAD_PLAN.md
step 2.

## 2026-10-22 (evening) - The 18:3x run: the crossbow's mirror, the spray loop, the launcher's hands

- **Crossbow, gun in the left hand: the right hand's grip off to the left of the weapon.** The mirror reflects
  the fore-grip about the gun's centre plane (the median of the skeleton's bones along the socket's Y, -1.65 for
  the crossbow); its fore-grip sits 9.9 units to one side of that plane (26.9 8.7 -3.4 along u ~ 8.2), so the
  reflection put the other hand 20 units across. The crossbow's stock is one spot both hands take from above:
  `gun_geometry::Gun::mirrorAtGrip` mirrors about the plane through the fore-grip itself (`mirror_plane`), so the
  other hand lands where the first one was. The shotgun's pump, gripped from either side, keeps the centre plane.
- **Chem spray still off right and down.** The first write (above) composed the wanted line in the socket's frame
  and trusted the attachment to use it; it did not, by a residual the tester saw. `aim_spray` is a closed loop
  now: the emitter's composed world `Rotation` is read each 50 ms, the error to the wanted line taken in the
  emitter's own frame, and the relative rotation nudged by it (the gain flips once if the first nudge made the
  error grow); it stops under 1 deg or after 16 steps, logging `[aim] chem spray: emitter ... on the ray after N
  step(s) - X deg off`. If the log says NOT settled, the emitter's Rotation is not the composed one and the next
  move is `GetBoneCoords` on the emitter's own mesh.
- **Launcher, manual reload off: the reload wrong.** Its clip moves the chamber, the breech and the ammo box with
  the gun hand on the controller and the free hand carried at the gun. handback: the launcher's reload is the
  game's for both hands in view (the `View` place) until it has a program; the tester's design for that program
  is in MANUAL_RELOAD_PLAN.md step 3 (the box as the Tommy's drum, the gun stays together).

## 2026-10-22 (late) - The crossbow's mirrored hand, the spray one-handed, the launcher's first program

- **The crossbow in the left hand: the right hand's grip "far off to the left" after the evening fix, the drawn
  second hand off the stock before it.** The evening's `mirrorAtGrip` moved the mirror PLANE, and the plane is
  where the whole mirrored gun sits (2 x its offset along u: the gun moved 20 units - half a foot). Reverted. The
  real fault: the gun in the left hand is the socket's reflection with its sideways axis flipped back (a rigid mesh
  cannot be reflected), so a point of the gun off its centre plane lands on the OTHER side of where the pair mirror
  alone puts a point of the hand. The two-handed ANCHOR has reflected about the gun's plane since 10-21
  (`grip_point` through `mirror_point`), the hand pose engine's REST WRIST had not - 4 units for the shotgun's
  pump (unseen), 10 for the crossbow (half a hand off the stock). The wrist is now reflected the same way before
  the pair mirror (bones.cpp, the builder). Every gun's left-hand hold moves by that amount: check the shotgun's.
- **The crossbow's reload with the manual reload off: "doesn't animate".** Its clip is the free hand's (the lever,
  the box off and on); the free hand was carried at the gun. handback: the free hand is the game's in view for
  the crossbow's reload, the gun hand stays on the controller.
- **The spray on the reticle two-handed, off left and down one-handed.** `aim_spray` ran inside the barrel-origin
  block, which stands down while a hand-back owns the gun hand - and one-handed the recoil's hand-back owns it for
  the whole spray. The spray is aimed before that gate now, whatever the hands are doing.
- **The launcher's manual reload, first cut** (`reload_rig.h kLauncher`, MANUAL_RELOAD_PLAN.md step 3, the
  tester's design): the gun stays together - its Reload clip is HELD at 0 throughout (never the chamber turn, the
  breech slide or the box off the gun) - and the grenade pack (the ammo model on `AmmoDummy`, the frag type's
  `Ammo_Pickup_Frag`) is the magazine, as the Tommy's drum: pulled off the top of the box along the box's own
  axis (the pack at (22.4 13.5 22.0) against the grip, off along (-0.41 0.02 0.91), 34 units), dropped as a Havok
  copy, a new one from the pouch (the spare prop, catchable), seated along the same line, then the clip jumped to
  3.90 s so the game completes the reload and refills. `Kind::Launcher`, a suppression record as the Tommy's; the
  Tommy-only branches (the drop, the magazine-out memory, the seat latch, the dry gun waiting for the hand) take
  the launcher too. No designed carry grip yet (the pack is carried at the palm). Host-tested (`reload-rig`, the
  launcher sequence). Unverified in a run: the pack's grab point and the pouch, the drop's mesh (capture() by
  the ammo model, as the Tommy's), and whether the clip at 0 holds the gun closed.

## 2026-10-22 (night) - The spray is the socket, the launcher's box, the mirrored wrist reverted

- **The chemical thrower's spray, third time.** The 20:52 run's loop CONVERGED on the emitter's Rotation (0.5 deg
  off) and the spray did not move: attached actors are drawn from the attach matrix - the bone's coords composed
  with the socket's own FCoords offset in the mesh instance's socket table (+0x100, 48 bytes a socket; patterns.h
  "the renderer draws attached actors from the attach matrix, ignoring their own Location/Rotation") - so the
  actor's Rotation is cosmetic. `muzzle::aim_socket` now turns the SOCKET: its offset's X to the wanted line in the
  bone's frame (the composition convention decided once by predicting the socket's current world X from the
  offset and the bone and matching the engine's), Y squared up, Z with the original handedness; restored when the
  thrower leaves the hand. `[aim] chem spray: the muzzle socket turned to the ray - X deg off before, Y after`
  every 2 s; Y near 0 says the write composes as expected, anything else says the convention. Why two-handed
  already worked: the two-handed aim turns the gun's body onto the line between the hands, the socket with it.
- **The launcher's box, not the pack.** The first cut carried the ammo model (the grenade pack) as the Tommy's
  drum; the tester wants the ammo box that holds it. The part is the gun's own `AmmoBoxBone+AmmoDummy` now, as
  the pistol's cylinder is its own bones: pulled off the top, gone when let go (carry 2, no mesh of its own, no
  Havok copy, no spare prop), a new one from the pouch, seated. Paths from the box's top (24.4 12.5 19.0) up and
  back 34 units.
- **The mirrored rest wrist, reverted.** Reflecting it about the gun's plane put every gun's mirrored free hand off
  to the left: the pair mirror already lands it on the mirrored gun. The crossbow's own offset in the left hand is
  measured instead (`[hands] mirrored hold: the drawn rest wrist is N units from the anchor ...`, twice a second
  while held) - the next left-hand crossbow run says how far and along which axis.
- **The crossbow with the manual reload off.** Both hands in view for its reload (the free hand alone in view put
  the arm too far forward: its clip pose is against the hands actor while the gun hand sat on the controller); the
  free hand carried at the gun through its Fire clip, where the lever cocks itself (it had no hand on it).

## 2026-10-22 (late night) - The 21:14 run: the crossbow's one-spot grip, the launcher's box, the spray's ray; the crossbow's program

- **The crossbow in the left hand, from the 21:15 recording** (`pose_capture.py --record --csv`, the free palm in
  the grip's frame): on the right-hand hold the free palm sits about (25 3.5 -2) against the grip; in the
  left-hand hold it sat at (24.6 -12.0 0.5) - mirrored about the stock's centre, onto its other side, 15 units
  across. For a fore-end gripped from either side (the pump) that is right; the crossbow's stock is ONE spot both
  hands take. `gun_geometry::Gun::gripSameSpot` (the crossbow): the two-handed anchor is not reflected, and the
  hand pose engine builds the wrist at the reflection - about the rig's own mirror (`mirror::Basis::mx`), not a
  guessed plane - of where it should end against the mirrored attach frame, so the pair mirror lands it there.
  The earlier measure (`mirrored hold: ... from the anchor`) compared points across the two frames and is gone.
- **The launcher's drop.** The spent part fell as a Havok copy of the AMMO MODEL (the grenade pack) while the box
  bones fell on their own - "it just drops the ammo". A part that is the gun's own bones with the ammo model riding
  a socket on them (the launcher's box, the crossbow's) makes no copy: the bones fall 0.12 s (apply_parts) with
  the model attached and are gone, as the pistol's cylinder.
- **The spray "slightly above the reticle" one-handed.** The socket was turned to the line from the socket to the
  CONTROLLER ray's point; the reticle sits on the FIRE ray, whose origin is the muzzle while the barrel origin
  holds (`g_ray`). The wanted line ends on the fire ray's point now.
- **The crossbow's manual reload, first cut** (`reload_rig.h kCrossbow`, MANUAL_RELOAD_PLAN.md step 4, the tester's
  design). The lever is a Pull along the clip's own hand path (the clip following the hand, as the Tommy's drum):
  up over 0.45-0.75 s (X_Lever 10 -> 72 deg), down over 2.25-2.55 (75 -> 0). The bolt box (X_AmmoBox) is the
  gun's own bone carried at the palm, pulled off, gone when let go, a new one from the pouch, seated, with the clip
  held at 1.95 s (lever up, box on in the clip; its 120-unit flip is never played). Palm paths from
  `reload_pose.py` on the two glbs. Between shots the lever is the shotgun's pump over the Fire clip (`g_leverCfg`:
  the clip waits at 0.85 s, the lever up 0.85-1.0, down 1.3-1.4), the stroke measured along the lever's swing
  (`gun_geometry::strokeDir`, (0.11 -0.63 0.77) in the aim frame: the first stroke goes up and forward). No eject
  on X yet; no dry cock; no sound rows. Host-tested (`reload-rig`, the crossbow sequence). Unverified in a run.

## 2026-10-22 (late night) - The 21:5x run: the lever between shots as its own program, the hand on it, the box's fall, the thrower's origin

- **The crossbow between shots asked for a whole reload.** The lever between shots was the shotgun's pump (the
  two-handed hold's travel along the lever's swing), while a grip AT the lever met the Reload program's first
  phase and started a reload. The Fire clip is a program of its own now (`reload_rig.h kCrossbowCock`): adopted
  the moment the shot's clip begins (the crossbow's record adopts the game's clips), it waits at 0.85 s for a hand
  on the lever, the lever is pulled up (0.85-1.0) and down (1.3-1.4) along the clip's own hand path, and the clip
  runs out; the trigger is dead until it is worked. The Reload stays the entry (a grip at the lever with no shot's
  clip live still begins a reload). The pump machinery is the shotgun's again.
- **"The hand doesn't actually grip the lever."** A Pull kept the hand on the controller with the clip's fingers;
  `Phase::handOnPart` (the lever phases of both programs) draws the hand where the clip's own hand is while it
  drags (`Output::handLock`, as the Tommy's bolt), so it rides the lever through its arc.
- **The launcher's box "disappeared the second it released".** A gun's own part falls 0.12 s before it goes (it is
  drawn in the hands' foreground layer and cannot lie on the floor); the launcher's and the crossbow's own-bone
  parts fall 0.5 s.
- **The spray a little above the reticle one-handed.** Two-handed the barrel origin holds and the reticle's ray
  leaves the muzzle, so a spray parallel to it from the socket is on it; one-handed the thrower's spray is its own
  hand-back for as long as it sprays, the barrel origin fell back to the controller after 250 ms, the reticle's ray
  with it, and the socket was aimed at that ray's point from 21 cm below. The thrower keeps its barrel origin
  through its hand-back, so both holds are the same line.

## 2026-10-23 - The 07:25 run: the thrower's one-shot aim, the crossbow's lever never adopted, the room in stereo

- **The thrower one-handed**: the spray's per-frame socket aim sat below the barrel-origin hold's early
  return, and one-handed the recoil's hand-back holds it for the whole spray - so the socket was turned on
  the spray's first frame only (one "socket turned ... 53.4 deg off before" line per spray, none after) and
  that offset rode the gun: above the reticle, always in the same spot. Two-handed the hold stands down,
  which is why it was right. The spray is now aimed before the hold.
- **The crossbow's lever between bolts was never the hands'**: the Fire-clip program (kCrossbowCock) is
  looked up from the clip name, and the clip was read only while the hands were Reloading - the lever plays
  while they are Firing. No "Crossbow Fire phase" line in the whole run. A Fire clip with a program of its
  own is now that program's clip.
- **The bolt in the chamber before the box**: the crossbow's AmmoModel is the chambered bolt, not the box
  (the box is the gun's own bone, X_AmmoBox); ShowAmmoModel at the pouch showed it. Shown when the reload
  ends instead.
- **The lever hard to grab**: lever grabs logged reach 0.72-0.99 of the 12 cm radius; 21 cm now, either side.
- **The room in stereo**: the cube keeps each texel's distance (metres, an R32F cube, from the eye image's
  linear depth the temporal guides already make - so with DLSS or AFW on), saved in the room file; the
  projection backdrop finds, per eye, the point its ray meets at that distance from the eye's own offset, so
  each eye has its own parallax. A room saved before this has no distances and stays mono until recaptured.

## 2026-10-23 - The 07:58 run: the bolt refused in its own shot, X at the bolt box, what the recording held

- **No bolt left the crossbow**: the Fire-clip program (the lever between bolts) was adopted on the clip's
  first tick, which is the shot's tick - the log has the Fired events, then "rounds 5/5 ... FIRE REFUSED"
  and the game's DryFiring: the trigger was zeroed before the round was spent, so the sound played and no
  bolt flew. The clip now plays on its own to 0.05 s short of the lever (0.85 s, scaled by the clip's
  length) and is adopted there.
- **X at the bolt box**: the crossbow's Reload ejects at 1.95 s (the lever up, the box on), the box
  (X_AmmoBox) the part, as the Tommy's drum; X also drops it while the reload waits at the box itself
  after the lever. A dry crossbow's own reload waits for the hand, as the Tommy's.
- **The lever in the 07:58 recording**: the drawn hand follows the clip's own path exactly (the palm
  10-14 units off the lever's tip all along the stroke), with the fingers opening flat over it (index and
  middle curl 119 -> 15 deg) - the clip's own pose, the same in the game's reload. Not changed.
- **The left-handed crossbow** could not be measured from it: a pose recording does not rebuild the
  mirror, and the gun's drawn place was not in the file. Recordings now carry `weaponfix` (the drawn
  gun's correction and its frame) and `mirrorplane` (axis and plane) every frame.

## 2026-10-23 - The 21:20 run: the lever's grab and fist, the seams, a sweep at launch, the right hand

- **The lever down with no grab point** (21:25:19): the lever-down pull completed 9 ms after the box was
  seated. A pull begins already dragged when the hand still grips inside its reach - meant for the next
  stroke of the same part (the pump back then forward) - and the hand still squeezing the seated box was
  inside the lever's widened 21 cm reach. Now only the reload's first pull or the next stroke of the same
  part carries the grip over.
- **The lever's grab point** was the clip palm's first sample, not the lever: measured from the 21:21
  recording (X_LeverNUB in the grip's frame while each program waits), 6 units under the tip for the pulls
  up and 11-14 off for the pulls down. Each lever path now starts at the tip.
- **The lever's pose**: locked on the lever, the hand took the clip's fingers, which open flat over the
  stroke; it now keeps the gun's grip fist (hand_pose rule 4, partClosed).
- **The seams in the room**: every splat replaced the cube out to the rim of its view, so neighbouring
  captures met at hard edges; a splat's weight now falls to 0 over the outer fifth of the image and it
  blends over what is there.
- **A capture sweep at launch**: the F10 preferences save every toggle, and the saved "Capture this room
  now" started a sweep at launch before any level existed. A capture is refused outside gameplay.
- **The right hand low and turned (unresolved)**: the placement settings (hands.ini, weapons.ini,
  vrpreset.ini, the F10 preferences but that one toggle), the recenter, the camera height, the runtime and
  the drawn palm (on the controller in 984 of 1318 hand-back trace lines, the rest within 2.4 cm during
  recoil) all match the morning run, where the hand was right. Which controller profile the runtime bound
  per hand is not logged (the SteamVR shim's call surface forbids the query). The animation snapshots are
  for exactly this.

## 2026-10-23 - The 23:26 run, read from the animation snapshots: the lever held in the clip's open hand

The first use of the animation snapshots (F10 Diagnostics): the crossbow's Fire clip, lever up and down by
hand. Mid-stroke the drawn left hand sat flat beside the stock, then open beside the lever's T-handle with
the fingers up - never round the handle. The lock drew the hand where the CLIP's hand is, and the clip
pushes the lever with an open palm; the closed fingers alone (rule 4) could not put it on the handle. A
handle the hand closes round now puts the fist centre on the lever's tip bone (X_LeverNUB, from
GetBoneCoords, into the hands' component space, then onto the drawn gun as any clip point is), the wrist
turned as the clip's. The right hand's fist trim the tester set in that run (up -6.3 -> +0.4 cm, forward
1.2 -> 2.5, across 8.3 -> 7.9) is the saved value from here.

## 2026-10-23 late - The lever's handle read from the lane, not GetBoneCoords; the room at 1024

- The 23:42 snapshots: the fist closed on the lever's crossbar at the stroke's start, then stayed where the
  crossbar had been while the lever rose and came down. GetBoneCoords on X_LeverNUB returned the lever's REST
  place through the whole held clip, while the weapon lane's copy of the clip pose (g_wAnim, the pose recordings'
  source) moved. The handle is now taken from the lane's pose, carried into the world by the gun's root bone
  (GetBoneCoords on bone 0, which does not move against the gun), the written weapon size and DrawScale between.
- The room cube's faces are 1024 (were 512) and the projection backdrop 1536 per eye (was 1280), on the tester's
  ask for a more detailed loading screen; a room file is 48 MB, and a 512 one no longer loads (recapture).

## 2026-10-24 - The lever's handle by the weapon actor, the shotgun's fist on it; rooms compressed

- The 00:18 snapshots, with the handle read from the lane's pose through the gun's root bone: the fist sat about
  10 cm under the risen crossbar and to its right, and the hand stayed open. The handle is now placed as the pose
  recordings' replay places every weapon bone - the weapon actor's location, rotation and DrawScale times the bone as
  the lane wrote it - and its place is logged twice a second while held (`[hands] lever handle at ...`). The
  crossbow's own rest pose holds its flat stock loosely; a hand closed round the lever takes the shotgun's rest
  fingers, which wrap a round pump.
- Room files are BVRROOM2: each colour face a JPEG (quality 0.92), each distance face a 16-bit PNG in millimetres
  (core/gfx/room_codec, host-tested: colour within 3 levels, distances to the millimetre). The tester's 1024 Medical
  Pavilion room measured 48.0 MB raw, 2.3 MB compressed; a raw room is rewritten compressed on its first load.

## 2026-10-24 - The lever's bar is its middle, not its end; the crossbow's left-hand support mirrors

- The 02:45 snapshots and the new `[hands] lever handle` lines: the handle moved through the stroke (component x
  30 -> 59 and back), and the fist landed on the crossbar's right END at the grab, then right of the bar all stroke -
  X_LeverNUB is the bar's end, ~12 units off the lever's pivot to one side (the 21:21 recording: NUB y -9.7 against
  the pivot's +2.4 in the grip frame). The fist now goes to that point projected onto the gun's own centre plane
  (g_mirU / g_mirPlane, the plane the left-hand mirror uses: -1.65 along Y for the crossbow), the bar's middle.
- The left-handed crossbow: measured at last from a recording with the drawn placements (the fists against the
  weapon actor, in its axes), the gun hand sits within 2 units of a mirror of the right-hand hold (y +4.9 against
  -6.5), and the support hand is the error - and the 02:46 snapshot shows it on the far side of the stock by the
  bow's limb. That is gripSameSpot, which kept the support hand on the unmirrored spot; it came from reading a
  replay that does not rebuild the mirror. Off for the crossbow; it mirrors as every other gun.

## 2026-10-24 later - The weapon actor's frame IS the drawn hands' frame; the lever handle used as read

- Checked offline against the 00:17 crossbow pose recording (545 frames, `tools\blender\pose_capture.py`'s
  format): the weapon actor's placement (location, rotation, DrawScale) taken into the hands' component space lands
  on the PALETTE-CORRECTED grip socket - handfix applied to engine bone 43 - within 0.0 cm in every frame. So a weapon
  bone carried out through the actor is already where the hands are drawn; it is not a clip-space point and must not
  go through on_gun or the gun hand's placement. a95f3ba did both to the lever handle: against the recording that
  moved the fist 7-12 cm at the lever's rest and 20-26 cm with the lever up, which is the 02:45 snapshots' fist on
  the bar's end at the grab and right of the bar through the stroke. The clip's own palm sits 6-12 cm from the raw
  handle all stroke (the open hand on the T-handle) and 13-21 cm from the twice-placed one - the second number is
  what the old `[hands] lever handle` line reported.
- The bar's middle is found in weapon space, where X_Lever (the pivot, on the gun's centre line: y +1.6 against the
  NUB's -6.1 in the written pose) and X_LeverNUB share one frame: the NUB brought to the pivot's coordinate along the
  mirror record's sideways axis u. No centre-plane constant, no grip-frame conversion. The log line now also says how
  far the real controller palm is from the handle - at the grab that should read a few cm, or the grab zone and the
  handle disagree.

## 2026-10-24 afternoon - The crossbow's crossbar measured in Blender; the left-handed replay's gun

- The 12:21 headset run said the lever hand and the left-handed support hand were both still wrong, so both were
  rebuilt in Blender from that run's pose recording (`pose_capture.py --record`) before any more game code.
  The replay matches the animation snapshots: on the lever the hand stays open with the bar at the heel of the
  palm, and the left-handed support hand is open, palm up, beside the stock.
- **X_LeverNUB is the crossbar's MIDDLE, not its end.** The lever skin within 10 units of the NUB runs 16 units
  along the lever bone's Y axis, from -8 to +8 about the NUB. The wooden roll's radius is 3.9 at the drawn size
  and the gold end caps are fatter. The lever arm runs off along the bone's X to the pivot, 37.7 units away. So
  the 2026-10-24 "bar's middle" corrections (a95f3ba's centre-plane projection, then the pivot projection)
  both moved a point that was already right.
- **On a mirrored frame the replay's gun is not where the game draws it.** pose_capture places the gun by its
  actor, which the mirror does not move, while the game draws it on the hands' grip bone 43, which the mirror
  does move. That bone keeps a positive determinant: the game turns the gun as a solid and does not reflect it.
  `mirror_hold_mock.py` hangs a crossbow on bone 43 instead. In that drawn frame the support palm sits 20 forward,
  14 to the gun's left and 4 down, with the fingers open. The game's own right-handed hold, mirrored, puts the palm
  24.5 forward and 6.6 under the fore-stock, closed round it.
- The lever designs are in `lever_grip_mock.py`: the crossbow's rest fist (`hold_reference.py`) put on the bar
  along the fist's measured handle axis (hand_grip.h), turned so the forearm points at the shoulder, and the
  fingers opened until they rest on the bar. The pose the tester picked, frame 70 of the replay, works through
  the whole stroke if the hand keeps its angle to the GUN and the bar turns in the fist. If the hand is fixed to
  the lever instead, it tips back onto the heel of the palm at the bottom of the stroke. Not built in the game
  yet: the mock-ups wait on the tester's approval.
- Replay traps found on the way: a render re-evaluates the actions, so they are taken off before a pose is edited.
  The replayed arm carries a slightly non-uniform scale from the IK's affine, so a pose matrix set under it lands
  off by up to 3 units until the residual is corrected.

## 2026-10-24 later afternoon - The approved crossbow holds in the game; what the left-handed hold really does

- **The lever (option A, approved):** `grip_crossbow_lever.h` is generated by `lever_grip_mock.py --emit` from the
  design on the 12:21 replay, at the frame the tester picked. It holds the free wrist's turn against the drawn grip
  bone 43, the wrist's offset from X_LeverNUB in the grip's axes, and the fingers. bones.cpp puts the wrist there by
  this hand's own correction about its pivot while the hand is closed on the lever. The hand pose engine's rule 4
  takes the table's fingers. The NUB is used as read: it is the bar's middle. Right-handed only.
- **The replay's bone frames are a few degrees off the engine's.** On the same frame the replay's wrist-to-knuckle
  vectors differ from the recording's own engine bones by about 6 degrees and 1-4 units. So the emitter copies only
  what agrees: the wrist against the bar's middle agrees within 0.5 units and 3 degrees. The finger rows are the
  engine's exact crossbow rest table, each finger turned by the design's angles about the design's axis, taken in
  the wrist's GAME frame. A Blender pose bone's own frame is reoriented, and the first emit turned the fingers about
  the wrong axis because of it. `lever_game_check.py` draws the header through the game's placement on the replay;
  it matches the approved mock-up, with the fingers a little tighter on the bar.
- **The left-handed two-handed hold, measured from the 12:21 recording's raw bones, not the replay:** the support
  hand is the game's own two-handed pose mirrored about the gun's centre plane, within 1-2 units at every joint.
  The gun hand's grip is the mirror of the right-handed one within 5 degrees. The drawn gun (its actor) stands on
  the drawn grip bone within 0.3 units, with no turn. The fault is the two-handed AIM: the real right hand sits
  10-19 cm to the player's left of the grip point all through the hold (`[twohand] off hand ...`), so the aim turned
  the gun 56 degrees on average. That swings the bow onto its side, and the hand carried with it reads as open
  beside the stock. Right-handed holds turn 8-21 degrees. The two runs that used the unreflected grip point
  (gripSameSpot) sat 4-7 cm from the real hand. The left-handed hold now keeps the offset the real hand had when it
  took hold, and logs it in the gun's grip frame (`[twohand] left-handed hold: ...`). Why the real hand sits there
  is still open; that log line is the measurement for it.

## 2026-10-24 evening - The 15:22 run: the stuck lever, X on the crossbow, the box in the clip's grip, the launcher's arms

- **The lever stuck up (15:23:29):** a squeeze at the crossbow's lever while idle, with 2 bolts still in the box, began
  the whole Reload program (lever up, box off, pouch, box in, lever down). Once the lever was up, the only way on was
  pulling the box off. The crossbow's reload no longer begins from a grip (reload_rig.h Program::gripStarts = false):
  it begins with X, or when the gun runs dry and the game's own reload is adopted.
- **X on the crossbow fell silent with bolts left:** every press came while the Fire clip waited for the lever between
  shots. That program ejects nothing, so `ejectNow` found no eject. X there now ends the program, runs the Fire clip
  to its end and asks for the eject the moment the gun is idle. The box drops and the reload goes on from the pouch.
- **The new box held as the clip holds it:** the Reload clip's hand holds the new box from about 1.5 s to 1.7 s, then
  seats it at 1.80 (reload_pose.py). The take and the seat now hold the clip at 1.70 with the box in the clip's hand,
  instead of flat at the palm with the clip at 1.95, where the box is already on the gun.
- **The launcher's arms with the manual reload off:** its reload (and the crossbow's) was owned "in view", which places
  both arms against the camera, far in front. Both now play at the gun, with the clip's own motion of the gun hand
  layered in full (handback::gun_motion), so the breech and the box move with the hand that works them.
- **Replay trap fixed:** pose_capture.py gave the gun's grip and tip bones (43, 44) the right hand's correction,
  because they sit in its cluster range. The mod moves them with the hand that HOLDS the gun. On left-handed frames
  that drew the gun off the hands, which made the 12:21 left-handed comparison pictures wrong.
- **The left-handed support hand is unresolved.** Against the raw bones, its joints sit at the gun-plane mirror of the
  right-handed support hand's, within about 2 units. Every finger bone points along its finger and the curl matches.
  But a close render of the same frame still shows it beside the stock, not cupped under it. Not changed until the
  tester says which hold is meant and what is wrong with it.

## 2026-10-24 late - The left-handed two-handed bug is the aim's ROLL, not the support hand

- The tester: crossbow in the left hand, then two-handed, gives "the exact same bug it always has". On the 15:22
  recording the support hand is right in every frame: its engine bones are the mirror of the right-handed hold within
  3 degrees, rolls included, and drawn through both hands' corrections it is still within 3 degrees. What changes on
  taking hold is the gun. Rendered from the eye, the left-handed two-handed frames show the crossbow rolled onto its
  side, and the support hand under the stock then reads as open beside it.
- Measured about the barrel (the drawn grip bone's x axis; the crossbow's limbs sit 35 units along it), the gun's
  turn on taking hold was 52 degrees, 48 of them roll. The two-handed aim is the shortest swing taking the fore-grip's
  direction onto the real front hand, and the fore-grip lies under the barrel, so the swing rolls the gun - against
  the rule in two_hand_math.h that the roll stays the rear hand's. On top of the left wrist's own tilt, about 40
  degrees from upright against about 20 right-handed, it lands on its side. The right-handed hold rolls about 35
  degrees too, from nearly upright.
- two_hand::without_twist takes the part of the turn about the barrel out (a swing-twist split, host-tested). The
  left-handed hold uses it; the right-handed hold is unchanged until the tester asks for it there too.
- Bone 44 of the hands rig is IKbindLhandDummy, the left hand's IK target on the gun, not a muzzle; the grip bone's x
  axis is the barrel.
- The 12:21 and 15:22 snapshot and replay pictures of this hold were read as the support hand being wrong, and the
  first fix (the aim keeping the grab offset) went after the hand. The pictures that settle it are from the eye, with
  the gun drawn on the hand that holds it.

## 2026-10-24 night - "The left hand two hand" is the RIGHT-handed hold's support hand; the box's carry; the launcher

- **Which hold:** the 16:54 run's log has the weapon role RIGHT throughout, and no left-handed-hold line at all. The
  tester's "left hand two hand on the crossbow" is the LEFT hand supporting the crossbow held in the RIGHT hand. Every
  fix since 2026-10-23 went to the mirrored left-handed hold the tester was not using. The roll removal measured
  0-5 degrees there on this run, so it works, just on the wrong hold.
- **The support hand itself:** the two-handed hold draws the crossbow's idle-clip left hand (grip_rest_poses.h,
  Crossbow__FidgetCrossbow), with its palm against the stock's side and the fingers straight up along it. That is
  not a grip, and it has been the support pose since the hold was built. A new pose waits on the tester's choice:
  support_candidates.py puts the shotgun's, launcher's and Tommy Gun's own support grips on the crossbow's
  fore-stock, at its station, raised onto the stock's underside. lever_grip_mock.py --grip-mesh/--wrap closes a hand
  onto the stock's real skin; a cylinder fit fails on the boxy stock.
- The crossbow keeps the rear hand's roll in the RIGHT-handed hold too: every right-handed grab rolled it about
  16 degrees.
- **The box carry was against the wrong hand:** the 17:00 capture had the box 19 units out along the hand. The carry
  put the box where the clip has it against the clip's own hand at the held time, but while the reload holds the
  weapon clip at 1.70 s the hands clip is not playing ("hands None"). So that hand was an unrelated pose. The box is
  now a designed grip generated from the clip's hold at 1.70 (clip_grip_emit.py -> grip_crossbow_box.h): the fingers
  round the box, the box 12.3 / -7.5 / -2.4 against the wrist.
- **Clip times in Blender:** the glTF actions run at the scene's own rate (24). hold_reference.py and the first
  clip_grip_emit run forced 30 and sampled the wrong moment; frame 0 is unaffected.
- **The launcher's arms:** at the gun with full gun motion still moved only the free hand. The manual reload's keep
  record passes only a shot's recoil, and it zeroed the gun hand's part. With the manual reload off, a reload played
  at the gun now layers its full motion on the gun hand (handback::reload_full_motion).

## 2026-10-24 late night - Each hand keeps its own trim; the left-held gun was 24 degrees off the real hand

- The tester: the crossbow's left-right rotation differs between the hands. The 18:23 snapshot of the left-handed
  two-handed hold shows the crossbow turned across the view, bow out to the right. On the 18:15 recording the
  left-handed aim turned the gun 32 degrees on average (up to 106), with the real right hand 18 cm off the grip
  point. Right-handed it was 7 degrees and 7 cm.
- Cause: holding a gun, the left hand took the RIGHT hand's rotation trim, mirrored (frame_context.h
  mirror_trim_deg; the 2026-10-19 choice, when the left hand's own trim was a plasmid hand's). A trim aligns a
  controller with that hand's drawn wrist bone, whatever the hand shows. This tester's controllers do not sit
  mirror-symmetric in the hands: the right trim's mirror (-64.7 14.8 162.5) is 24 degrees off the left hand's own
  tune (-46.9 35.2 133.2). At a fore-grip about 20 cm from the hand, 24 degrees is 8.4 cm, which is the 9-10 cm every
  left-handed grab measured. Each hand now keeps its own rotation trim and its own fist offset, mirrored or not.
- (Withdrawn the same evening, at the tester's word: a weapon switch keeps the hand straight and where it was, so the
  flamethrower cannot be turned to its side handle on the switch. The quarter-turn roll was taken out again.)
- With the manual reload off, the game's own reload owns both hands: the two-handed grip lets go as it begins and
  takes nothing until it ends (handback::game_reload). A reload whose clip works the gun's parts (the launcher, the
  crossbow) also holds the gun hand's controller where it was when the reload began, fading with the reload's
  weight, so the clip moves the whole arm.

## 2026-10-24, late night - The flamethrower's centre plane is its tank's, not its bones' median

- The tester: in the left hand the flamethrower's grab point is in the middle of the model; it should be the handle on
  top. A gun in the left hand is drawn turned about its centre plane, and the support hand is mirrored about it, so
  the plane has to be the gun body's real symmetry plane. The plane was the median of the weapon bones' sideways
  positions: -8.54 in weapon space (logged -10.68 after the draw scales). The thrower's hose bones sit far to one
  side and pull that median. Measured in Blender on the idle clip: the tank body's mesh is centred at -15.6, the top
  handle (Bone_Wrench's mesh) at -15.2, and the clip's left palm grips there at -16.2. Mirrored about the median,
  the left-hand grab point and the drawn tank both sat about 7 weapon units off the handle.
  gun_geometry::measured_centre gives the thrower -15.4, converted like the median.

## 2026-10-25 - The left-held flamethrower cannot be held as a solid; it is drawn reflected

- **Not a regression.** The tester reported the left-held thrower 180 degrees off after dffe2f9 (each hand's own trim)
  and 8c672a0 (the tank's centre plane). An F10 A/B of both, each flipped both ways in one run (20:21), changed
  nothing the tester could see.
- **The cause, from the 20:22 captures** (one eye, the gun in each hand): in the right hand the thrower's ribbed side
  handle is on the right of the tank and the hand is on it. In the left hand the same gun is drawn the same way round,
  the handle still on the tank's right, and the mirrored left hand grips the bare left of the tank. The left-handed hold
  draws the gun as a SOLID mirror (mirror_math.h mirrored_solid_u: the rig's reflection times the gun's own sideways
  flip, a rotation), which keeps the gun's handedness; a gun with a handle on one side can never bring it to the other
  hand. The centre plane only moved where on the bare tank the hand landed.
- **The fix: the thrower is drawn reflected.** The solid mirror is `mx * grip * F` pinned on the plane, so the gun's own
  reflection about that plane, in its own space, gives `mx * grip`: the exact mirror image of the right-handed hold,
  whatever the plane (host suite mirror-math). The skin palette is CPU-skinned (session 87), so the reflection goes on
  the gun's palette in the gather (`v M F`), and on a static-mesh draw's LocalToWorld (`F L`, WorldToLocal `W F`).
  Reflected geometry turns its winding round; its DrawIndexed calls get the game's rasterizer state with
  FrontCounterClockwise turned round, given back before the next draw that is not the gun's.
- **Which draws are the gun's.** First tried: the draws after the gather skinned the gun. The 20:46 run (headset:
  mirrored correctly, but inside out) flipped NOTHING - no draw at all came while that was the last gather, so the
  gun's skinned draw does not follow its own gather. Now: a DrawIndexed whose stack carries the skinned bake's return
  address (`+0x3EDCBF`, the hands' skinned draw's stack, session 87) AND the gun's mesh instance pointer (the one the
  gather skinned). The 20:53 run: every skinned draw matched (the hands drew inside out too) - the instance was a
  stale slot in the mod's own frames, two dwords up. It now counts only ABOVE the bake's return address. The gun drew
  BLACK in that run: only its first draw (the one with the bake on its stack) was flipped, and the skinner (rs10,
  `+0x5EBAB0`) transforms position and all three basis vectors by the same matrix, so the lighting data is
  consistent - the later passes over the same vertices, not flipped, failed against the first one's depth. Now the
  gun's first draw records its vertex and index buffers and offsets, and every later draw from the same place is
  flipped too, until another mesh's bake draw lands there.
- The 21:00 run: the hands were right again and the gun inside out again - NO skinned draw carried the gun's
  instance above the bake. The instance is not on the draw's stack, and the bake address `+0x3EDCBF` is on about 60
  draws a frame (roughly 6,000 a second), not only the skinned ones. The order trace showed the frame's gathers as
  one batch (`g o h o`: the gun, another, the hands, another) before all the draws. Both stack markers are dropped.
- **Now: the index count.** The viewmodel draws into its own slice of depth (viewport MaxDepth 0.010 in the
  temporal census of the same runs: about 10 draws a frame); its skinned meshes come from the 56-byte vertex ring;
  the hands are one draw of 26,178 indices, repeated per light pass. So while the reflected gun is held, a draw in
  that slice from 56-byte vertices with any other index count is the gun's. frame_inspector's draw tap gained an
  optional callback with the draw's arguments (null for every other game). Not yet seen; `[gunflip]` lists the index
  counts it flipped and passed.
- **Headset, 21:06: "flamethrower works well".** Merged to staging in #105.

## 2026-12-14 - The chemical thrower's support hand holds its wrench

**Derivation:** `tools\blender\reload_pose.py --part Bone_Wrench` on `FidgetChem`, `FireStartChem`, `FireLoopChem` and
`ReloadChem` (`palm_in_part_ue`, `part_point_in_gun_ue`, new outputs). In every frame the clips' left palm sits at
(3.5 25.9 0.0) in `Bone_Wrench`'s own frame (Unreal axes, gun units). Firing turns the wrench about 43 deg (177.7 ->
135 deg), which moves that point 24 units, from (12.5 -16.6 22.4) to (-9.9 -20.9 31.9) in the grip frame.

**Runtime check:** the simulator measured the same point from the live bone (`bones::weapon_bone_pose`) as
13.0 -16.4 21.9 at idle and -10.5 -20.7 31.7 firing. The weapon skeleton's space is therefore the grip's, and the
mod's quaternions match the tool's.

**What uses it:** `bones.cpp wrench_grip`. The two-handed grip point moves by what the palm point has moved since
the wrench's bind pose, so the hand rides the wrench when it turns. The hand's turn does not follow the wrench yet.


## 2026-12-15 - The research camera in the hand

The research camera (`ResearchCamera`) has no model of its own: DrawType 1, no StaticMesh, no Mesh. Its lens is the
HUD movie's CameraOverlay clip, which `CallHUDFunction('ShowCameraOverlay')` turns on when the camera is raised; the
depth-of-field pass (the R24G8 bind, see the HUD capture notes) blurs the view around it. In VR both are a flat sheet
over the whole view. `research_camera.cpp` replaces them with the camera in the hand.

- **The photo's view is the hand's.** `CameraDamageFactory::CalculatePhoto` is native: the exec thunk is at
  `+0x269F60` and its body at `+0x26A070` (`patterns.h` `kCalculatePhotoRva`, 24 prologue bytes checked). Derivation:
  the wide string `intUCameraDamageFactoryexecCalculatePhoto` (`+0x1122630`) is referenced by the native table entry
  at `+0x1686E60`, whose impl dword is 0 in the file; the static initializer at `+0x1EAE0` writes
  `0x10B69F60` into it (image base `0x10900000`). The thunk calls the body as thiscall with three stack arguments
  (ShockPlayer*, PhotoScore* out, Actor** subject out; `ret 0Ch`). The body reads the pawn's controller
  (`pawn+0x450`), takes its view from `eventPlayerCalcView` (`+0x1C37D0`, the camera detour) and its field of view
  from the controller's FOV (`+0x45C`, `kPcWorldFovOffset`). The detour sets that FOV to the cone (50 degrees by
  default) and a flag that makes the camera detour return the hand's aim pose, mapped by `xr_pose_to_game`; both are
  restored when the body returns. So the photo's subject, centring and size are judged in a cone in front of the
  camera, not along a laser.
- **It runs every frame**, about twice: the game tracks the subject for the HUD continuously, then once more for the
  shutter. `FPhotoScore` is seven ints (Centering, Size, Pose, DeadPenalty, RepeatPenalty, NumSubjects, TotalScore)
  then the `EPhotoRejectReason` byte at `+0x1C` (ShockPlayer.uc); the mod logs it when it changes
  (`[cam] in the cone: ...`).
- **The lens overlay** is dropped at the Flash call (`wheel_state.cpp`'s ExternalInterface detour drops
  `ShowCameraOverlay` on the HUD movie while the camera is held). The depth-of-field pass is set to Skip
  (`hud_capture::set_depth_of_field`), and back to View when the camera is put away.
- **The model** is the world pickup's StaticMesh `Pickup` with material `WP_Camera.Camera_Shader` (UModel). Loaded,
  it is the top-level object `WP_Camera.Pickup`. The cooked game keeps it only in the maps that place a camera pickup
  (`ResearchCameraAndFilmPickup`): 2-Fisheries, 3-Arcadia, 6-Resi, 6-Slums. Its bounds are about 34 x 28 x 37 uu, on
  its base (z 0..37), lenses toward -Y. Elsewhere `DynamicLoadObject("2-Fisheries.WP_Camera.Pickup")` and
  `StaticLoadObject` (`+0x6EC3A0`, called from execDynamicLoadObject `+0x724810` with flags 0x2002) with the .bsm path
  given as the file all return null in under a millisecond (tried 2026-12-15 in 4-Recreation and 3-Market): the
  engine will not open a map file as a package. There the screen shows without the camera. (Superseded 2026-12-16,
  below: the mod reads the model itself.)
- **Holding it** was, on 2026-12-15, the spare-magazine method (`dropped_part.cpp`), a `PhysicalReactiveActor` placed
  on the wrist. It collided with the player and the fingers went through it. Replaced 2026-12-16, below.
- **The screen** is core (`vr::set_hand_screen`): two quad layers on the hand's aim pose. The picture is the part of
  the left eye's image inside the cone, cut with CopySubresourceRegion into its own swapchain; a frame with a ring and
  a cross goes over it. It is 10 cm, 1.5 cm left and 1.5 cm down of the aim pose and 7.5 cm back, on the camera's
  back. `vrcam on|off|status|body|turn|screen|size|scale|fov` tunes it live.

## 2026-12-16 - The research camera drawn by the mod, from the game's files

The engine cannot give us the camera's mesh outside the four maps that hold it (above), and a spawned actor collides.
So `camera_model.cpp` reads the mesh and its texture straight out of the installed game, and `camera_render.cpp`
draws them in the hands' own pass. It works in every map, in either hand, and touches no actor.

- **Seek-free gate.** `StaticLoadObject` (`+0x6EC3A0`) fails at `+0x6EC422` because the global at `exe+0x1888628` is 1
  (set at `+0x6DB83E`: the cooked build is seek-free). Clearing it lets the load go on, and it then faults inside the
  loader 78 ms later. `DynamicLoadObject` also refuses a hardlinked copy of `2-Fisheries.bsm` named as a script package
  (`Build\Final\BVRCam.u`, `BakedScripts\pc\BVRCam.U`). The engine path is closed; the file path is not.
- **The mesh** is the export `Pickup` (StaticMesh, outer the Package export `WP_Camera`) in
  `ContentBaked\pc\Maps\2-Fisheries.bsm`, found through the package's name, import and export tables
  (`tools\bsmesh\vpackage.py` reads the same layout). In its serialized blob the streams follow a `u8 1, cidx N`
  near offset 133: N vertices of 48 bytes (position as 3 floats in Unreal axes, then a 3x3 basis whose first row is
  the normal), then `u8 1, cidx N` and N (u, v) float pairs, then `u32 0, cidx M` and M u16 indices. 2115 vertices,
  2085 triangles. The reader scans the first 4 KB for that shape and checks the counts rather than trusting one
  offset.
- **The texture** (`Camera_Diffuse`) is not in the map: cooked textures live in
  `ContentBaked\pc\BulkContent\BulkChunk{0,1,2}_N.blk`, indexed by `Catalog.bdc`. The catalog is, per chunk file:
  an 8-byte header, a cidx-length UTF-16 file name, a cidx count, then per entry a cidx-length UTF-16 texture name, a
  cidx-length UTF-16 package name, a u32, then u32 offset, u32 size, u32 size, u32. Camera_Diffuse is DXT1 2048 with
  5 mips (2048 to 128) in `BulkChunk0_7.blk`. Checked against UModel's export of the same texture (mean error 5.9 of
  255).
- **The hands' pass.** The hands are skinned on the CPU (the gather writes skinned vertices); their vertex shader has
  one cbuffer, `$Globals` (768 bytes): `worldViewProj` at byte 160 (rows c10-c13, clip = dot(position, row)),
  `localEyePos` at 224 (c14), `vertexClipPlane` at 240 (c15, SV_ClipDistance) and `localToWorld` at 704 (c44-c46).
  Their draw (index count `kHandsIndexCount`) repeats about three times per eye, all depth LESS_EQUAL into an
  R11G11B10 target. After each one, with the game's c0 still bound, the camera draws: its own vertex shader takes the
  mesh to the hands' mesh space with a matrix in b1, then to clip with the game's rows. It shares the hands' depth,
  so the fingers sort against it.
- **On the hand.** The hands' bind space is their Havok skeleton's reference pose (the vertices weighted to
  `Bip01_R_Hand` sit about it). The camera's matrix is: the wrist's skin from the composed palette (`palette.cpp`
  keeps the last one of each wrist), the wrist's reference pose, `R_grip` in the wrist's frame (both constants in
  `camera_render.cpp`, from `tools\bsmesh`), then the placement (`vrcam body|turn|scale`). In the left hand the
  drawn wrist is the right's mirrored (`mirror_skins`), so the rig's mirror `mx` goes between the skin and the bind.
- **Held to the eye (2026-12-28).** The game's near plane is 10 uu, 10 cm, so the camera was cut away as the eye came to
  its screen. While it is in the hand the plane stands at 3 uu (`kNearClipRva`, one global float every scene, cull and
  effect reads), and the depth readers are told (`temporal::set_near_plane`).
- **The second hands** (gun + plasmid) draw with the same index count, in their own space, moved with the other
  hand. Every skinned mesh is gathered before any is drawn, so the gather cannot mark the draw. The draw's own
  `localEyePos` (c14) tells them apart: the game thread puts the head in the game's hands' space (their actor's
  frame and DrawScale, `palette::world_to_hands`), and a draw whose c14 is more than 12 uu from it gets no camera (the
  vertex shader puts it behind the near plane). As the hands meet, the two spaces come within 12 uu and a second camera
  hung in the air (headset, 2026-12-28), so the head is put in the second hands' space too, and a draw whose c14 is
  nearer to that one is theirs. In the simulator the game's hands read c14 (-1.2, +-3.0, 8.6)
  against a computed (-1.2, 0.0, 8.6); the second hands read (28.8, 11.0, -4.5). Matching by draw order (the
  vertex ranges in gather order) held in the simulator and failed in the headset: the camera floated between the
  hands. c44-c46 (`localToWorld`) is not filled for these draws (zeros or another pass's values): do not use it.
- **The pose slots are roles.** `get_hand_pose(1)` is the weapon hand on whichever controller holds it (see
  `left_handed`); the camera always reads slot 1 and only the drawn side follows the hand-over.
- **The grip.** The hands' animation package has `Default__CameraFire` and `Default__CameraLoad`: two-frame stills
  with the right fingers closed (about 105 to 130 degrees summed over each finger's three joints, against about 20
  at rest). The game plays them only for the shutter and the film; its idle for the camera is none, a flat hand.
  While the camera is held, `palette.cpp` re-poses the weapon hand's fingers with CameraFire's joint rotations
  (parents first, each joint at its rest offset): on the final pose of the drawn hand, just before it is placed.
  The rest offset matters (2026-12-28): a right hand drawn from a mirrored plasmid pose has its joints spaced wider, and with the drawn offsets its fingers hovered above a camera held in the left hand.
  The grip also comes after the free hand's own finger corrections, which would otherwise be added on top of it.
  The thumb is the exception (2026-12-28): the clip's covers the finder, so its three joints are ours.
  They were solved on the hand's own skin and bones: the pad flat on the back face, upright between the finder's ring and the body's edge.
- **The button under the hand.** The game's mesh has its shutter button, the large dial on the top, at the far end from
  the hand.
  The mesh is flipped along its own X as it loads, so the button lies under the holding hand's fingers in either hand;
  the lens and the photo are quads of their own and are not flipped.
- **The other hand on it.** The game's camera clips pose the right hand only, so the free hand's hold is the holding
  hand's own, reflected in the camera's middle plane (`camera_hold.h`): the wrist through the rig's left-right basis,
  the fingers by the same grip through the same basis, in the game's hands and in the second hands alike.
  Its palm takes hold within 8 cm of that place and lets go past 14 cm.
  What a plasmid hangs on the free hand (Security Bullseye's ball, the ice shards, the insects) is hidden while that hand holds the camera (`rig2_effects_hide`): the ball covered the finder.
  Only the drawn hand's target moves (`bones.cpp hold_camera_with_free_hand`), so the arm and the sleeve follow; the
  aim, the photo and the grabs still read the controllers, and the camera points with the holding hand alone.
- **Past the eye's view.** The lens shows the eye's own image, so a camera turned away from the head's view asks for
  rays that image does not have; its last row then ran down the lens in stripes.
  The scene is folded back at the edge instead, and the picture's alpha keeps how far out each ray is: the lens goes out
  of focus with it, as a whole and by the ray. The same picture serves both eyes.
- **The glass.** The game's own focus is `DepthOfFieldEffect`, a pass over the whole view that keeps the middle sharp; it
  is skipped while the camera is in the hand and cannot run on the lens alone.
  The finder is a real shape (2026-12-28): `vs_screen` builds a bulging glass in a rounded frame that stands out of the back face, 64 segments round, with no vertex buffer.
  The picture lies a little behind the glass, so it moves against the frame with the eye and the two eyes see it deeper.
  The mark in its middle has the proportions of the game's own camera view (`CameraOverlay` in the HUD movie): a grey outline 0.176 of the view's half height, a dark see-through ring inside it, and a clear hole of 0.044.
  It is drawn in the shader and lies in the picture's plane.
  `ps_screen` gives the lens its look: sharp in the middle, soft towards the frame, with the glint and the rim of a
  convex glass, lit by the picture's own mean brightness so that a dark room gives none.
- **Held up, not pointed.** A camera held up like a real one does not point along the controller's aim pose. The
  screen and the photo's cone turn together against it (`vr::HandScreen::turn`, additive, identity by default;
  F10 > Hands > Research camera, the tilt/turn/roll rows; `vrcam aim p y r`). The body's place in the hand is the
  user's headset tuning, baked as the default.
- **Photos.** With the lens along the hand's pointing direction, a photo of the two corpses in the test save scored
  centering 26, size 50, two subjects, and the game's grading screen showed research progress (simulator).

### The screen on the camera, the shutter and the grading card (2026-12-16 f)

- **Screen in the hands' pass.** The screen stands on the mesh's back face (+Y; the lens looks down -Y, X across,
  Z up, after centring on the bounds), drawn right after the camera with the same depth state, so the hand and the
  camera hide it where they are in front. Its picture: at the first hands draw of each eye's pass (no hands draw in
  the last three draws) the mod copies the bound render target, which then holds that eye's scene without hands
  (R11G11B10, the size of the eye image). The screen samples that copy where each pixel's lens ray lands: the vertex
  shader carries the far point of each corner's ray into the hands' space and projects it with c10-c13; that clip
  position is linear across the quad, so the pixel shader only divides. Writing into the same HDR target means the
  game's own tone map applies to the picture.
- **Trap: the pixel shader's b0 is not the hands' `$Globals`.** The game binds its vertex and pixel constants
  separately; reading c10-c13 in our pixel shader read the game's pixel constants and the picture came out black.
- **The shutter is a HUD call, the photo a console command.** Firing the camera calls the HUD movie's
  `ActivateShutter`; about 120 ms later the movie sends `RunConsoleCommand` with `TakePhoto`, a plain (not exec)
  function on the player controller that starts the camera's damage. With the screen on, the mod drops
  `ActivateShutter`, flashes the screen, and calls `TakePhoto` by name on the controller itself 120 ms later. The
  photo is graded as before.
- **The grading card is inside the HUD movie.** After `TakePhoto` the HUD gets `ClearPhotoInfo`, `DisplayPhotoInfo`,
  `AddPhotoInfo`, `AttachTrackIcon`, the photo bar calls and `DisplayPhotoInfo` again; the game pauses. A closes it:
  `ClearPhotoInfo`, `ShowAll`, `ShowCameraOverlay`, then the new-level message (`Warning.swf`, a panel). A shot with
  no subject sends `HUDMessage` instead. The mod shows the whole HUD capture as a parked world screen from
  `DisplayPhotoInfo` to `ShowAll`.
- **The lens is hidden once (2026-12-28).** The game calls `HideCameraOverlay` at every shot, just before
  `ActivateShutter`, and `ShowCameraOverlay` after a failed one.
  `HideCameraOverlay` plays the lens clip's closing from fully visible, so with the lens already hidden it shows the
  lens' rings for a moment, cut up by the HUD pieces' rectangles.
  `camera_lens.h` lets a hide through only while the lens is up.
  Without the camera's model (`camera_render::failed`) the mod leaves the game's lens and the head's view alone, so
  there is always something to aim with.
- **Each eye's pass, as the draw stream shows it (2026-12-16 g).** A depth + stencil clear of the eye's depth, then
  the hands' base pass (two hands draws), then shadow maps and the world, then the hands' additive light passes (six
  draws). The hands draw with viewport depth 0..0.01 (`hand_contact` may move them into the world's range). The world
  is never drawn behind the hands; dropping the base pass leaves the hands see-through (tried). The depth
  copied right after the base pass holds only the hands and the camera over the clear: that is the hands' mask.
- **The screen sees through the hands (2026-12-28).** The hand and the camera cover just what the lens is aimed at, and
  filling those pixels from around them showed scraps of the wall in the middle of the screen.
  In the one eye the picture comes from, the base pass is copied aside and erased (colour 0, depth 1) at the first
  world draw, so the game draws the world whole.
  At the first light pass the scene is copied for the screen, and the base pass goes back by depth.
  The put-back cannot wait for a target without depth: the game binds the scene's colour without depth several times
  in the middle of a scene.
  An eye is set aside only when the last eye with hands had a light pass, since that pass is what puts them back.
  Clears with no hands after them come between the eyes and do not count.
- **The photo on the card (2026-12-28).** The card's window is see-through in the movie: on the flat screen the frozen
  view behind it is the photo.
  In the world it showed whatever stood behind the card, with the player's own hand and camera across it.
  At the shutter the mod draws the lens' view into a texture of its own from the same copy of the scene as
  the screen's, so no hand is in it.
  It then draws that texture under the card's own art in the HUD capture, as a sepia print (`draw_card_photo`).
  The window is x 0.085 to 0.915 and y 0.115 to 0.895 of the capture.
  The hands and the held gun are not drawn while the card is up.
  The mesh's X runs to the viewer's left, so the photo is turned round for the card in the right hand; the left hand's
  mirror has done it already.
- **A real render from the lens: measured, not built (2026-12-30, #143).**
  A throwaway patch made `BuildDetour` call the scene build a third time after the second one, with CalcView yawed 90 degrees.
  In the simulator (instance copy, Release, Quest 3 views at 3012x3122, `afw off`) several thousand third builds ran with no fault.
  On 1-Medical with the pace uncapped, a third build every frame took the tick from 9.0 ms to 10.0 ms (111 to 100 builds/s), and every fourth frame did not move the average.
  The third build's own mean was 1.1 to 1.2 ms there; the GPU was not timed, and other game copies were running.
  So the engine accepts an extra view; what does not is everything of the mod's that hangs off a Present.
  The build ends in a Present of its own, which the core takes for a frame: at 90 Hz it gets its own `xrWaitFrame`, the game drops from 90 to 45 ticks/s, and the camera's view is submitted to the headset as a mono frame.
  A real version needs that Present swallowed whole (a new core seam that returns before the game's Present, the XR frame, the HUD capture roll and the classifiers).
  It also needs the third build's draws kept from the HUD redirect, the live FOV watch (the lens is narrower), DLSS/AFW history, the hands' draw hooks and the shadow sharing (which reads "second build" as "same view").
  AFW, the other stereo method, has one build per tick and would need its own pass.
  The build renders at the eye's size: there is no small target without a viewport resize, which is far too costly per frame.
  Every Nth frame lowers the average cost, not the peak: that one tick still carries a whole extra view.
- **Corners on world quads.** `HudElementQuad.cornerFrac` (core, additive) clears a quad's corners to transparent in
  the HUD swapchain image, one-pixel rows. The in-world menus and the grading card take F10's flat-screen corner
  rounding. Tutorials and messages (`PanelKind::Other`) can ride the HUD like the pause menu, map and machines
  (F10 HUD > Menus > Tutorials and messages).
- **One picture for both eyes (2026-12-16 h).** Each eye sampling its own copy showed the masked hands differently
  per eye (seen as see-through hands in the headset). The picture is now drawn into the mod's own 768x768 texture
  (R11G11B10, so the tone map still applies) from one eye only: the first eye pass in an even `present_count`
  interval (one present per eye: always the same eye). It is drawn at each of that eye's hands light-pass draws, as
  the second hands' draw is culled whole by the eye test, and both eyes' screens sample it like a real display.
- **The foreground over world screens (2026-12-16 i).** The eye's foreground base pass is the first draws after the
  eye's depth + stencil clear with viewport depth 0..0.01 (the hands, a weapon, the camera drawn with them); the
  first draw with MaxDepth > 0.5 on the same depth surface is past it, and the depth copied there is the foreground
  mask. While a menu or the grading card is a screen in the world, core copies each captured eye image into its
  own foreground swapchain pair and the adapter writes the mask into that copy's alpha (`set_eye_alpha_writer`);
  the plan's `foregroundOver` adds a second projection layer with those copies, alpha-blended, after the screen's
  quad. **Trap (headset, 2026-12-16):** the first build wrote the mask into the eye images themselves; VDXR
  blended the first projection layer by that alpha despite no blend flag, and the world went black behind the
  menu. The eye images' alpha is never touched now. The simulator's compositor now honours a projection
  layer's blend flags as it did a quad's.
  **Not on SteamVR (headset, 2026-12-26):** SteamVR draws a quad over every projection layer, so the layer covers
  nothing there, and the hands and weapon doubled in it while the head turned. Core leaves it out on that runtime.
  **The screen goes into the eye images there instead (2026-12-28, accepted on the Steam Frame in Stereo and AFW):** core keeps the
  last submitted menu and its button, draws them into each eye image as that eye sees them (`eye_quad.h`), and draws the
  hands back over them through the mask.
  The menu then leaves the layer list; the pointer's dots stay quads over it.
  Its picture is one frame older than the world around it, and a dot shows over a hand that should cover it.
  While the main menu's 3D sign stands behind the menu, the menu stays a layer: the sign is quads, and they would cover it.
  **Trap (headset, 2026-12-28):** a quad per eye for the hands, visible to that eye only, did not work.
  Final images of the headset had ragged parts of a second quest arrow and of the weapon's outline, changing from frame to
  frame, at the offset where the other eye's quad would show.
  The two quads lay in one plane; the simulator showed nothing of it.
  **Under AFW (2026-12-27):** the held eye's image is rebuilt, so its foreground copy from the last capture is a
  frame older and doubles the hands.
  The rebuild therefore writes a second image while the layer is wanted: the same picture with the hands mask in
  its alpha (`WarpGpu::hands`), which core copies for that eye.
  Without that image the layer is left out.

  back. `vrcam on|off|status|probe|body|turn|screen|size|scale|fov|mesh` tunes it live.

