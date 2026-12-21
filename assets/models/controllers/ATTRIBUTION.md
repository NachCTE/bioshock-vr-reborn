# Controller models

`controller_right.glb` and `controller_left.glb` are the controller shapes the mod draws when the OpenXR runtime offers no controller models (Virtual Desktop's runtime, for one).
They are loaded at run time from beside the mod DLL; they are not part of the DLL.

## Source

- Title: "Meta Quest 3 Right Controller"
- Author: paul delta (Printables user paul_delta_1358758)
- URL: https://www.printables.com/model/625580-meta-quest-3-right-controller
- Licence: Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0), https://creativecommons.org/licenses/by-sa/4.0/

## Changes made

- Scaled from millimetres to metres, then enlarged by about a fifth.
- Decimated from 20000 to about 3000 triangles.
- Reoriented to the OpenXR grip pose frame, with the origin in the middle of the handle, then turned to match the hand in a headset.
- Mirrored across X for the left hand (`controller_left.glb`).
- Textures dropped; one dark material.
- Empty anchor nodes added (thumbstick, buttons, trigger, grip, thumbrest) for the settings panel's labels.

The script is `tools/blender/controller-from-stl.py`.

## Licence of these files

These derived files are released under CC BY-SA 4.0 as well.
The rest of the project's licence does not cover them, and they are not combined into the mod DLL.

## Trademarks

Meta Quest is a trademark of Meta Platforms, Inc.
The name is used only to describe the shape; this model and this project are not affiliated with Meta.
