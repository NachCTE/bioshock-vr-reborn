# Engine notes - reverse-engineering knowledge base

Single source of truth for everything we know about BioshockHD.exe internals. Every signature,
offset, and hook point used in code is documented in these notes **with its derivation method**, so it can
be re-derived after a game patch. Never paste decompiled UnrealScript or game code here -
summaries and struct layouts only.

Game build reference: `BioshockHD.exe` **"Legacy Edition" hotfix**, 26,464,024 bytes, PE timestamp
0x6B1C5B22, SizeOfImage 0x01B94000 (Steam buildid 27327739, depot 409711 manifest
4772977936328587249, Version.ini ChangeNumber 29852, shipped 2026-12-11 evening). It replaced the first
Legacy build (26,464,032 bytes, 0x6B186A75, buildid 27242374, manifest 3462052501577891138) the same day.
Only the exe and Version.ini changed (the script packages did not); all 66 RVAs of the port table, ported
again from the 2022 exe, came out at exactly the Legacy values (render-device vtable slot 61 still
0x74EB50). Update this line when Steam ships a new build.
Every section except the Legacy Edition port was derived on the 2022-04-13 build (21,214,720 bytes,
0x6256F776, buildid 8552765, depot manifest 2054297745673814910): **RVAs quoted in the
older sections are 2022 RVAs** - translate them through the port table in `engine/build-and-port.md`.

## Topic files

The notes are split by topic under [`engine/`](engine/); each section moved there as it was written.
A new finding goes into its topic file, in the section it belongs to; never at the end of this index.
Every address in `src/game/bioshock1r/patterns.cpp/.h` is documented with its derivation; the port table and the signature table are in [`engine/build-and-port.md`](engine/build-and-port.md).
A code comment that names a section (`ENGINE_NOTES "..."`) is found with `grep -rn "<name>" docs/bioshock1/engine/`.

### [Build, port and crash triage](engine/build-and-port.md)

- Legacy Edition port (2026-12-11)
- Process / module layout
- Signature / symbol table
- Known structures & conventions
- Hook points (planned / active)
- Config / ini facts
- Session 23 - crash-report forensics, build identification, thumbrest hardware
- Session 27 - the object scanner was the freeze, and probably the crash
- 2026-12-11 (evening) - the Legacy hotfix build, and the viewport fields the port missed
- 2026-12-13 - the viewport Exec takes the FExec subobject (viewport+0x44)

### [Rendering, lenses and the runtime](engine/rendering-and-lenses.md)

- OpenXR runtime facts (this machine)
- D3D11 frame map (DR-3 - in-tree frame inspector; RenderDoc fallback unused)
- Foreground scene FOV (session 13, 2026-07-26 - the camera-coupled rig term)
- Desktop present / mirror + hand attribution (M8 session 18, 2026-07-27)
- Session 28: two lenses, and the one the watch was reading
- Session 30 part 3: the classifier hardening's own fallout, and three wrong diagnoses
- 2026-10-10 - the scene depth and the cameras, for DLSS and the alternate frame warp
- Session 90 (2026-10-09) - every draw's cb0 carries its eye; the fg pull is zero on the palette route
- 2026-10-11 - the live resolution change: the engine resizes itself on WM_SIZE
- 2026-10-22 - The room around the flat screen
- 2026-10-23 - The map by name, one room per level, the capture sweep
- 2026-10-23 - Virtual Desktop has no cube layer: the room as a projection layer
- 2026-12-12 - The flat screen over the room: solid, rounded
- 2026-12-13 - The start-up windows in the headset
- 2026-12-13 - The game window on the desktop
- 2026-12-13 - The start-up logos in the headset
- 2026-12-13 - The effects held in front of the camera: water, injection, flashbacks
- 2026-12-13 - Streaming 4096 textures
- 2026-12-13 - The main menu over the live lighthouse
- 2026-12-28 - Level-load peaks with and without the VR menu

### [Camera and view](engine/camera-and-view.md)

