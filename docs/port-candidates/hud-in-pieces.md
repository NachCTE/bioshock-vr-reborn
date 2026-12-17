# HUD in pieces (2026-10-15)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_hud_elements_provider(&provide)` with an adapter element table like `bioshock1r/hud_elements.cpp`

**Core default:** the whole HUD capture on one head-locked quad

**Why it might not transfer:** BS1 registers it; every piece starts on the panel, so nothing changes until a piece is moved in F10. With a provider registered the HUD swapchain is grow-only (2026-10-16: rebuilding it per wheel opening stalled a frame); without one the old exact-size rule holds. The rectangles are BS1's HUD movie (HUDPC.swf), not a number to copy: BS2's HUD is composited on the backbuffer and Infinite's is GFx, so each needs its own table and its own dump. Not headset-tested.
