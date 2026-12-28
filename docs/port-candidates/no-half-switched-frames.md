# No half-switched frames between the view and the flat screen (2026-12-27)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_keep_picture_on_screen_switch(true)` from the adapter (`bioshock1r/bioshock1r_adapter.cpp`)

**Core default:** **off** (`g_keepPicture{false}` in `openxr_runtime.cpp`): the frames between a screen's first draw and the flat screen are shown as they come

**What it does:** The flat screen comes up and goes away a few presents after the game's full-screen board does (three intervals for `screen_only`, three more for the switch).
Those presents are not captured: on the way in both eyes keep their last view, on the way out the screen keeps the board until the HUD gate is open again, for at most a second or eight presents, whichever is longer.
Without it the board fills the whole view for a moment and is written into the room snapshot, where it stays behind the screen; on the way out the world shows on the screen.

**Why it might not transfer:** It trusts one interval's verdict (`hud::screen_in_interval`), without hysteresis.
A game whose world pass is missed on single frames would freeze the view on them; BS1's scene-leader latch is what keeps that from happening.
