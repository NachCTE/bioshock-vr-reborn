# BS1 engine notes - Input

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Gamepad architecture (M5 session 9, 2026-07-25)

All derivations: XINPUT1_3 import-thunk walk of the disk image (capstone
scratchpad scripts), RTTI on the vtables, and live pokes/hexdumps through the
seam. RVAs against the preferred base 0x10900000 (subtract it from the static
VAs in the disasm; ASLR rebases at runtime).

**The remaster reads the pad in exactly one place**:
`UWindowsViewport::UpdateInput` (RVA **0x853D20**, vtable slot 70 = byte
offset +0x118 of the UWindowsViewport vtable RVA 0xE4E448, thiscall
`(BOOL reset, FLOAT dt)` / `ret 8`). Its body: WM mouse-capture block
(skipped when [vp+0x214]==0), DI keyboard block (self-skips when the global
DI keyboard device [RVA 0x1380DEC] is null or its viewport flag is off),
then the PAD BLOCK - `XInputGetState(0)` EVERY call (branch A processes
state while the connected global is set and re-stamps it on failure; branch
B at +0x854D01 is the reconnect probe that sets the global on success).
There is provably no path through the function that skips the pad block
(full branch-target scan of 0x853D20..0x8541C9).

**Nothing calls UpdateInput in windowed mode while UseController is off.** Once `SetUseController(TRUE)` has
run, the engine calls it itself in every gameplay tick (2026-12-27, measured by counting the GetState calls with our
own call removed). Without it, the game probes GetState ~6x during client init (site RVA 0x8507BB refines `client+0xDC` after the
constructor defaults it to 1) and never again - no WM_DEVICECHANGE handling,
no re-probe interval (verified live over minutes, all flags forced). The
`[WinDrv.WindowsClient] UseJoystick/UseController` ini keys are dead (set
True, `client+0xDC` still boots 0). The pad path is fullscreen-era code the
remaster left orphaned for windowed - hence "no controller support in
windowed" behavior on stock installs.

**Key objects/globals** (constants in patterns.h):
- `[RVA 0x1375368]` -> UGameEngine; `+0x4C` -> UWindowsClient (vtable RVA
  0xE4DBE0, RTTI-confirmed). `client+0x44/+0x4C` = TArray<UViewport*>;
  first element is the live UWindowsViewport (vtable RVA 0xE4E448).
- `client+0xDC` = UseController (BOOL). Client vtable slot 70 (+0x118) =
  `SetUseController(BOOL)` (RVA 0x8509B0): writes +0xDC, updates the
  UI-prompt global byte [VA 0x11C80D50], SaveConfig, notifies gameswf
  (menu prompts flip to Xbox icons). Slot 71 = ToggleUseController; the
  UWindowsClient::Exec handler at RVA 0x850DE0 exposes it as the console
  command **"ToggleUseController"** (wide string RVA 0xE4DABC).
- `[RVA 0x11B7A10]` = pad-connected global, written only by UpdateInput's
  pad block; game code gates pad UI/behavior on `client+0xDC && global`.

**The Steam overlay eats XInput**: gameoverlayrenderer.dll code-hooks the
export thunk of whatever xinput1_3.dll is loaded - our PROXY included (live:
proxy export +0x2E5F starts with an E9 jmp into the overlay). Calls through
the game's IAT then die inside Steam Input (returns DEVICE_NOT_CONNECTED
with no physical pad) WITHOUT ever running the proxy body or its post-hook.
The proxy post-hook therefore only sees pre-overlay boot calls. Fix shipped:
the bridge re-points the game's IAT slot for XINPUT1_3 ordinal 2 (slot RVA
**0xBCF8E0**; ordinal 3/SetState is 0xBCF8DC, untouched until M7 haptics) at
its own wrapper - previous target kept as passthrough so Steam-served real
pads still work, composed synthetic state injected on the return path.
xinput1_4.dll in-process is the overlay's own load (absent at our init).

