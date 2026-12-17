# SR tag-ring drift resync (2026-10-10, BRVR's eye-queue rule)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_sr_drift_resync(true)`

**Core default:** a tag ring that stays one frame late after a lost present (eyes swapped until a mode change); only depth > 2 self-heals

**Why it might not transfer:** BS1 sets it only while its alternate-eye (AER) method is on. SequentialReentry on any game should see depth exactly 1 at every pop too, so it is likely safe there - but `[pairEdge] popDeep` runs on BS2 (issue #31) would make it act, so watch that log before turning it on for SR.
