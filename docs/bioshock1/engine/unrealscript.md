# BS1 engine notes - UnrealScript and script calls by name

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Native function table (M6 session 10, 2026-07-25)

**The engine ships its own symbol table for every name-based native, and it is
trivially readable.** Each `native` UnrealScript function implemented in C++ is
registered through a 12-byte `.data` entry `{ const TCHAR* name; Native impl;
0 }`, where the name is the wide string **`"int<Class>exec<Function>"`** in
`.rdata` (e.g. `intAWeaponexecApplyAimError`) and the impl pointer is written by
static initialization (`C7 05 <entry+4> <imm32>`). 1822 such entries exist.

- **Runtime resolution** (shipped, `pattern_scan::find_native_function`): find
  the name string, find the dword that references it, read the next dword. No
  hardcoded address, no prologue scan, and it reads the same way on a patched
  build. Verified live: all five session-10 lookups resolved on the first try
  at their documented RVAs.
- **Offline enumeration** (scratchpad `natives.py` / `nativemap.py`): dumping
  the whole table gives a per-class native inventory - this is how the aim seam
  was found in minutes instead of by fire-path guesswork, and it is the fastest
  first stop for any future engine question (M7 hands: `AHands` has
  `CanExecuteAction`, `SetCurrentTransitionSequence`,
  `InterruptAnimNotifiesForAnimation`).
- **Caveat that cost time**: the linker pools wide strings by SUFFIX, so
  `AimError` is literally the tail of `ApplyAimError`. A substring match proves
  nothing; require the null terminator at the expected end (the shipped scan
  does).
- **`exec` thunks are NOT the seam.** They are the script->C++ entry only:
  `execFoo(FFrame& Stack, void* Result)` parses params off the bytecode and
  then calls the real C++ method (virtual or direct). Native callers skip them
  entirely - hooking all four aim thunks caught ZERO calls across a live
  session of shooting. Hook implementations, not thunks.
- FFrame layout used by the probe: `+4` Node (calling UStruct), `+8` Object,
  `+0xC` Code.

## UnrealScript findings

_(Summaries only - never paste decompiled code. Tooling: UE Explorer/UELib on
`Build\Final\BakedScripts\pc\*.u`, workspace in `tools/uscript/` (gitignored).)_

**Headless decompiling works and is fast** (session 10): the UE Explorer
portable build ships `Eliot.UELib.dll`, which UELib exposes to PowerShell -
`tools/uscript/dump.ps1` loads a package in <1 s and lists classes, functions
and states or decompiles one by name. Package: version 142 / licensee 56, build
"BioShock" (UELib auto-detects it). Two build quirks worth knowing: name-table
entries are UTF-16 with a POSITIVE char count and 8-byte flags, and UFunction
deserialization fails for ~40% of objects on this licensee build (the ones that
load are plenty - class/state bodies decompiled fine).

Findings so far: the attack/ability hierarchy and the trigger -> Firing state ->
anim-notify -> UseAbility -> InitiateDamage chain above; `Weapon.Firing` state
body is just animations plus `GotoState('None')`; `AttackAbility.UseAbility` is
two lines (`Damager = Instigator; InitiateDamage('None')`).

**Input bindings that matter for automated tests** (`User.ini`, session 10):
`XENON_RT = SwitchAndFireWeapon`, `XENON_LT = SwitchAndFireAbility` - the FIRST
trigger pull only switches hands ("SwitchToWeapons"/"SwitchToPlasmids"), the
second one fires. A single synthetic pull therefore looks like it did nothing.
`LeftMouse = Fire` (active hand), `RightMouse = SwitchWeaponsOrPlasmids`.

## 2026-10-20 - Script functions by name, and the reload clip held by the hands

**FindFunction (RVA 0x6F5F70).** `UObject::FindFunction(FName /*8 bytes, by value*/, UBOOL global)`,
`ret 0xC`. BS1 strips the "Failed to find function" text (`tools\ida\mr1`: no string, ASCII or
UTF-16), so it was found by BS2's shape (`tools\ida\mr2`): the `ret 0xC` callee followed within a few
instructions by `call [reg+0xC]` (ProcessEvent, vtable slot 3) at 70 sites (the 205-site top hit is the
allocator, a false positive). Its body returns null unless two script-ready globals are set and
null for a name the class lacks - it never asserts. With ProcessEvent (the outer body at the anchor
RVA 0x375140) and GNames, `script_call.cpp` runs any script function on any object: a parameter block
in declaration order, 4-byte slots, UBOOL 4 bytes, FName 8, the return value last. UE2's ProcessEvent
does not destroy the caller's parameters, so a caller-owned FString is safe to pass to a function that
only reads it (`ShockPlayer.GiveItem(Amount, "ShockGame.Pistol_ArmorPiercing")` - the `vrreload give`
test aid).