**How M5 makes the pad work** (input_drive.cpp): on `vrinput on` the adapter
calls `SetUseController(TRUE)` through the engine's own setter and then
drives `viewport->UpdateInput(0, dt)` from the CalcView detour (game thread,
SEH-guarded, self-throttled) once the engine has not polled the pad for 0.1 s.
Driving it in every present (until 2026-12-27) added a second read:
in the frames where CalcView ran before the player's input was used, about seven
a second, both were added up and the turn went 2.4 times too far. UpdateInput's own pad
block then consumes the bridge-composed GetState: full menu navigation +
gameplay look/move from synthetic state, flat-verified 2026-07-25 (menu
highlight moved on dpad, CONTINUE activated by A, RS yawed the live camera,
passthrough byte-identical with vrinput off). Boot probes are covered by a
persisted marker (`%LOCALAPPDATA%\BioshockVR\vrinput.on`) read at DLL attach
so the client-init probe already sees a connected pad.

**The turn rate** (2026-12-27). The game's GamepadPlayerInput squares the stick beyond the 0.225 dead zone and
multiplies it by `YawMaxVel` (100 deg/s, before sensitivity and FOV). Past 0.94 of the stick it goes over to
`YawFinalVel` (250 deg/s) after 0.1 s and within 0.2 s.
A turn speed above 1.0 pushed the stick past 0.94 at part tilt: at 1.4x the measured turn went from 83 to 208 deg/s
between 0.70 and 0.72 of tilt.
So above 1.0 the stick stops at full tilt, `core/input/turn_curve.h` turns the rest into a gain, and
`input_drive::apply_turn_gain` writes `YawMaxVel` = `YawFinalVel` = the game's `YawMaxVel` x gain.
Both are config properties and the game saves its class defaults, so only the live PlayerInput object is written.
At 1.0 and below, and with snap turn, the game's own values stay.

## Session 31: what a synthetic trigger actually does, measured

Built for the wrench swing gesture (`core/input/swing.{h,cpp}`); all of it flat, no headset.

### 1. A 120 ms synthetic RT pulse FIRES the weapon - the "first pull only switches hands"
### caveat does not apply once the weapon hand is already active

Session 10 recorded `XENON_RT = SwitchAndFireWeapon`: the first trigger pull switches hands
("SwitchToWeapons") and only the second fires, and session 30's harness notes used
`vrinput test trig r 255 400` accordingly. Measured 2026-07-31 with the pistol equipped in
gameplay, hands already on weapons: **two consecutive `vrinput test trig r 255 120` commands
took the ammo counter 6 -> 4.** Two pulses, two shots, no swallowed first pull. So 120 ms is
enough to be seen by the game's per-tick edge detection (it sits between the 150 ms already
proven by the ammo flick and the START pulse), and the hand-switch caveat is about WHICH HAND
IS RAISED, not about the first pulse of a session.

### 2. The synthetic pad reaches the engine's own fire path, timed

Every `[swing] FIRE` line was followed **8-11 ms later** by `[aim] watch weapon ... rt=255` -
the mod's own fire-seam instrument seeing the engine run a real weapon fire. Five fires, five
matching seam events, no misses. That is the whole chain measured end to end: detector ->
pulse deadline -> `compose_synthetic` -> the game's XInput poll -> `UWindowsViewport::UpdateInput`
-> the engine's fire flow.

### 3. `vraim wkey sim <Class>` doubles as a gate-forcing seam for flat tests

Weapon switching still cannot be driven flat (session 30 part 1: all four D-pad directions
tried, the radial needs a human). But the swing gate reads the per-weapon PROFILE KEY, and
`vraim wkey sim Wrench` sets that key directly - so the gate can be forced open with a pistol
in hand and the pulse's effect observed on the ammo counter. `vraim wkey real` restores live
tracking. This makes every gate except "the wrench is really equipped" testable without a
human, and it is the reason the whole detector could be verified flat.

### 4. Harness trap, bitten again: a stale `command.txt` re-applies at boot

Documented since session 7, and it produced a false negative here. A `vrpreset save` left as
the last line of `command.txt` re-ran on the next launch - at the menu, before the preset load -
and overwrote the tuned ini with startup DEFAULTS. The persistence load path looked broken and
was not. **Clear `command.txt` before closing the game, not only before launching it**, whenever
the last command wrote a file.

