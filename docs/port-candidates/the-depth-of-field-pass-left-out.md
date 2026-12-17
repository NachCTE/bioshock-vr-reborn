# The depth-of-field pass left out (2026-12-15, from PR #4)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::gfx::hud_capture::set_depth_of_field(DepthOfField::Skip)` (or `View`)

**Core default:** `Panel`: the pass draws on the HUD panel, as before

**Why it might not transfer:** The pass is recognised by its R24G8 source. BS1 skips it while the research camera is held. Another game's blur pass may use another format; check a capture first.
