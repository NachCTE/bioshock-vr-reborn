# 2026-07-31 - the command-file poller belongs to CORE and ticks from Present, not from an engine hook

**2026-07-31 - session 35 - the command-file poller belongs to CORE and ticks from Present, not
from an engine hook.** On BS1 and BS2 the poller lives in the adapter and ticks off the camera
hook, so a skeleton adapter has no command surface at all until its first engine hook fires: the
only way to talk to the mod is the thing that is not working yet. Both games paid for that in
their early sessions. `core/framework/command` now owns the poller and `d3d11_hook`'s Present
detour ticks it, which is why the Infinite adapter could be driven from frame one with
`capabilities() == 0` and nothing hooked. The Present pump is **opt-in**
(`command::enable_present_pump()`, called by the adapter) precisely so an adapter that polls for
itself can never end up with two pollers racing over one file - BS1 and BS2 are byte-untouched
and see one atomic load per present. Handover is **one-way**: the first
`poll_from_game_thread()` silences the Present pump for the life of the process, because
engine-touching commands belong on the game thread and a "resume when the game thread goes quiet"
rule would hand the render thread a dispatch during a load, which is the worst possible moment.
The trade, stated plainly: while the Present pump owns the poller, every command runs on the
render thread, so a long `memscan` stalls presents instead of the game thread.
