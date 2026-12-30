# Eye distance taken from the headset (2026-12-30)

Kind: a core value only BS1 reads; BS2 and Infinite keep their fixed distance.

**Opt-in line:** use `bvr::vr::rendered_eye_separation_mm(bvr::vr::headset_eye_separation_mm(), g_ipdMm)` where the
game's `camera.cpp` reads `g_ipdMm` (`bioshock1r/camera.cpp`, `ipd_mm()`)

**Core default:** none; `headset_eye_separation_mm()` only reports, and 0 means the headset is not known yet

**What it does:** Both eyes are drawn as far apart as the headset reports, and the distance follows its dial.
The F10 slider counts only when the headset gives no usable distance.
With a fixed 64 mm on a headset set to 72 mm, the world was seen 12.5 % too far away while the HUD panel stayed in place.

**Why it might not transfer:** Both games draw with a fixed 63 mm, so the fault is there too. Infinite also gives this
distance to `set_eye_tag_ipd_mm`, which has to keep the same value. Neither game has been run with it.
