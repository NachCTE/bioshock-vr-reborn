# The fourth flick direction, and the HELD hint bit

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_flick_fourth_direction(true)`

**Core default:** right flick emits nothing; every direction pulses

**Why it might not transfer:** `kPadMapBioshock1` **serves BS1 and BS2 both** - `PadProfile` has no `Bioshock2` entry and no BS2 adapter selects one - so the table's `flickRight`/`flickHoldBits` land on BS2 untested. The HOLD exists for `ShockPlayerController`'s `HintButtonHeld` / `HintHoldTime = 0.5 s`, which is a BS1 fact; check BS2 binds `DPAD_RIGHT` to hints at all before adopting. Infinite has its own map and CYCLES on the fourth direction, so it must keep `flickHoldBits = 0` even when it opts in.
