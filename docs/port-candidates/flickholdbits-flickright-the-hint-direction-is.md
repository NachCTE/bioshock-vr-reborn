# `flickHoldBits` + `flickRight`: the HINT direction is emitted, and held

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_input.cpp`, the pad maps

**Risk to BS2 / Infinite:** **Infinite is unchanged** (`flickHoldBits = 0`, its own map). **BS2 shares `kPadMapBioshock1` and takes both changes untested**: it now emits `DPAD_RIGHT` where it previously emitted nothing, and holds it rather than pulsing. On BS1 that is the hint button and the route to the map. **Check what BS2 binds DPAD_RIGHT to before assuming it is the same** - if it is something destructive, BS2 needs its own map rather than sharing BS1's. Everything else stays pulsed on both.
