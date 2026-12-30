# Hand stabilization (2026-12-30)

Kind: a core switch BS1 offers in F10; BS2 and Infinite never turn it on.

**Opt-in line:** `bvr::vr::set_hand_smoothing(0.5f)` in the adapter; negative turns it off again

**Core default:** off: the controller poses are the runtime's, unfiltered. The F10 panel drag is steadied in every game.

**Why it might not transfer:** it trades steadiness for delay, and each game needs its own headset check. Simulator-tested on BS1 only.
