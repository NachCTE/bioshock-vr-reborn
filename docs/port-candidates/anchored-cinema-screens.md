# Anchored cinema screens

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_screen_place_mode(0)` in the adapter's `init()`

**Core default:** recenter-origin placement

**Why it might not transfer:** Headset-verified on BS1 only. BS2 and Infinite have never been in a headset with anchored placement at all, so the failure modes are unknown.

**BS2 opted in on 2026-12-17:** its pause menu sat low and cut off at the recenter origin; anchored, it is in front of the head (simulator-checked).
