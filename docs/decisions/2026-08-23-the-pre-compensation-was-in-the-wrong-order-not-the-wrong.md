# 2026-08-23 (session 64) - the pre-compensation was in the wrong ORDER, not the wrong shape

s63 ported BRVR's movement-stick deadzone pre-compensation and put the call in
`openxr_input.cpp`, at the point the XR stick is read. The head-relative rotation
that the compensation exists to protect happens later, in `xinput_bridge.cpp`'s
`compose()`. So the chain ran:

    deadzone -> PRECOMP -> int16 -> ROTATE -> [game's per-axis band]

and the compensation was computed for a direction the game never received. BRVR
does it the other way round and only when it actually rotated
(`Input/InputHook.cpp`). Modelled against the game's own 0.225 per-axis band, the
old order does not merely bias the walk - **for small head offsets it erases the
rotation entirely** (5 deg and 10 deg both arrive as 0.0), peaks at 18.5 deg of
error at partial deflection near 20 deg, and flips sign past 45. The new order is
exact at every angle and magnitude tested.

**The fix is the move.** `precomp_stick_deadzone` and its two atomics now live in
`xinput_bridge.cpp` beside the rotation, applied immediately after it and only
inside the `deg != 0.0f` branch; the ini keys and per-game defaults stay in
`openxr_input.cpp` and reach the state through `bvr::input::set_stick_precomp` /
`set_game_stick_deadzone`. The s63 ramp deviation is unchanged.

**Why this core change is safe for the games it was not judged on.**
`stick_precomp()` defaults false and only BioShock 1 opts in, from its own
adapter via `set_pad_brvr_defaults(true)`. With it off the lane is unreachable and
the composed pad is bit-identical, so BS2 and Infinite keep exactly the behaviour
they have. Recorded in `docs/PORT-CANDIDATES.md`.

**The lesson, and it is BRVR graveyard entry 14's verbatim:** *when a correction
is provably exact and the symptom survives, go and measure what the other side
received.* The published rotation angle was algebraically exact the whole time -
`residual - moved + yaw_adjust` matches the rotator writes term for term - and
two sessions were spent re-deriving it. Nothing was wrong with the number; it was
being applied on the wrong side of a distortion.
