# Stick override (hand dial) (2026-10-15)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_stick_override(&fn)` from the adapter, with a dial like `bioshock1r/dial_input.cpp`

**Core default:** the composed pad reaches the game untouched

**Why it might not transfer:** BS1 registers it for the weapon/plasmid hand dial; it rewrites the sticks only while its own wheel-open signal holds, and (2026-10-16, `PadOverride`) the bumpers and triggers for its grip + trigger opening. BS2's wheels are a different movie and dual-wield, and Infinite has no radial (its bumpers cycle), so each needs its own wheel signal first. Not headset-tested.
