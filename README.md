# bioshock-vr-reborn

A native VR mod for **BioShock Remastered**, **BioShock 2 Remastered** and **BioShock Infinite** (PC, Steam).
It gives the games stereo rendering, 6DOF head tracking and motion controllers.
It targets the Quest 3 through Virtual Desktop (VDXR), and SteamVR or Steam Link through a bundled shim.

This repository is a fork of [VR-Stereo-Hub/bioshock-trilogy-vr](https://github.com/VR-Stereo-Hub/bioshock-trilogy-vr) by Mohamad Balouza.
**For the original project's notes, its history and its own README, visit the upstream repository.**
This README covers the fork: what it adds, how to install it, the settings worth checking, and how to build and test it without a headset.

## Status

One zip serves all three games: the same DLLs adapt to the game they are dropped into.

| Game | Install folder (under `steamapps\common\`) | State |
|---|---|---|
| BioShock Remastered | `BioShock Remastered\Build\Final\` | Playable and tuned. Needs the Steam "Legacy Edition" build of 2026-12-11 |
| BioShock 2 Remastered | `BioShock 2 Remastered\Build\Final\` | Playable. Starts on its Legacy Edition build |
| BioShock Infinite | `BioShock Infinite\Binaries\Win32\` | Early access. Needs the Steam "Legacy Edition" build of 2026-12 |

The mod is a 32-bit DLL injected into the game's process through an `xinput1_3.dll` proxy.
It hooks the game's DirectX 11 renderer and the engine's camera and aim paths, and drives them from an OpenXR session.
No game files are modified and no game assets are distributed.

Open work, its order and what is next live on the [GitHub Project](https://github.com/users/NachCTE/projects/3).
Known problems per game are in [docs/KNOWN-ISSUES.md](docs/KNOWN-ISSUES.md).
Release notes are in [docs/releases/](docs/releases/).

## What this fork adds

Everything below is new since the fork split from upstream at v0.8.3.
Unless a line names another game, it is BioShock Remastered.

**Hands and guns**

- Two-handed guns: squeeze the grip of the free hand near the gun's fore-grip and the gun points along both hands.
- Manual reloads by hand for the pistol, Tommy Gun, shotgun, grenade launcher, crossbow and chemical thrower: pull the magazine, take a new one at your waist, push it home, rack or pump.
- Hand the gun to the other hand by grabbing it, with the hands and the hold mirrored.
- Gun and plasmid at once (off by default): the gun stays in the right hand and the plasmid sits in the left, each with its own trigger, laser and reticle.
- The weapon and plasmid wheels open at the hand and you pick by moving the hand.
- Swing the wrench to attack.
- The arm follows the controller with two-bone IK from the shoulder, with an arm length scale. BioShock 2 has the same IK.
- Hands, gun and head stop at walls, and the hands push physics props.
- The research camera is a real model held in the hand, with a live screen on its back and photos taken through a cone from the lens.
- The aim laser is drawn in the eye images, stops at what it hits, and can be a beam, a reticle or both, per hand.

**Menus, HUD and screens**

- Point at the game's menus with a controller and click with the trigger.
- Pause menu, map, vending machines and tutorials open as screens in the world, with your hands drawn in front.
- The HUD is split into pieces with their own anchors: on the wrist, on the hands, or spread around the view.
- The game's button glyphs are replaced with Quest Touch icons that show your real bindings, and the controls screen shows the two controllers.
- The last room you were in is drawn around loading screens and menus.
- An optional live lighthouse level behind the main menu.
- A Rapture-styled F10 settings menu for BioShock Remastered and BioShock 2, usable from the controllers.

**Comfort and controls**

- Camera head bob, landing dip and damage shake are removed.
- Standing recenter that keeps your height.
- Left-handed play: walk with the right stick and turn with the left.
- Button remapping in F10, with the prompts following your choice.
- Native Steam Frame controller bindings.

**Desktop and testing**

- The game starts windowed at the headset's render size, keeps running out of focus in a small window you can move, and can cap its frame rate.
- Start straight into a save or a level, skipping the logos and the menu.
- Several BioShock Remastered copies, each with its own mod build, from one game folder.
- A simulated OpenXR runtime that you can play with mouse and keyboard (see [The simulator](#the-simulator)).

## Requirements

- One of the three games on Steam, on the build named in [Status](#status).
- A PCVR headset.
  The main target is a Meta Quest 3 with Virtual Desktop (VDXR).
  Any OpenXR runtime with a **32-bit** loader works natively.
  SteamVR-only setups (Index, Vive, WMR, Steam Link) work through the bundled shim.

## Install

1. Download a zip from the [releases](https://github.com/NachCTE/bioshock-vr-reborn/releases).
   Releases are named `vX.Y.Z`; nightly builds (`nightly-<date>`) carry the latest `main` and are marked as prereleases.
2. Copy the DLLs into the game's folder from the table above: `xinput1_3.dll` and `bioshockvr.dll`, plus `bvr_steamvr32.dll` and `openvr_api.dll` for SteamVR or Steam Link.
   Copy `controller_left.glb` and `controller_right.glb` beside them: they are the controllers drawn in the menus when the runtime has no models.
   Copy `menu_sign.glb` too: it is the 3D sign over BioShock 1's main menu, which has a flat picture without it.
   **BioShock Infinite:** also copy `preset-bsi\vrpreset.ini` to `%LOCALAPPDATA%\BioshockVR\bsi\`, or it starts on a flat screen.
3. If you use itsloopyo's head-tracking mod, remove or back up its `xinput1_3.dll` first.
   Both mods use the same file and cannot coexist.
4. Start the headset side:
   - **Virtual Desktop:** set the OpenXR runtime to VDXR in the Streaming tab, connect, and launch the game from Steam.
     Use the **AV1 codec at 200 Mbps**: HEVC caused frame drops that showed only in the headset.
   - **Steam Link or SteamVR:** launch the game with SteamVR running.
     The mod falls back to the bundled shim by itself.
5. VR starts on its own at launch.
   The mod logs to `%LOCALAPPDATA%\BioshockVR\bioshockvr.log` (BioShock 2 and Infinite use the `bs2\` and `bsi\` subfolders).

To uninstall, delete the mod's DLLs.

**DLSS and DLAA** need a separate helper that is not in the zip: run `tools\fetch-ngx.ps1`, then `tools\build-dlss-host.ps1`.
A Windows launcher and installer is in review in `src/tools/launcher` ([docs/LAUNCHER.md](docs/LAUNCHER.md)); it is not in the zip yet.

## Settings worth checking

Open the **F10** menu with the keyboard, or tap **both stick clicks together** in the headset.
In BioShock Remastered the game pauses while it is open.
Point at it with the right controller, click with the right trigger, scroll and nudge sliders with the right stick.
Settings are saved with "Save preset values".

- **Game resolution: use a roughly square one, not 16:9**, for example 2700x2700.
  The mod sizes the eye image from the game's backbuffer and headset panels are near square, so a 16:9 image renders a wide strip the headset throws away.
  The log line `xr: headset fov half-angles ... (aspect A)` shows how close you are: the nearer `aspect` is to 1.0, the less is wasted.
- **Recenter:** hold both stick clicks for about 0.6 s, standing in your neutral pose and facing forward.
  F10 has a standing recenter that keeps your height.
- **Controls > Gun + plasmid** (off by default): a gun in the right hand and a plasmid in the left at the same time.
- **Controls > Manual reload** and **Hold two-handed guns with both hands** (on by default): turn them off if you prefer the game's own reload and one-handed guns.
  The reload button still reloads the normal way.
- **Controls > Walk with the right stick:** left-handed play.
- **Controls > Buttons:** what A, B, X and Y do.
  The in-game controls screen shows the live bindings.
- **Ammo-select modifier:** by default, rest your left thumb on the thumbrest and push the right stick.
  Rift CV1, Index, Bigscreen Beyond, Varjo and Somnium controllers should use the stick click instead ([docs/CONTROLS.md](docs/CONTROLS.md)).
- **Turning:** smooth turn speed, or snap turn with its angle.
- **World scale, IPD, game FOV, hand and weapon size:** comfort and scale.
- **HUD > Menus:** menus in the world or on a flat screen.
- **Display > Main menu > live lighthouse** (off by default).
  **Leave it off with an HD texture pack:** the level stays loaded under the menu, and with an HD pack the first load from it can run the 32-bit game out of memory.
- **Resize pickups:** pickups are drawn smaller by default to match the VR hands.
- **Runtime:** `xr.ini` in the data folder picks `auto`, `native` or `steamvr`.
  Leave it on `auto` unless [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) says otherwise.

The full controller reference and `BioshockVR.ini` are in [docs/CONTROLS.md](docs/CONTROLS.md).
The menu button pauses; **X and Y together** do the same when the runtime keeps the menu button for itself.

## Troubleshooting

[docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) covers the "no VR" and "flat mode" reports: the 32-bit OpenXR registry key, broken 32-bit API layers (ReShade, OBS), the SteamVR shim, and resolution and window modes.
The zip ships the same text as `TROUBLESHOOTING.txt`.

Tell two symptoms apart first.
If the log says **no OpenXR runtime**, it is the runtime or registry side.
If VR starts but the game is **a flat floating screen with no head tracking**, a saved `vrpreset.ini` has stereo switched off: copy the matching `preset-*` file from the zip over yours.

**If it crashes or misbehaves, clear your settings first.**
Close the game and move `vrpreset.ini`, `hands.ini`, `weapons.ini` and `command.txt` out of `%LOCALAPPDATA%\BioshockVR\`.
Those files override the built-in defaults key by key, so a value from an older version keeps applying after an update fixes the default.
Keep `bioshockvr.log` to report the problem; crash dumps land in `%LOCALAPPDATA%\BioshockVR\crash\`.

## The simulator

`bvr_xrsim32.dll` is a simulated 32-bit OpenXR runtime that presents as a Quest 3.
The game runs against it with no headset: head and hand poses, every controller button, frame stepping and per-eye captures are scriptable.
The captures include the quad layers (aim laser, HUD panel) that a window screenshot never shows.
Every change is checked in the simulator before it goes to the headset.

```powershell
.\tools\xrsim-selftest.ps1                          # is the simulator itself healthy? exit 0 = yes
.\tools\build.ps1 -Install -Game bs1                # build and install the mod
.\tools\xrsim-launch.ps1 -Game bs1                  # launch the game against the simulator
.\tools\xrsim-cmd.ps1 "head rot 30 0 0"             # turn the head 30 degrees
.\tools\xrsim-cmd.ps1 "btn a press 150"             # press A for 150 ms
.\tools\xrsim-shot.ps1 -Out shot                    # per-eye capture plus a JSON of the layers
.\tools\xrsim-run.ps1 -Path .\tools\xrsim\laser.xrs # a scripted sequence
```

`xrsim-launch.ps1` options:

- `-Interactive` opens a "xrsim headset view" window with both eyes and every layer, and turns the mouse and keyboard into the headset and both controllers.
- `-Fullscreen` puts that window full screen on the game's monitor.
- `-Preview` opens that window without the mouse-and-keyboard rig.
- `-Runtime vdxr|steamvr` answers like Virtual Desktop's VDXR (default) or like the SteamVR shim, which offer the mod different formats, spaces and layers.
- `-Controllers touch|frame` presents Quest Touch (default) or Steam Frame controllers.
- `-NoCube` answers as VDXR without the cube layer, as the VDXR 1.1.0 measured on a Quest 3 does.
- `-Release` uses the Release build.
- `-ExtraArgs '-nointro','-loadsave'` starts BioShock Remastered straight in the last save.

**Playing with mouse and keyboard** (`-Interactive`).
Keep the game window focused and play there.
F8 turns the rig off and on, F9 cycles both eyes, left eye and right eye, F11 puts the view full screen.

| Input | Controls |
|---|---|
| W A S D / arrow keys | left stick / right stick |
| left / right mouse button | right / left trigger |
| Z or mouse 4, C or mouse 5 | left / right grip |
| Space, F, R, T | A, B, X, Y |
| M | menu |
| Left Shift, V | left / right stick click |
| mouse | head look |
| hold Q / E + mouse | turn the left / right hand; the wheel pushes it forward or back |
| hold Q / E + Left Ctrl + mouse | move the hand |
| hold Q / E + G + mouse | roll the hand |
| I J K L, O / U | walk in the room, up / down |
| F7, F6 | recenter, put the head and hands back |
| F11 | headset view full screen or windowed |
| F1 | controls legend on or off |

Keys and mouse speeds live in `%LOCALAPPDATA%\BioshockVR\xrsim\keymap.ini`.
`.\tools\xrsim-manual-check.ps1` drives the rig end to end and checks it.

The simulator does not replace the headset for comfort, judder, lens warp or world scale.
The hands-on guide, with the settings closest to the headset, is [docs/SIMULATOR.md](docs/SIMULATOR.md).
The full catalog of what it checks, its commands and its limits is [docs/VERIFICATION.md](docs/VERIFICATION.md).

## Build from source

```powershell
git clone --recursive https://github.com/NachCTE/bioshock-vr-reborn
cd bioshock-vr-reborn
.\tools\build.ps1                    # Debug build (finds the VS-bundled CMake)
.\tools\build.ps1 -Release           # Release build
.\tools\build.ps1 -Install -Game bs1 # build and copy the DLLs into a game (bs1, bs2 or bsi)
.\tools\uninstall.ps1                # remove them
.\tools\host-test.ps1                # logic tests, no game
.\tools\lint.ps1                     # static checks before a commit
.\tools\tail-log.ps1 -Game bs1       # follow the log
.\tools\package.ps1                  # build the release zip
```

Building needs Visual Studio 2022 or later with the **x86** MSVC toolset (the games are 32-bit) and git.
The scripts find each game from the Steam library folders.

Where to read next:

- [CLAUDE.md](CLAUDE.md): the working rules, branches and session protocol.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): the core and per-game adapter design.
- [docs/TOOLS.md](docs/TOOLS.md): the tool catalog (IDA, the UnrealScript corpus, UModel and Blender, host tests, the simulator).
- [docs/ROADMAP.md](docs/ROADMAP.md): how the board is organised.
- [docs/RELEASING.md](docs/RELEASING.md): the CI build, nightly builds and releases.
- Per game: `docs/bioshock1/`, `docs/bioshock2/`, `docs/bioshockinfinite/` (engine notes and testing).

Work happens on a branch off `staging`, which always contains the latest `main`, and reaches `main` through a pull request.
Upstream's own branch and PR process (`CONTRIBUTING.md`) does not apply to this fork.

## Legal

This project is not affiliated with, endorsed by, or connected to 2K Games, Take-Two Interactive, or any of their subsidiaries.
It distributes no game assets, no decompiled game code, and no copyrighted material, only original injection code.
A legitimately owned copy of the game is required.

## Credits

- [VR-Stereo-Hub/bioshock-trilogy-vr](https://github.com/VR-Stereo-Hub/bioshock-trilogy-vr) by Mohamad Balouza: the upstream project this fork is built on.
- BioVRDev: the BioShock Remastered work on upstream's `staging` branch, and [BioVRDev/Bioshock-Remastered-VR](https://github.com/BioVRDev/Bioshock-Remastered-VR), a parallel native VR mod for the same game whose author allowed reuse of its code and concepts. Files that adapt it carry an attribution comment.
- katsanva: the BioShock 2 Legacy Edition port and simulator checks.
- [phunkaeg/xr-sim](https://github.com/phunkaeg/xr-sim) (MIT): a fork of this simulator; per-sync action sampling, frame call-order checks and boot headset profiles were adapted from it.
- [itsloopyo/bioshock-remastered-headtracking](https://github.com/itsloopyo/bioshock-remastered-headtracking) (MIT): the `xinput1_3.dll` injection vector and the camera hook technique.
- [praydog/REFramework](https://github.com/praydog/REFramework) (MIT): the reference for OpenXR and D3D11 VR in a closed-source engine.
- VR-Stereo-Hub/Dishonored-VR: the hand dial design and the launcher architecture (see `src/tools/launcher/NOTICE.md`).
- MrGlayden: the ["Bioshock Sign"](https://www.printables.com/model/210163-bioshock-sign) model (CC BY 4.0) behind the main menu's sign (see `assets/models/menu-sign/ATTRIBUTION.md`).
- Third-party libraries: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

[MIT](LICENSE)