**Actor's animation API works through it.** `IsAnimationHandleValid`, `GetAnimationName`,
`GetAnimationCurrentTime`, `SetAnimationCurrentTime`, `PauseAnimation`, `ResumeAnimation`,
`GetAnimationLength`, `SetAnimationPlaybackRate` (Actor.uc; the corpus shows their bodies as @NULL, but
they run). Verified on the simulator: a held reload clip stays at the exact time set (0.450 s for 2 s),
the game waits in `WeaponReloading`, and on resume it completes and refills (39-23 -> 40-22).

**The reload waits on two handles** (`Weapon.FinishAnimations`): `weapon+0x5F4` (Weapon.AnimationHandle,
the weapon's own clip) and `weapon+0x8F0` (the Hands actor's clip). Found by `vrreload probe`, which
offers every int slot of the weapon to IsAnimationHandleValid on the weapon, its holder and the Hands
actor during a reload: only these two were live, both named reload clips at the same time of the same
length. `HolderAnimationHandle` was never live (no holder clip in this view). The refill happens when
the clip ends (PlayerWeapon: `FillWeaponClipWithAvailableAmmunition`), so a held clip holds the ammo.

**The clips, measured with `vrbones reloadrec`** (weapon bones against their rest; the off hand's palm
in the grip's frame; clip-local seconds):

| Weapon | Clip (weapon / hands) | What the off hand does, clip seconds |
|---|---|---|
| Tommy Gun | `Reload` / `ReloadTommyGun`, 3.33 s | bolt locks back 0.09; drum (`TG_AmmoClip`) pulled 63 units down 0.27-0.57; a new drum up and in 0.93-1.22; bolt (`TG_Bolt`) pulled 17.4 back 2.06-2.24, runs home 2.43-2.80 |
| Pistol (fast reload) | `FastReload` / `FastReloadPistol`, 1.80 s | top-break: barrel and cylinder (`Barrel`, `DrumParent`, `drum`) fold 105 deg on the hinge 0.19-0.38 (`over`, the latch, turns first); cylinder out sideways 0.47-0.66; a new one in 0.76-0.93; flicked shut 1.40-1.55 with no hand on it |
| Shotgun | `SingleFrame` (start), `Reload_Loop` / `ReloadShotgun_LOOP` 0.49 s per shell, `Reload` / `ReloadShotgun_End` 0.95 s | start: the hand drops to the pouch; each loop presses `SG_Shell` 20 units into the port with an 84-deg turn 0.03-0.27; end: `SG_Pump` 17.6 back 0.41-0.49 and forward 0.59-0.69 |

The shotgun is ShouldUseThreePartReloading: the game plays a loop per missing shell and the end only
when full; firing during a loop interrupts the reload (the shells already in stay). An empty gun's
automatic reload and the reload button both reach the same reload; the bound `XENON_X` is the button.
The parts are model space (the root at 0 for the pistol and the Tommy Gun; the shotgun's root
`SG_Body` is not at the grip), and the visible magazine is the weapon's `AmmoModel`, attached to a
socket on that part - moving the part moves it.

## 2026-10-20 - Script properties by name

`UObject::FindFunction` (tools\ida\rf1) does not walk a class's fields: it looks the name up in a
256-bucket function hash on the class (+0xC8 + 4 x low byte of the name), chained by +0x48, names at
+0x28/+0x2C, and checks the function flags at Class (+0x30) +0x4C8. Properties come from the console's
GET/SET (RVA 0x6FAC20, "Unrecognized property %s", tools\ida\rf2/rf3): `FindField` at **RVA 0x1AE5A0**,
`__fastcall (UStruct* ecx, const TCHAR* edx) -> UProperty*`, walks UStruct::Children (+0x5C) by
UField::Next (+0x44), compares names case-insensitively, climbs the super chain through a virtual
(+0xFC), and returns only UProperty fields; SET hands its result's **+0x74** to GlobalSetProperty as
the value's byte offset. `script_call.cpp property_offset` calls it and trusts it only after it
reproduces two offsets derived independently (Actor Location 0x1D8, DrawScale 0x2AC); the log says
`[script] properties by name CHECKED` or REFUSED. Used by the cheats: `Weapon.UpgradeStats` (a travel
TArray of UpgradeableWeaponStat) and `UpgradeableWeaponStat.PointsAllocated` (int).

The upgrade path the cheats follow is the game's own New Game Plus spawn step (PlayerWeapon
PostBeginPlay): each upgrade stat's PointsAllocated set to 1, and the first stat's attachment shown by
`GiveAltFireMod`, the second's by `GiveStrictlySuperiorMod`. `ShockPlayer.AddWeaponStatUpgrade` is a
dead developer function here: it calls `Weapon.AddStatUpgrade`, whose body is empty in this build.
`ShockCheatManager.GiveAll` lists eight weapons (Wrench, Pistol, Shotgun, Crossbow, GrenadeLauncher,
MachineGun, ChemicalThrower, ResearchCamera) and every ammunition class; the cheat manager itself needs
cheats enabled, so the mod calls the same ShockPlayer/ShockPawn functions on the pawn directly.

