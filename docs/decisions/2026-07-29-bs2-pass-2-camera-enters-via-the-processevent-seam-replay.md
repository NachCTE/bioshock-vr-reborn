# 2026-07-29 - BS2 pass-2 camera enters via the ProcessEvent seam replay, and commands can never execute mid-Draw

**2026-07-29 (session 26, M10): BS2 pass-2 camera enters via the ProcessEvent seam
replay, and commands can never execute mid-Draw.** The doubled Draw re-dispatches
PlayerCalcView exactly once (live: 2nd-pass hits == second calls, 655/655), so the
BS1 replay design transfers onto the ProcessEvent filter: the fn-match branch checks
`second_pass_for_current_thread` and runs `second_pass_replay` (cached pass-1 base +
+IPD/2, absolute writes = idempotent, no telemetry/drive/FOV/heartbeat side effects,
and no `g_lastCalcViewMs` update so staleness keeps meaning "the NORMAL pass went
silent") instead of `calcview_tail`. Hardening the BS1 shape improved on it: the
command poller and FOV stale-restore now defer while `inside_hooked_call()` holds
(BS1 polls from inside the hooked build; on BS2 a `vtscan` landing mid-Draw would
freeze the pair and a hook toggle mid-Draw would be UB - the deferred tick lands
milliseconds later given ProcessEvent traffic), and the overlay's vrstereo checkbox
posts a request that the same outside-hooked-calls lane applies (also the only lane
that works at BS2's menu, which never runs PlayerCalcView).
