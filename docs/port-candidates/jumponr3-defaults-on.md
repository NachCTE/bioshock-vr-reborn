# `JumpOnR3` defaults ON

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_input.cpp` `g_jumpOnR3{true}`

**Risk to BS2 / Infinite:** Was a real leak until 2026-08-22: on Infinite the lane claimed the click, emitted nothing (its map has no `jumpBit`) and blocked the RS-click forward, eating `XToggleZoom`. Now guarded on `map.jumpBit`. **BS2 still gets R3 jump untested** - it has a jump bit, so the lane is live there.