- Body facing / control rotation (M7.5 session 17, 2026-07-27)
- Session 65 (2026-08-23) - the world FOV is overridden BELOW CalcView
- Session 65 (2026-08-23) - the turn jitter, and the wall that looks like a pause menu

### [Input](engine/input.md)

- Gamepad architecture (M5 session 9, 2026-07-25)
- Session 31: what a synthetic trigger actually does, measured
- The d-pad must be HELD, not pulsed - and that is what gates the MAP
- 2026-12-11/12 - How the game shows pad buttons, and the mod's own icons
- 2026-12-14 - The menus' mouse

### [Aim and fire](engine/aim-and-fire.md)

- Fire flow / aim (M6 session 10, 2026-07-25)
- Reticle + the engine SET seam (M8 session 18 part 2, 2026-07-27)
- Session 20 - the two trim algebras: measured divergence baseline (synccheck)
- Session 30: the wrench reaches NO aim seam, and the post-FX rule was leaking the HUD
- Session 30 part 2: THE WRENCH IS FIXED - the engine's own view pitch was frozen
- 2026-10-14 - The weapon's muzzle: a socket, and the engine call that places it

### [HUD and Flash](engine/hud-and-flash.md)

- Session 19 - the gameswf HUD pipeline, the pad layout, and hide-inactive constraints
- Session 29: the cinematic bars are a gameswf DRAW - session 22's reading retracted
- The Flash movie stack - WHICH interface screen is up, by name
- 2026-10-15 - The HUD's pieces: what the HUD movie draws, and where
- 2026-10-15 - The weapon and plasmid wheels: slots, stages, input
- 2026-12-12 - Enemy health arc mask, and the death sequence in the headset

### [Scripted events](engine/scripted-events.md)

- Session 22 - scripted-camera scenes: the descent's real mechanism (measured flat)
- Session 64 (2026-08-22) - scripted EVENTS: three offsets ported from BRVR, and what re-derives them
- Session 64 part 2 (2026-08-22) - the offsets confirmed, and PausePC.swf
- Session 64 part 3 (2026-08-23) - the bathysphere and Big Daddy runs, and two traps in the instrument

### [Hands and viewmodel](engine/hands-and-viewmodel.md)

- Viewmodel / AHands (M7 session 11, 2026-07-25)
- Skeleton / bone internals (M7-v2 session 12, 2026-07-26)
- Session 67 - the viewmodel drive ARCHITECTURE, and the Hands state machine
- Session 71: the free hand retargets where the held hand replays
- Session 70: BRVR's viewmodel chain, traced end to end
- Session 61 (2026-08-14) - viewmodel scale SOLVED: the untested cell + the weapon's own skeleton
- Session 63 (2026-08-22) - the rigid-holdable DrawScale lane, and what it inherits
- Session 82 (2026-10-08) - BS1's skeleton evaluator, for a post-evaluation hand drive
- Session 87 (2026-10-08/09) - BS1 skins on the CPU: the skin palette, and the weapon's draw transform
- Session 88 (2026-10-09) - the hands' LOD and vertex layout, the Hands state in mode 4
- Session 91 (2026-10-10) - what the engine attaches to the hands, and the two levers that move it

### [Arm IK](engine/arm-ik.md)

- Session 71 (2026-08-30) - THE OFF-HAND SWIVEL: the rig actor's DrawScale multiplies bone translations
- Session 72 (2026-08-30) - THE OFF HAND'S ARM: eight couplings, and the shape they share
- Session 73 (2026-08-30) - MAKING THE FREE ARM ROTATE: frames, gradients, and the hinge
- Sessions 75-76 (2026-08-31 / 09-01) - THE FOREARM'S TWIST: a rest pose, and a second joint
- Session 77 (2026-09-01) - THE HELD ARM WAS SOLVED THROUGH THE WRONG ACTOR
- Session 81 (2026-10-08) - the arm on the Dishonored solver, and what the rig weights say
- 2026-10-21 - THE STRETCHED ARM, found: the arm solve's reference wrist (the 10:26 recording)

