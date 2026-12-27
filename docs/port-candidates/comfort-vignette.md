# Comfort vignette (2026-12-19)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_comfort_vignette(closed)` each frame, smoothed by the adapter (BS1: how hard the move stick or the smooth-turn stick is pushed, times the F10 strength)

**Core default:** never set, so never shown

**Why it might not transfer:** A head-locked black ring whose opening shrinks from 55 to 25 degrees off the view's centre; core needs nothing more. The trigger reads `bvr::input::last_composed_sticks`, which every game's composed pad fills, so a port is the tick and the F10 rows. Simulator-tested on BS1.
