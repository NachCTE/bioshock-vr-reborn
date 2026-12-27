# The last stereo frame under the flat screen (2026-12-18)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::hold_stereo(on)` from the adapter, each CalcView; BS1 holds it while the main menu over the live lighthouse is up (`bioshock1r/camera.cpp`)

BS1 also holds it while a hackable machine is in reach, with `roomAround` on: the room snapshot then stays under the pair, past its edges.
The pair and the room are then one projection layer, because Virtual Desktop does not show the room past the edges of a second one.

**Core default:** **off** (`g_holdStereo{false}` in `openxr_runtime.cpp`): the room snapshot, when there is one, is the only thing under the flat screen

**Why it might not transfer:** It is for a scene that is in stereo until a load stops the world on a frame of its own. BS2's main menu has no live scene behind it. A pair is copied every 0.2 s while the switch is on, two eye-sized copies, so it is meant for a short stretch such as a menu, not for play.
