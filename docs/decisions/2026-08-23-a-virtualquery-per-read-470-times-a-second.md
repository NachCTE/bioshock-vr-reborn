# 2026-08-23 (session 64) - a VirtualQuery per read, 470 times a second

The per-eye yaw theory for the walking blur was WRONG - the fix shipped and the
blur survived it. Retracted; the placement change was a real correctness fix and
stays, but it was not the cause and should not be cited as one.

The better candidate, and it is squarely this module's fault: `read_u32` and
`read_ptr_at` in `scripted.cpp` called `bvr::pattern_scan::is_memory_valid()`
before every read. That is a **VirtualQuery** - a syscall that takes the process
address-space lock - and `observe()` does four of those per CalcView at ~118
CalcView/s. **~470 VirtualQuery calls a second on the game thread, every frame.**

This tree already has a rule against exactly that shape ("never add a per-frame
memory scan"), and the change walked into it sideways: each individual call reads
as a cheap bounds check, and only the total is a problem. The `__try/__except`
around the read was always the actual protection, and is the idiom the rest of
the adapter uses - `body.cpp`'s `read_rot` has no VirtualQuery either. The
pointer identity is checked once per change in `anchor_check`, which is where a
one-shot check belongs.

**A master switch now exists** (`scripted::set_enabled`, top of the F10 section).
With it off nothing here reads engine memory and nothing reaches the camera. It
is there because "did this module cause it?" was going to cost a bisect across
builds and headset sessions otherwise, and one checkbox answers it in a single
run. Any module that can plausibly be blamed for a perceptual symptom should have
one.
