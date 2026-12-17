# Laser drawn on the fire ray (2026-10-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `LaserConfig::fixedRay` + `fixedStartXr`/`fixedDirXr`, filled each frame from the adapter's own fire ray

**Core default:** the laser re-derives its ray from the aim pose at submit time

**Why it might not transfer:** BS1 opts in so the beam leaves the drawn muzzle and meets the reticle. The adapter must convert its points the way its camera draws them (BS1 removes the head anchor first); a beam built from a stale or wrongly mapped ray is worse than the pose-derived one. Not headset-tested yet.
