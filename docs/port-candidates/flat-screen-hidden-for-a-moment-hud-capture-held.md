# Flat screen hidden for a moment, HUD capture held or hidden (2026-12-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::hide_screen(ms)`; from a HUD elements provider, the plan's `hold`, `hide` and `picture` fields; `bvr::hud::set_half_size_not_world(true)` and `bvr::hud::set_light_mask_not_world(true)` at start

**Core default:** never called; the plan's fields false and null, a half-size target still counts, so the HUD capture works as before

**Why it might not transfer:** BS1 uses them for the main menu over a live level (`bioshock1r/menu_scene.cpp`): the level's first half second and the menu's incomplete first frames are not shown, and a change of the menu's size holds the old picture until the new page is drawn. Another game needs them only with a menu drawn over a live scene. The half-size rule is separate: BS1 keeps it on, because in play too a water reflection can take more draws than the view, and then the whole HUD goes into the eye image. Check that the other game draws its reflections at half size first.
