# The flat screen in the UI's own shape (2026-12-14, PR #13)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_screen_aspect(4.0f / 3.0f)` for every full-screen movie but the gameplay HUD (BS1: `screens.cpp`, same F10 toggle)

**Core default:** 0: the flat screen and the menu backdrop take the frame's shape, as before

**Why it might not transfer:** Same 4:3 stretch question as the HUD panel, for menus, loading screens and videos. The adapter has to know which screen is up to send 0 for the HUD.
