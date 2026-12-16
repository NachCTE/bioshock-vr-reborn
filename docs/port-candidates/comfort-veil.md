# Comfort veil (2026-12-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_comfort_veil(closed)` each frame, smoothed by the adapter (BS1: the head inside world geometry)

**Core default:** never set, so never shown

**Why it might not transfer:** A head-locked quad layer that closes from the rim; core needs nothing more. The trigger (where the head is against the world) is the adapter's, and needs a trace like the row above.
