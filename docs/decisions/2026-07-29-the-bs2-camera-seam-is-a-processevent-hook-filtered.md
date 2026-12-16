# 2026-07-29 - the BS2 camera seam is a ProcessEvent hook filtered to the PlayerCalcView UFunction, learned via a FindFunctionChecked hook

**2026-07-29 (session 24, M10): the BS2 camera seam is a ProcessEvent hook filtered to
the PlayerCalcView UFunction, learned via a FindFunctionChecked hook.** BS1's seam
(hook the compiler-generated event thunk) is DEAD on BS2: the thunk exists and
resolves, but the 16-minutes-earlier build inlined the event dispatch at every call
site - zero static callers (offline caller census; full trace in
docs/bioshock2/ENGINE_NOTES.md). Chosen shape: hook `UObject::FindFunctionChecked` to
learn the PlayerCalcView `UFunction*` by comparing the FName index against the
scan-derived cached-index global (zero UObject-layout assumptions), and hook the outer
`UObject::ProcessEvent` (resolved through the controller vtable slot 3 stub chain,
prologue-gated) to mutate the param block after the original returns. Rejected:
hooking the dead thunk (unknown signature - a mismatched detour is a stack-corruption
hazard); hooking individual inlined callers (35 sites, unknown signatures); naked
counting probes (a diagnosis tool, not a seam). Costs accepted: every script event in
the game crosses the detour (pre-filter work is two pointer compares), and the seam is
one hop more indirect than BS1's. Benefit banked: the pair generalizes - any script
event on any object is now hookable by name on BS2, which BS1 never got.
