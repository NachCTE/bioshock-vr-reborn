# 2026-07-31 - The game-thread command pump holds a LEASE, not an eviction

**2026-07-31 (session 36) · The game-thread command pump holds a LEASE, not an eviction.**
Session 35 made `poll_from_game_thread` silence the Present pump permanently, on the reasoning
that a resume-on-stall rule would hand the render thread a dispatch exactly during a load, "the
worst moment available". That hazard is real, but it was stated too broadly: what must not happen
during a load is an *engine-touching* dispatch, not any dispatch at all. As written, an adapter
whose hook went quiet (level load, Scaleform menu, scripted camera) lost its command surface
entirely, with no log line saying so and no way back. The pump now resumes after a 3 s lease in a
**degraded** mode that refuses `mempoke*`/`pokeaddr*`/`memrestore` and dispatches everything else,
and the game thread reclaims it on its next call. This also made the handover testable on demand,
which the original was not. Inert for BS1/BS2 by construction: neither includes
`core/framework/command.h`.
