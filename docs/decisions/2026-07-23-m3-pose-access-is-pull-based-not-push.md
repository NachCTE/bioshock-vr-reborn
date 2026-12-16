# 2026-07-23 - M3 pose access is pull-based, not push

**2026-07-23 · M3 pose access is pull-based, not push.** The adapter's CalcView detour calls
`vr::get_head_pose()` / `vr::vr_camera_mode()` (game -> core calls are allowed; core still
knows nothing about the game). The ARCHITECTURE `onCalcView` push seam is deferred until
core actually needs to sequence the call (e.g. per-eye offsets in M4); pulling avoids a
pose-plumbing layer while there is exactly one consumer. Conversion conventions (XR right/
up/-fwd meters -> UE fwd/right/up UU, FRotator signs) live in `camera.cpp` next to the math.
