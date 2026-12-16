# Live handedness (2026-10-19)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_left_handed(on)` from the adapter, any time

**Core default:** the right controller is the weapon hand

**Why it might not transfer:** BS1 sets it when the gun is handed over by a grab (F10 Controls > Grab and hand-over). Ported from Owloeb's left-handed fork. BS2 dual-wields and Infinite has its own hand model; each needs its own reason to swap. Not headset-tested.
