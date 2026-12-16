# 2026-08-23 (session 64) - the blur was a per-eye yaw disagreement

Reported as the biggest problem in the build: *"things in the distance at about
10-15 feet away become blurry/fuzzy when walking and then become clear after
stopping."* It was not a render change. It was where one line sat.

The comfort yaw (`scripted::yaw_adjust_units()`) was applied at the END of the
CalcView body, on the reasoning that it had to work in both the head-driven and
game-owned paths and the unconditional block reaches both. **That put it after
two things that had already read the rotator:** `apply_eye_offset` builds the eye
separation axis from `*rot`, and the stereo second pass replays a stash
(`g_srBaseRot`) taken inside the drive block.

So the LEFT eye carried the adjustment and the RIGHT eye did not. A per-eye yaw
disagreement is a double image, and a double image is most visible on distant
geometry with the head translating - i.e. **while walking**, resolving the moment
you stand still. Exactly the report.

It is now applied once, immediately after `gameYawUnitsRaw` is captured and
before anything downstream reads the rotator, so every consumer agrees.
`gameYawUnitsRaw` is deliberately captured first, so `body::on_calcview` keeps
steering by the engine's own value and the filter stays camera-only.

**The general rule:** in this CalcView body, anything that changes `*rot` must
land before `apply_eye_offset` and before the second-pass stash, or it ships as a
stereo artefact rather than as a wrong number. That is much harder to attribute
than a wrong number, which is why it is written down.