## The d-pad must be HELD, not pulsed - and that is what gates the MAP

**Ported from BRVR 2026-08-22, after the modifier "did not work" in a headset.**

BRVR shipped a 120 ms pulse first and had to undo it. Its own note
(`BioshockVR/Input/InputHook.cpp`, its session 38):

> HELD, not pulsed. The first version emitted a 120ms pulse to avoid
> weapon-switch spam -- but weapons are on the RADIAL in this game, and the
> d-pad drives HUD functions. One of those is the hint button, and
> `ShockPlayerController` gates the MAP SCREEN behind `HintButtonHeld` with
> `HintHoldTime=0.5s`. A pulse made the map unreachable by construction.

This mod was in exactly that state until now: `kFlickPulseMs = 150`, so **the
map screen could not be opened at all** through the modifier, no matter how the
gesture was performed. Fixed by holding the bit for as long as the direction is
held (`PadMap::flickHold`).

**But holding is only safe on the direction that needs it, and the first cut of
this got that wrong.** It made hold-vs-pulse a per-GAME switch on the theory
that BS1's directions SELECT a slot. The pad audit above says otherwise with
better evidence - UP/DOWN **cycle** (`00 Buck -> Electric Buck -> Exploding
Buck`) - and a held cycle spins rather than settling. So the switch is
per-DIRECTION (`PadMap::flickHoldBits`): RIGHT (hints) is held, everything else
is pulsed, and Infinite holds nothing.

**THERE ARE TWO ROUTES TO THE MAP, and the one BRVR actually ships is the MENU
button, not the d-pad.** BRVR `InputHook.cpp`:
`if (s.menu) btn |= (mod ? XI_BACK : XI_START);` - the MODIFIER changes what the
menu button MEANS. Menu alone is START (pause); modifier + menu is BACK, which
is `ShowContextHelp` ("WHAT IS THIS?"), and holding it past `HintHoldTime` opens
the map. The same applies to the X+Y chord that stands in for the menu button on
setups where the runtime eats it.

This mod had BACK on the menu button's LONG PRESS instead, with no modifier
involved - which put context help behind the one input most likely not to reach
the game at all, and left the X+Y chord able to produce only START. Now
modifier-gated, with the long press kept as a fallback for `dpadModifier = 0`.

**The d-pad route, which is real but secondary: `flickRight` was 0.** BS1's map emitted only UP/DOWN/LEFT, on the belief that
three directions covered its three ammo types. But `DPAD_RIGHT = hints` - so
holding right emitted **nothing at all**, and no amount of hold could reach the
map. Both halves are needed: the bit has to be sent, and it has to be held.

Two smaller corrections landed with it, both BRVR's numbers: the select
threshold is **0.5** (was 0.65), and the direction is **dominant-axis only**
(`ay >= 0.5 && ay >= ax` -> up/down, else `ax >= 0.5 && ax > ay` -> left/right).
The previous first-match chain could resolve a deliberate "up" as "left"
whenever the cross axis also happened to be over threshold.

### What the modifier failure actually was

Worth recording because the config was never wrong. The log echoed
`d-pad modifier = rightrest` at startup and `RIGHT thumbrest touch reported by
the runtime` 100 s later, so both ends worked. What went wrong was **the
controllers repeatedly unbinding mid-session** - see STATUS. Before suspecting
the modifier again, check the census timestamps.

## 2026-12-11/12 - How the game shows pad buttons, and the mod's own icons

