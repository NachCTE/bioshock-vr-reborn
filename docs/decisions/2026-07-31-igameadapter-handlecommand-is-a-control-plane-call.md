# 2026-07-31 - `IGameAdapter::handleCommand` is a control-plane call, and that is not a violation of publish-don't-query

**2026-07-31 - session 35 - `IGameAdapter::handleCommand` is a control-plane call, and that is
not a violation of publish-don't-query.** The rule above ("core cannot call into the adapter
mid-frame") is about per-frame STATE: wrong thread, wrong lifetime, inverted dependency. A
command dispatch is once a second, on whichever thread owns the poller, and carries no engine
state either way - the same shape as the overlay calling `drawDebugUi()` on the render thread.
Dispatch order is adapter first, then the shared core vocabulary, so a game can deliberately
shadow a core command; the virtual is defaulted to `return false` so adapters that own their own
dispatcher need no change. The ~70 lines of core-owned vocabulary that BS1 and BS2 each forward
by hand now exist in core as the canonical copy; **folding the two adapters into it is deliberately
deferred** to a consolidation pass, because a parallel BS2 session was live in the same file and
neither shipped game could be smoke-tested from the Infinite branch.
