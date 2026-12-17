# 2026-08-23 (session 64) - a correlation you caused is not a measurement

The arm hide is gated on measured rig motion. Round 9 shipped a diagnostic that
logged the sampled bone's position beside the hidden flag, saw 212 bit-identical
samples while hidden, and concluded that hiding the rig freezes the bone array -
BRVR's M7-S5 latch through a new door. The gate was moved off motion onto
`forced_move()` on that basis, and it was written up as measured fact.

**It was not a measurement.** In that build `hidden` was computed FROM the motion
reading, so "hidden" and "motion is zero" were the same event. The data could not
have come out any other way, whatever the engine was doing.

Round 10 decoupled them by accident - the hide ran off `forced_move()` while the
sampler kept running - and the unconfounded answer was the opposite: 3 samples
while hidden, 3 distinct positions. `DrawScale3D` is a safe hide.

**The rule: before reading a correlation as causation, check whether your own
code closes the loop.** A diagnostic that observes a variable the system is
steering measures the steering, not the system. The tell was available in the
same dataset and was missed - the frozen value also appeared with `hidden=0`.

The useful finding was underneath it all along: 229 of 336 samples read raw
exactly 0.0000, because CalcView fires far above the animation tick rate. The
hold, not the threshold, is what this feature runs on.
