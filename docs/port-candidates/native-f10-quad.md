# Native F10 quad (2026-10-11)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::overlay::set_separate_layer(true)`

**Core default:** panel drawn into backbuffer, as before

**Why it might not transfer:** BS1 opts in; offline canvas/XR tests pass, headset acceptance pending. Independent native canvas and post-capture desktop pass, at HUD depth; finite-depth controller ray math. Other adapters should adopt only after their own UI/input check.
