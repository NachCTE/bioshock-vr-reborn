# 2026-07-30 - `PassThrough` was a verdict with no owner, so it is now measured rather than assumed

**2026-07-30 (session 30): `PassThrough` was a verdict with no owner, so it is now measured
rather than assumed.** The redirect binds our RTV through the ORIGINAL `OMSetRenderTargets`,
so `hud::on_setrt` never sees it and `g_curRt` keeps naming the game's target. The classifier
could therefore return "in frame" while the device had the HUD capture RT bound, and which
draws that happened to depends on batch ORDER, not on the classifier. `hud_capture.h` had
stated the contract in prose since session 19; session 30 turned it into per-reason pass and
STRANDED counters plus a one-shot `OMGetRenderTargets` check that proves the belief against
the device. The measurement then REFUTED the hypothesis it was built for - effect fills read
`effect=127010/0`, never stranded - while a positive control (`vrcine postfx size`) made the
same counter read 36140, proving it can fire. That combination, self-check plus positive
control, is what makes a negative result trustworthy; a zero from an instrument that has
never been seen to fire is not evidence of anything.
