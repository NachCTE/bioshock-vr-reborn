# Alternate frame warp (2026-10-10)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_aer_eye_source(...)` + `bvr::vr::set_held_rebuild(...)` with an adapter rebuild like `bioshock1r/afw_gpu.cpp`

**Core default:** AlternateEye with the compositor's rotation-only held eye

**Why it might not transfer:** BS2 already runs AlternateEye (`vraer`), so it is the likelier adopter - but it needs its own depth and camera publication first (the row above). The HUD gate also follows the eye source, so a game adopting it gets its HUD redirected on AlternateEye frames. A present the eye source cannot name (it returns 0) is now captured as a non-eye frame (index 0), not as core's guess.
