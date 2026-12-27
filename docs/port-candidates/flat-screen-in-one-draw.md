# The flat screen over the room in one draw (2026-12-27)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_screen_one_draw(true)` from the adapter (`bioshock1r/bioshock1r_adapter.cpp`)

**Core default:** **off** (`g_screenOneDraw{false}` in `openxr_runtime.cpp`): the frame is copied into the swapchain image and keyed over itself

**What it does:** The key pass reads the backbuffer and writes the image once, so the image never holds the alpha the game left in its frame.
On the Steam Frame single frames of BS1's hack board showed the room through the board, the picture that raw alpha gives; with one draw they were gone (headset, 2026-12-27).

**Why it might not transfer:** It matters only where the room stands behind the flat screen and the game's frame has alpha below 1.
The race behind it is the likely cause, not a reproduced one: the simulator composes on the game's own device context and cannot show it.
