# Menu pointer (2026-12-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::request_menu_pointer(hand)` on every frame a menu is up, then `bvr::vr::menu_pointer_hit(&u, &v)` for where the beam meets the flat screen or the HUD quad (BS1: `bioshock1r/menu_pointer.cpp`, which turns the hit into the game's own mouse).
With a `MenuPointerRay` as the second argument the beam starts at the game's drawn hand instead of the controller, and the controller models stay away (BS1: the hand's fire ray, `aim::pointing_ray_xr`)

**Core default:** never requested, so no beam

**Why it might not transfer:** The beam and the hit test are game-agnostic. Turning the hit into a click is the game's: BS1 writes its viewport's mouse position and buttons (patterns.h). BS2 and Infinite need their own menu input path.
