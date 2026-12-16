# DLSS / DLAA per eye (2026-10-10)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** the seams `bvr::frame_inspector::set_draw_tap`, `bvr::vr::set_eye_processor`, `bvr::vr::set_eye_output_size`, driven by an adapter module like `bioshock1r/temporal.cpp`

**Core default:** no tap, no processor: the plain backbuffer copy

**Why it might not transfer:** Not a one-liner: the adapter must name its own world depth pass and publish its own per-build camera. BS2 is the same engine family, so BS1's pass identification is a starting point, not a fact; Infinite (UE3) renders deferred with its own depth formats. The transport (`dlss_client`, the x64 helper) carries over unchanged. See `bioshock1/TEMPORAL.md`.
