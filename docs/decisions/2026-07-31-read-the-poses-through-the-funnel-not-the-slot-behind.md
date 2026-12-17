# 2026-07-31 - read the poses through the funnel, not the slot behind it

**2026-07-31 (session 31): read the poses through the funnel, not the slot behind it.** The
detector could have differenced `g_hands[1]` directly, or asked the runtime for
`XrSpaceVelocity`. It reads `input_get_hand_pose()` instead - the same accessor the fire ray,
the viewmodel and the laser use - so the session-20 recorder's sim overlay drives the gesture
exactly as it drives everything else and a replayed swing is one consistent world. Runtime
velocity would have been marginally more accurate and invisible to every replay tool we own.
