# The world latched from gameplay in a small level (2026-12-15)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::hud::note_gameplay_view()` from every gameplay CalcView with no menu up (BS1: `camera.cpp`); needs `set_scene_leader_latch(true)`

**Core default:** never called: a level under 32 world draws stays on the flat screen until a busier view, as before

**Why it might not transfer:** BS1 entered its one-room test map `VRTest` on the flat screen. BS2 and Infinite first need the identity latch itself, and their own gameplay-view predicate; the 32-draw rule may never trip in their retail levels.
