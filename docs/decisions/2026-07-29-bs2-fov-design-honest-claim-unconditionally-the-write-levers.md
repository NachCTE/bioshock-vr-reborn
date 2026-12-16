# 2026-07-29 - BS2 FOV design - honest claim unconditionally, the write levers gated and default OFF, and NO foreground machinery

**2026-07-29 (session 25, M10): BS2 FOV design - honest claim unconditionally, the
write levers gated and default OFF, and NO foreground machinery.** Readback: every
CalcView reads `UShockUserSettings+0x4C` into `vr::set_rendered_hfov`; a missing
object claims 0, core's explicit "no readback" signal (falls back to the headset
target - bit-identical to pre-readback behavior, so the bring-up path never
regresses). Write: BS1's write-block shape (`vrfov` forced-headset wants strict
gameplay AND an actively driving HMD; `gfov` manual wants strict gameplay; one-shot
save/restore of the user's option), but the CalcView-silent stale-restore ticks from
the ProcessEvent detour (gate: one bool read every 64th event) because BS2 has no
scenedraw hook. Both levers DEFAULT OFF per the every-lever-off rule. The native-path
check came FIRST per the s24 directive and returned the decisive verdict: poking the
option re-lensed the drill viewmodel WITH the world (screenshots, ENGINE_NOTES) - so
fovA/fovB/kFgEyeComp/vrfgfov stay unported, and BS2's FOV milestone is readback +
write + nothing else.
