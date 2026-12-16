# The HUD panel in the UI's own shape (2026-12-14, PR #13)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_hud_aspect(4.0f / 3.0f)` (BS1: `screens::set_ui_aspect`, F10 Display > UI in its 4:3 shape, on by default)

**Core default:** 0: the panel takes the HUD capture's own shape, as before

**Why it might not transfer:** BS1 draws its HUD for 4:3 and stretches it over a narrower frame. Another game's HUD may be drawn for the frame's shape already; check a capture before opting in. Placed HUD pieces move when it changes.