## 2026-12-15 - God mode and frozen AI for the VRTest kit

The developer-only VRTest kit (`vrtest_kit.cpp`, `BVR_DEVTOOLS`) sets god mode through a script property and
freezes the AI through the creatures' own native functions, both by name. The one engine number it adds is the
offset of a jump inside ProcessEvent, below:

- **God mode is `Controller.bGodMode`.** `CheatManager.God` toggles it on the player controller, and the scripting
  action `ActionSetPlayerInvincibility` sets the same flag on `Level.GetLocalPlayerController()`, so the game's own
  damage path honours it. The kit reaches the controller through the player pawn's `Controller` property.
- **The frozen AI is `ShockAI.DisableAI()` / `EnableAI()`**, two native functions on the creature class (corpus:
  declared native in `ShockAI.uc`, no script caller). Their bodies, found through the native table (the wide string
  `intAShockAIexecDisableAI` sits in the name table; the table's function slot is filled by a static initializer,
  `mov [slot], <fn>`): DisableAI (RVA `0x2DA350`) sets a state byte in the creature to 0 and pauses its skeleton
  instance; EnableAI (RVA `0x2DA300`) sets the byte to 4, runs one more internal step and resumes the skeleton.
  The kit calls both by name through ProcessEvent on every level actor; actors without the function refuse the
  call, so no class test is needed. Checked in the simulator on VRTest: the splicer stands still over 20 s
  (identical captures but for the player's own gun idle), the pistol, shotgun and machine gun come into the hand,
  and after `EnableAI` the splicer walks up and attacks.
- **`LevelInfo.bPlayersOnly` does not do for this.** `CheatManager.PlayersOnly` toggles it, and it does stop the
  AI, but it also stops the player's hands: a weapon change stays at "asked", and the hands' state machine stays in
  its plasmid-equip animation until the flag clears. Setting `Actor.bAlwaysTick` (a native property; the corpus
  sets it only in sound classes' defaults) on the hands and on every actor the player owns or instigates did not
  free them. `ShockCheatManager` also has `DisableVision` (AI stop seeing the player) and `MakeAIsGod`, but neither
  stops an AI that already moves.
- **A map can hold its creatures back: `SpawningManager.bDontSpawnAIs`.** The level's spawning manager runs
  `SpawnInitialAIs` once from `Initialize`. Its native body (RVA `0x341F70`, found through the native table as
  above) spawns from the aggressor, protector, camera, turret and bot spawner lists only while neither
  `bInitialAIsSpawned` nor `bDontSpawnAIs` is set, then sets `bInitialAIsSpawned`. So a map baked with
  `bDontSpawnAIs` starts empty, and clearing the flag and calling `SpawnInitialAIs` later brings the creatures in
  once (`vrtest spawn`). VRTest is baked that way (`demo-map-build.ps1`). The simulator confirmed it: the property
  lookup puts `bDontSpawnAIs` at `+0x8C` mask 1, as the native reads it, and the splicer appears at its spawner.
- **A script call on a plain object needs the inner ProcessEvent.** The ProcessEvent the mod calls by name
  (`kNativeConstantAnchorRva`) is the actor's outer: it reads `[this+0xF8]` (`AActor::Level`) and returns at once
  unless that level has begun play. On a SpawningManager, a UObject, that field is not a level, so the call
  returned without running (the simulator showed `bInitialAIsSpawned` still clear after it). The outer ends
  `pop ebp; jmp rel32` at `+0x28` into the base ProcessEvent. `script::call` now dispatches through the object's
  own vtable slot (`kProcessEventVtableSlot`, the menu-scene note above), which reaches the actor override on an
  actor and the base on a plain object, so the kit calls `SpawnInitialAIs` with plain `script::call` (2026-12-16,
  replacing a separate `call_object` that decoded the jump).
- **What looked like a stalled load was the flat view in a small level.** Without a creature moving, VRTest's
  view stayed on the flat screen quad and the kit never ran; the same happened when either freeze started on the
  level's first frame. The fix that keeps stereo in a level with few draws (`hud_capture`) ended it with no
  creature in the level; the first-frame freezes were not tried again, as the held-back splicer makes them
  unnecessary. The kit also
  ticks from the camera path now, not from the hands' bones, which run only while the hands are drawn. Without
  the held-back splicer, the creatures that spawn with the level meet the player before the kit runs, and where
  both stand differs from run to run.
- **The cheat function itself is not called**: the cheat manager exists only with cheats enabled, and `God`
  refuses in the censored build. `bGodMode` is a packed bool, set with `script::set_bool` (`script_call.h`).
- The weapons and plasmids are the F10 cheats' (`cheats.cpp`), given straight to the pawn the hands actor names
  (`PawnOwner`): on `VRTest` the player starts with no weapon in hand, which the menu's request waits for.
