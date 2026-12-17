# 2026-07-31 - a gesture detector belongs where it can be TESTED, not where its data is born

**2026-07-31 (session 31): a gesture detector belongs where it can be TESTED, not where its
data is born.** The wrench swing detector's inputs (hand poses, per-frame timing) all live in
`core/vr/openxr_input.cpp`, which is the obvious home - and the wrong one: that file compiles
only under `BVR_WITH_OPENXR` and `input_sync` never runs without a headset, so a detector there
could not be exercised flat at all. It lives in `core/input/swing.{h,cpp}` instead, next to the
bridge that owns the composed pad, with the XR layer reduced to "here is a sample". The whole
decision core is then reachable from a `sim` command that runs on the game's own XInput poll,
and every threshold, gate, latch and cooldown was verified flat before the feature ever reached
a headset. The XR layer keeps exactly one line of the feature.
*Corollary that shaped the test seam: `sim` takes a REPETITION COUNT.* One synthetic swing
crosses the threshold once, and the command seam polls at 1 Hz, so no pair of commands can ever
land inside a 300 ms cooldown - the cooldown was untestable until the sim itself could produce
two swings 400 ms apart.