### [Held guns and reloads](engine/held-guns-and-reloads.md)

- 2026-10-20 - A hand the clip puts on the gun is on the AUTHORED gun
- 2026-10-20 - A rigid holdable's centre, from its render bounds
- 2026-10-20 - A physics prop made at runtime (the dropped magazine)
- 2026-10-20 - The first-person weapons, and how the reload clips hold their parts
- 2026-10-20 - The held weapon's bone reads land before or after the size write
- 2026-10-20 - The reload clip shows and hides the magazine itself
- 2026-10-20 - Half-Life 2 VR's shotgun pump (prior art, concepts only)
- 2026-10-20 - A carried part goes back to the clip through the gun's ratio, not the hand's
- 2026-10-20 - Half-Life: Alyx's throw (prior art, concepts only)
- 2026-10-20 - Set, don't play, from a carry hold onto an insert; the shotgun's Fire clip after its recoil
- 2026-10-20 - Correction: the reload renders had the gun at a wrong angle
- 2026-10-20 - The shotgun when it empties, and its last pump
- 2026-10-20 - From the 21:07 run's recording: the grab lost after each pump; the grip pose
- 2026-10-20 - A designed grip for a carried part (the pistol's cylinder)
- 2026-10-20 - A spare magazine in the hand, and catching a thrown one (the Tommy Gun)
- 2026-10-20 - The cock poses, frame by frame (the 21:11 recording)
- 2026-10-20 - The palette skins the game's bones, not the drive's: per-bone fixes
- 2026-10-20 - The shotgun's clip motion, the spare's Havok body, a caught drum
- 2026-10-20 - The 23:21 run: the barrel axis, the kept free hand, the mirrored grip
- 2026-10-21 - The 00:17 run: the kept hand's first frame, the pouch's reach, the shell's hold
- 2026-10-21 - The 00:43 run: the hand-back's own "at the gun" carry, the spare's draw layer
- 2026-10-21 - The 09:30 run: the front hand slides in a reload, the start clip, the spare as a driven body
- 2026-10-21 - The 10:07 run: the approach to the free hand in a reload, re-evaluated
- 2026-10-21 - The shotgun's hold: only the grip lets go; a fresh grab settles before it pumps
- 2026-10-21 - The shotgun cocked only by hand; the empty gun's idle
- 2026-10-21 - Gun geometry as constants: the fore-grip, the grip pose, the mirror axis and plane, the seat
- 2026-10-21 - The gun's state as one record; the dry click as one rule
- 2026-10-21 - The grip arbiter on the owner table; the reload's reach is a distance in every stage
- 2026-10-21 - Ending a reload early through the hands' own interrupt (UNVERIFIED)
- 2026-10-21 - The hand pose engine: one decision for the free hand, blended sources
- 2026-10-21 - The suppression record: what the game may not do, per gun
- 2026-10-21 - One pump, its stroke along the barrel
- 2026-10-21/22 - The six steps on the simulator: what held, what the run found
- 2026-10-22 - The pump by need, the hand on the slide, the ionic buck's takes (the 09:31 headset run)
- 2026-10-22 - The 10:14 run: what the first cut of the above got wrong, and the electric buck's two responses
- 2026-10-22 - The 10:31 run: the pistol's dry reload, the forward stroke's shell cue, the loop clip let go
- 2026-10-22 - The crossbow has no muzzle socket: the round's seat is its barrel origin
- 2026-10-22 - The chemical thrower's spray is an emitter on the muzzle socket: aimed along the ray
- 2026-10-22 (evening) - The 18:3x run: the crossbow's mirror, the spray loop, the launcher's hands
- 2026-10-22 (late) - The crossbow's mirrored hand, the spray one-handed, the launcher's first program
- 2026-10-22 (night) - The spray is the socket, the launcher's box, the mirrored wrist reverted
- 2026-10-22 (late night) - The 21:14 run: the crossbow's one-spot grip, the launcher's box, the spray's ray; the crossbow's program
- 2026-10-22 (late night) - The 21:5x run: the lever between shots as its own program, the hand on it, the box's fall, the thrower's origin
- 2026-10-23 - The 07:25 run: the thrower's one-shot aim, the crossbow's lever never adopted, the room in stereo
- 2026-10-23 - The 07:58 run: the bolt refused in its own shot, X at the bolt box, what the recording held
- 2026-10-23 - The 21:20 run: the lever's grab and fist, the seams, a sweep at launch, the right hand
- 2026-10-23 - The 23:26 run, read from the animation snapshots: the lever held in the clip's open hand
- 2026-10-23 late - The lever's handle read from the lane, not GetBoneCoords; the room at 1024
- 2026-10-24 - The lever's handle by the weapon actor, the shotgun's fist on it; rooms compressed
- 2026-10-24 - The lever's bar is its middle, not its end; the crossbow's left-hand support mirrors
- 2026-10-24 later - The weapon actor's frame IS the drawn hands' frame; the lever handle used as read
- 2026-10-24 afternoon - The crossbow's crossbar measured in Blender; the left-handed replay's gun
- 2026-10-24 later afternoon - The approved crossbow holds in the game; what the left-handed hold really does
- 2026-10-24 evening - The 15:22 run: the stuck lever, X on the crossbow, the box in the clip's grip, the launcher's arms
- 2026-10-24 late - The left-handed two-handed bug is the aim's ROLL, not the support hand
- 2026-10-24 night - "The left hand two hand" is the RIGHT-handed hold's support hand; the box's carry; the launcher
- 2026-10-24 late night - Each hand keeps its own trim; the left-held gun was 24 degrees off the real hand
- 2026-10-24, late night - The flamethrower's centre plane is its tank's, not its bones' median
- 2026-10-25 - The left-held flamethrower cannot be held as a solid; it is drawn reflected
- 2026-12-14 - The chemical thrower's support hand holds its wrench
- 2026-12-15 - The research camera in the hand
- 2026-12-16 - The research camera drawn by the mod, from the game's files

### [Plasmids](engine/plasmids.md)

- 2026-10-25 (night) - Dual-wielded plasmids: the cast run once per hand; the reticle on the surface
- 2026-10-25 (night, later) - Two independent plasmids: a second Hands actor (from the script corpus)
- 2026-10-25 (night, simulator) - The two plasmids measured: one EVE cost per cast, only the casting hand moves
- 2026-10-25 (early morning, simulator) - Telekinesis per hand, and a different plasmid in each hand
- 2026-10-25 (midday) - The Electro Bolt's start and beams, the right hand with dual plasmids, the arms left behind
- 2026-10-25 (night) - Each hand its own plasmid object; the second hands made robust
- 2026-12-11 (simulator) - A gun and a plasmid at once: the second hands beside Weapon-mode hands

### [World interaction](engine/world-interaction.md)

- 2026-12-14 - Hands in the world: true depth, line checks, Havok pushes
- 2026-12-14 - Pickup size: which actors, which size, what saves keep
- 2026-12-15 - The whole gun against walls
- 2026-12-27 - The thing to use follows the eyes
- 2026-12-27 - The use prompt beside the thing it names

### [Sound](engine/sound.md)

- 2026-10-21 - Effect events: AActor::TriggerEffectEvent, and the gun sound engine
- 2026-10-21 - The guns' sounds are whole actions; parts of them through FMOD
- 2026-10-21 - The sound table: an action, a part of the game's own sound

### [UnrealScript and script calls by name](engine/unrealscript.md)

- Native function table (M6 session 10, 2026-07-25)
- UnrealScript findings
- 2026-10-20 - Script functions by name, and the reload clip held by the hands
- 2026-10-20 - Script properties by name
- 2026-12-15 - God mode and frozen AI for the VRTest kit
