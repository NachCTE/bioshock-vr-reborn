# 2026-08-23 (session 64) - a faithful reading of a real flag can still answer the wrong question

The arm hide was gated on `scripted_window() && !scripted_anim()` and never fired.
The log showed why: `hands+0x594` bit 2 was already set on the first frame of the
window, so the predicate was a correct reading of a correct offset - of *"is a
scripted sequence running"*, which stays true through the parts of a scene where
the hands sit perfectly still. The question actually being asked was *"do the
hands have anything to do"*, and no flag on that actor answers it.

Replaced by a measurement: `bones::hand_motion()` differences one engine-owned
wrist per CalcView, `scripted.cpp` thresholds and holds it. The mechanism
(`DrawScale3D`) was never at fault and did not change.

**Where the module boundary landed, and why.** The measurement is in `bones.cpp`
because it owns the skeleton; the threshold, the hold and the fail-safe direction
are in `scripted.cpp` because they are policy, F10-facing and preset-backed. Same
split this pair already used for the drive itself.

**Fail toward the failure nobody has reported.** When both clusters are ours
there is no honest wrist and the sampler returns "cannot answer". That routes to
arms VISIBLE, because the failure on record is arms hidden for a whole scene and
there is no matching record of arms shown for one frame.
