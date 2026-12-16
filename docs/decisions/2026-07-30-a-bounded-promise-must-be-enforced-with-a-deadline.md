# 2026-07-30 - a bounded promise must be enforced with a deadline, and a latch must never sit above the event pump

**2026-07-30 (session 28): a bounded promise must be enforced with a deadline, and a
latch must never sit above the event pump.** The SR pair-hold leaves an XR frame open
across two presents on the promise that the sibling present arrives within one build
(~1-4 ms measured). Its early return sat ABOVE `pump_events()`, so for as long as the
promise went unkept nothing polled XR events: session state froze, every guard below
became unreachable, and the only escape left in the whole function was the VR-disable
teardown. Alt-tab stops presenting mid-pair, so the promise went unkept indefinitely.
Two structural rules now: state that gates an early return is refreshed BEFORE that
return, and any "the next call will finish this" state carries a timestamp and a
force-abort path (500 ms here, ~125x the measured need). Also: recovery diagnostics must
not be gated on the same variables the failure corrupts - `pacing SKIPPED` required
`g_unfocusedSinceMs == 0` and `FOCUSED again` required it non-zero AND `g_everFocused`,
which STOPPING cleared, so after one stop the log went silent in both directions and a
stuck user's log read as "nothing happened".
