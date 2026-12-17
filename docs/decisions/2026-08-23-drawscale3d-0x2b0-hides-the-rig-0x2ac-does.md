# 2026-08-23 (session 64) - DrawScale3D (+0x2B0) hides the rig; +0x2AC does not

The arm suppression works, and the reason two attempts failed is one field.

Session 63 measured the SCALAR DrawScale (+0x2AC) as geometry-inert on the rig
actor, which is correct and is written down. s64 then read that as "actor scale
cannot hide the rig" and removed the feature. **DrawScale3D at +0x2B0 - the
per-axis vector immediately after it - is a different field and does work.**
Measured in BRVR (`Hands/ArmHide.cpp`, `kDrawScale3DOff`) and re-derived here
against the same actor.

The layout is the ordinary Unreal shape, a scalar followed by a per-axis vector,
and the two are emphatically not interchangeable on this build. The inert one is
now documented directly above the working one in `patterns.h` so the next reader
gets both halves at once - a falsified finding that is only half-stated is worse
than none, because it retires a whole mechanism instead of one field.

**One-shot per edge, not per frame.** This is an actor field, so unlike a bone
write nothing re-evaluates over it, there is no dirty byte to keep clearing, and
it does not fight the skeleton drive or its reference capture. That is what makes
it compatible with the "engine owns your hands" gate, which stops `drive()` from
running during a scene - the collapse path could not have been.

Two guards travel with it, both from BRVR and both earned: refuse to SAVE an
already-collapsed scale (restoring that would leave the hands invisible for
good), and drop the saved value WITHOUT restoring when the actor pointer changes,
because the old address may already belong to something else.
