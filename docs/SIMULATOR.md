# The simulator: a user guide

How to run a game against the simulated headset and play it with mouse and keyboard, to try a feature without putting the Quest 3 on.
This is the hands-on guide.
The full catalog for agents (every command, `state.json`, captures, numeric checks, gotchas) is [VERIFICATION.md](VERIFICATION.md) section 2.

## What it is

`bvr_xrsim32.dll` is a 32-bit OpenXR runtime that presents as a Quest 3 with Touch controllers.
The game talks to it exactly as it talks to Virtual Desktop, so the mod runs its real VR path.
A second window, "xrsim headset view", shows both eyes as the headset would, with every layer: the world, the aim laser, the HUD panel, the room around menus.
The game's own window shows one eye and no layers, so watch the headset view.

It does not replace the headset for lens distortion, judder, comfort, world scale or Virtual Desktop's encoder and timewarp.

## Run it as close to the headset as possible

```powershell
.\tools\build.ps1 -Release -Install -Game bs1
.\tools\xrsim-launch.ps1 -Game bs1 -Release -Interactive -Fullscreen -NoCube -RenderSize 3012x3122 -FpsCap 0
```

| Option | Why |
|---|---|
| `-Release` | The same build you play in the headset |
| `-Interactive` | Opens the headset view and turns the mouse and keyboard into the headset and both controllers |
| `-Fullscreen` | The headset view fills the game's monitor; F11 switches back and forth |
| `-NoCube` | The Virtual Desktop measured on 2026-12-20 (VDXR 1.1.0) offers no cube layer, so the mod draws the room under the screen; this does the same |
| `-RenderSize 3012x3122` | The eye image size the mod used with that Quest 3; without it the sim renders 1024x1024 so test runs are fast |
| `-FpsCap 0` | No frame cap on the game's desktop window; the default is 10 |

**Until issue #195 is fixed, use this instead.**
Under the default VDXR answer the headset view does not follow the head and shows mostly black, aim lasers included.
The SteamVR answer never moves LOCAL, and the view works there (checked by the owner on 2026-12-20):

```powershell
.\tools\xrsim-launch.ps1 -Game bs1 -Release -Interactive -Fullscreen -Runtime steamvr -RenderSize 3012x3122 -FpsCap 0
```

It answers like the SteamVR shim rather than Virtual Desktop: no cube layer, the four 8-bit formats, one image per swapchain, LOCAL fixed at the floor.
`-NoCube` is not needed with it.

Already the default: Quest 3, Touch controllers, answering as VDXR, and LOCAL anchored on the head 300 ms after start, as Virtual Desktop does.

Useful extras:

- `-ExtraArgs '-nointro','-loadsave'` starts straight in your last save, with no logos or menu (BioShock Remastered).
- `.\tools\xrsim-cmd.ps1 "refresh 72"` (or 120) if Virtual Desktop runs at a refresh rate other than the default 90 Hz.
- `.\tools\xrsim-cmd.ps1 "capture size 1600 1712"` makes the headset view sharper on a large monitor, at some cost in speed. The default is 1032x1104 per eye.
- `-Runtime steamvr` answers like the SteamVR shim (Steam Link) instead of Virtual Desktop.
- `-Controllers frame` presents Steam Frame controllers instead of Touch.
- `-Game bs2` and `-Game bsi` work the same way. Never run Infinite while BioShock 2 is running.

Close the game when you are done.

## Controls

Keep the **game window** focused and play there: the game pauses while it is not in front.
The headset view never takes the focus, so clicking or looking at it is safe.

### Headset and sticks

| Key | Quest 3 |
|---|---|
| Mouse | head look; the yaw also turns the body |
| W A S D | left stick (walk) |
| Arrow keys | right stick (turn) |
| I J K L | walk the body in the room |
| O / U | head up / down (stand up, crouch) |

### Buttons

| Key | Quest 3 |
|---|---|
| Left mouse button | right trigger |
| Right mouse button | left trigger |
| Z or mouse 4 | left grip |
| C or mouse 5 | right grip |
| Space | A |
| F | B |
| R | X |
| T | Y |
| M | menu |
| Left Shift | left stick click |
| V | right stick click |

### Hands

The hands start hooked to the head, held out in front.

| Key | Does |
|---|---|
| Hold Q / E + mouse | turn the left / right hand |
| Hold Q / E + wheel | push that hand forward or pull it back |
| Hold Q / E + Left Ctrl + mouse | move the hand up, down and sideways |
| Hold Q / E + G + mouse | roll the wrist |

Grabbing a hand unhooks it where it is, and from then on it stays put in the room like a real controller.
F6 hooks both hands back to the head.

### The simulator itself

| Key | Does |
|---|---|
| F8 | mouse-and-keyboard control on / off; off, the mouse and keys are the game's again |
| F9 | the headset view shows both eyes, the left eye or the right eye |
| F11 | the headset view full screen on the game's monitor, or back to a window |
| F7 | recenter, as holding the Meta button does |
| F6 | head and hands back to where they started |

Keys not in these tables still reach the game: Esc, F10 for the mod's menu, the numpad hand tools.
The window title says whether the control is on and what the mouse is driving.

### The mod's controller gestures

They work in the simulator with the keys above:

- **V + Left Shift together** (both stick clicks): a tap opens the F10 menu, holding about 0.6 s recenters the mod's view.
- **R + T together** (X + Y): pause.

The game's own button meanings, and the F10 options that change them, are in [CONTROLS.md](CONTROLS.md).
The game's controls screen shows the live bindings.

## Changing the keys

Keys and mouse speeds live in `%LOCALAPPDATA%\BioshockVR\xrsim\keymap.ini`, written with the defaults on the first run.
Edit it, then send `.\tools\xrsim-cmd.ps1 "keymap reload"` or restart the game.
Mouse look follows the cursor's motion, so Windows pointer acceleration applies; `look_deg_per_count` sets the speed.

## Commands on a running game

```powershell
.\tools\xrsim-cmd.ps1 "preview on"          # open the headset view
.\tools\xrsim-cmd.ps1 "preview full"        # full screen ("preview window" to go back)
.\tools\xrsim-cmd.ps1 "preview left"        # one eye ("both", "right")
.\tools\xrsim-cmd.ps1 "input on"            # mouse-and-keyboard control
.\tools\xrsim-cmd.ps1 "recenter"            # recenter as Virtual Desktop does
.\tools\xrsim-cmd.ps1 "head rot 30 0 0"     # turn the head 30 degrees
.\tools\xrsim-cmd.ps1 "btn a press 150"     # press A for 150 ms
.\tools\xrsim-shot.ps1 -Out shot            # save both eyes as PNGs, with a JSON of the layers
```

## Checking it works

- `.\tools\xrsim-selftest.ps1`: the simulator itself is healthy (exit 0). If this fails, the problem is the simulator, not the mod.
- `.\tools\xrsim-manual-check.ps1`, with a game launched with `-Interactive`: the mouse-and-keyboard path works end to end.