- **Every pad button glyph is an exported sprite in `sharedlibrary.swf`**: `Button_A`, `Button_B`, `Button_X`,
  `Button_Y`, `Button_LB`/`RB`/`LT`/`RT`, `Button_LS`/`RS` (with `_Click` and `_DNA` variants), `Button_Start`,
  `Button_Back`, `Button_DPad` and its four directions. Each sprite has one frame per platform: `WINDOWS`, `XBOX360`,
  `PS3`, `DURANGO`, `ORBIS`, `NX`. The PC shows `WINDOWS`, which shares its bitmap with `DURANGO`.
  - **The bitmaps** are 64 x 64 DXT5 in the movies' custom bitmap tag (code 512). The d-pad directions are
    128 x 128.
  - **They are shared:** `Button_LS` and `Button_LS_Click` use the same bitmap, and so do `RS` and `RS_Click`.
    `Button_LS` shows only a strip of it (rows 22 to 56 of 64) and `Button_RS` rows 22 to 64, so a whole icon put
    there is cut (2026-12-27). The `NX` frames have a full 32 x 32 shape and a bitmap for each of the four; the mod
    changes the character id in the `WINDOWS` frame's PlaceObject to that shape and puts the icon in its bitmap.
  - **They are everywhere:** the menus, the HUD and the reticle's use icon (the HUD movie draws it from
    `SetReticleInfo(<type>)`) all place these sprites. Prompts reach them too, through `<img src=Button_X>` tags
    in the training messages and tips, and through `SubstituteKeyMappingTags`.
- **The mod replaces the art, not the text** (`button_icons.cpp`). At adapter init it parses the file and finds each
  sprite's `WINDOWS` bitmap and its byte range. kernel32 `CreateFileW`, `ReadFile` and `CloseHandle` are hooked.
  - **How the game reads the file:** synchronously, in 1 KB to 4 KB chunks, so each read is patched in the game's
    buffer at its file offset.
  - **What goes in:** the mod's icon for the Touch control that sends that pad button (`button_glyphs.h`, encoded
    with `dxt_encode.h`).
  - **Result:** 13 glyphs replaced in the simulator, and accepted by the user in the headset on 2026-12-12.
  - **Limit:** the glyphs are read once, so a change of mapping shows from the next launch.
- **A text-tag rewrite does not work here.** The first cut rewrote `<img src=Button_X>` tags. It missed everything
  that is not text, and with the art replaced it would swap twice. It was removed.
- **The controls screen is `ControlsContainer.swf`** (2026-12-14, read with `tools\flash-decode.py` and FFDec).
  - **Its pieces:** bitmap 1 is the background, 2048 x 2048 DXT1, drawn 1:1 with the 1920 x 1080 stage in its
    top-left. Bitmap 4 is a 1024 x 1024 DXT5 photo of an Xbox pad. The labels are DefineEditText fields with variable
    names (`Fire`, `SwitchTo`, `UsePlasmid`, `Jump`, ...), plain text, and each has an RGBA colour: a black copy at
    alpha 0xCC, then the gold copy. The orange lines are two shapes, 7 and 9, in sprites 8 and 10.
  - **Everything is in sprite 55** (`Text`), placed at the root at (960, 540). Its frame 1 is the 16:9 layout. Frame
    2 is the 4:3 layout: it re-places the labels, and it squeezes the background (depth 1) to a 0.75 x scale.
    `SetRes` picks the frame from the resolution (`YRes / XRes == 0.75`).
  - **Under the mod the screen runs in frame 2.** The owner's screenshot shows the pad and the lines 1.336 times
    wider than the background, compared with the stage. The game renders square (3024 x 3024), but its menus come
    out 4:3. A full-screen picture in bitmap 1 is therefore shown at 3/4 of its width.
  - **The mod draws its own screen** (`button_icons.cpp` "the controls screen"). The owner's art
    (`assets/ui/controls/controls-screen.jpg`, RCDATA 311) is letterboxed into a 4:3 box. A line runs from each
    Touch control out to a label that says what the control does. The labels come from the live bindings
    (`pad_button_bit`, `dpad_modifier`, `jump_on_r3`, `left_handed`), and are written with GDI Bahnschrift at 4/3
    width. All of it is DXT1-encoded into bitmap 1, in about 0.9 s at init (Debug build).
  - **How the game's own layer is hidden, in place (same byte count):** the alpha byte of every DefineEditText colour
    is set to 0, except id 32, the exit prompt. The scale of the PlaceObject2 tags of sprites 8 and 10 in sprite 55
    is set to 0. Bitmap 4 is filled with zeros, which DXT5 reads as fully transparent.
  - **Not possible:** moving the label sprite off stage through its translate. Sprite 55 holds the background as
    well, and the labels' 14 to 15-bit translates reach only 400 to 800 px.
  - **Drawn on a thread after the hooks.** The screen takes about a second to draw. Drawn before the hooks went in, it
    made the glyphs miss the game's early read of `sharedlibrary.swf`, which happens about 0.3 s after install, and
    the game showed its Xbox glyphs. Now a read of `ControlsContainer.swf` waits for the drawing. The mod reads the
    movie itself through the original kernel32 functions: through the hook, that read would wait on itself.
  - **Check without the headset:** set `BVR_DUMP_CONTROLS=1` and launch. The mod writes the stage as
    `controls-screen.bmp` to the data folder. Squeeze it to 1440 x 1080 to see what the 4:3 menu shows.
