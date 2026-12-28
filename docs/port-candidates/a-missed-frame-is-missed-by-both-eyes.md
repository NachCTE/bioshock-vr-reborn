# A missed XR frame is missed by both eyes of the pair (2026-12-28)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_pair_shares_missed_frame(true)` from the adapter (`bioshock1r/bioshock1r_adapter.cpp`)

**Core default:** **off** (`g_pairDropOn{false}` in `openxr_runtime.cpp`): the right eye of a pair takes the next frame alone when the left one got none

**What it does:** While the session is not focused, a present waits only 20 ms for the headset's next frame.
When the left present gives up, the right one goes without a frame too, and the next left one opens a frame for both.
Without it, frames that take longer than 20 ms can go to the right eye every time, and the left eye keeps an old picture for seconds.

**Why it might not transfer:** It needs the left eye drawn first and both presents tagged (`sr_push_eye`), which all three games do.
BS2 and Infinite have not been run with it.
To see whether they have the fault, use `refresh 30` and `focus lose` in the simulator and read `eyeAgeL` in `state.json`.
