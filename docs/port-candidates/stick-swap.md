# Stick swap (2026-12-17)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_stick_swap(on)` from the adapter; BS1 reads `SwapSticks` from `BioshockVR.ini` [VR] in `bioshock1r_adapter.cpp`, has it in F10 Controls and saves it in `vrpreset.ini`

**Core default:** **off** (`g_stickSwap{false}` in `openxr_input.cpp`): walk with the left stick, turn with the right

**Why it might not transfer:** The swap mirrors the whole thumb cluster (stick, click and thumbrest) in the XR composer, so every stick setting reads left as the walking side and right as the turning side.
BS2 and Infinite map the clicks differently (Infinite forwards R3 for zoom), so the mirrored click needs checking against each game's bindings.
The game's own prompts and controls screen keep naming the pad's sticks unless that game mirrors its button icons too, as BS1's `button_icons.cpp` does.