- **Hacking with a hand-reloaded gun out** (2026-12-12). X is contextual for the game
  (`Hack | Reload | InjectBioAmmo`). `ShockPlayerController.Hack` acts when the controller's `CurrentHackFocus` (an
  `ICanBeHacked`) is set. The manual reload withheld every X on a gun it reloads, so nothing could be hacked except
  with the wrench, which has no manual reload. `manual_reload.cpp` now reads `PawnOwner.Controller.CurrentHackFocus`
  every tick, and while it is set X reaches the game.

## 2026-12-14 - The menus' mouse

`menu_pointer.cpp` points at the game's menus with a VR controller by feeding the game its own mouse. All of it was
derived in Ghidra and checked in the running game in the simulator.

- **The GUI controller** (the one `screens.cpp` resolves) holds the array of playing movies at `+0x158`, its count at
  `+0x15C`. The last one is the top movie.
- **`+0x432230`, `void __thiscall (UFlashMovie*, float dt, BOOL mouse)`** runs once a frame for the top movie. With
  `mouse` it passes `(x * scaleX, y * scaleY, button)` to the movie library's interface (`movie+0x114`, vtable `+0x50`),
  then advances it (vtable `+0x10`). The fields: `+0xF8` / `+0xFC` the position in frame pixels, `+0x100` / `+0x104` the
  scale to the movie's stage, `+0x108` bit 0 the left button.
- **Two things switch the mouse off while the pad is in use.** The engine passes `mouse` = 0 (it reads "the mouse is the
  active device" at `0x1686614`), and the byte `0x1867003` makes the interface's advance (`+0x7D7B20`) skip the mouse.
  The viewport's device switch (`+0x841EF0`, the state at viewport `+0xDC`) sets that byte at the first pad input, so a
  pointer that only passes `mouse` = 1 works in the main menu and is dead in the pause menu.
- **The device itself is left alone.** Switching it would fire the movies' `NotifyControllerChange` and turn every button
  prompt into a keyboard key. The mod clears the byte for the one step and puts it back.
- **The pad's movies have the mouse's buttons too** (`Maps.swf`, `hacking.swf`, `craftingStation.swf`, `PlasmiNow.swf`,
  `Bathysphere.swf`, ...): nearly the same count as in their `...PC.swf` twins.
- A row keeps its highlight while the pointer is between rows. That is the movies' own behaviour.
- **The piano notes** are the console command `PlayFrontEndSound 1`, which plays one of eight sounds at random with no position (`+0x7BF450`).
  In `PausePC.swf` a page sends it from its stick handler, `UIHighlightUpSpecialCode` / `UIHighlightDownSpecialCode`. A button the mouse comes onto calls only `SelectSlot`, so the main menu and the options are silent for a mouse in the stock game as well.
  The mod reads `_root.selectorPos` after each step of the movie, with the interface's `get_variable(path)`: slot 23 (+0x7D7DB0, the root's +0x7DEB70). When the beam changed it, the mod runs the same command.
  This is only for the pages with a note for the stick and none on their buttons. The main menu's entries 9 and 10, 2K's promotions, have their own.

