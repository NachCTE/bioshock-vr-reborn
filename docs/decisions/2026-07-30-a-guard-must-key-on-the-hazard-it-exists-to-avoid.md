# 2026-07-30 - a guard must key on the hazard it exists to avoid, not on a proxy for it - and an unbounded call belongs off the thread that must not block

**2026-07-30 (session 28): a guard must key on the hazard it exists to avoid, not on a
proxy for it - and an unbounded call belongs off the thread that must not block.** The M8
pace guard existed to dodge a blocking `xrWaitFrame`, but it keyed on SESSION STATE: any
present while not FOCUSED submitted nothing. Measured cost: 5772 presents skipped with
ZERO `xrWaitFrame blocked` lines in the whole session - not one slow wait to justify any of
it. Worse, it was self-sustaining: VDXR will not re-grant FOCUSED to an app that submits
nothing, so the guard's own effect kept its own precondition true. A circular wait, and the
reason the alt-tab freeze was permanent while flat rendering continued. It also falsifies
the session-26 note that recovery "is not something an app earns by submitting frames" - on
this runtime it is earned. The fix is structural rather than a better predicate:
`xrWaitFrame` takes no timeout and never can, so it now runs on a dedicated pace thread and
the present thread waits on the result with a deadline (200 ms FOCUSED so the headset still
paces the game, 20 ms otherwise). An unbounded block can no longer reach the thread the
game depends on, which retires the session-26 hang class permanently instead of trading it
for the freeze. Consequence to respect: a session must never be destroyed while that thread
is inside `xrWaitFrame` on it, so `teardown_session` defers and retries rather than handing
the runtime a freed handle - "stays up but idle" is an acceptable worst case, a
use-after-free is not.
