# 2026-07-28 - per-weapon profiles are a SWAP LAYER over the existing R-hand atomics, not a lookup at ray build

**2026-07-28 (session 21): per-weapon profiles are a SWAP LAYER over the
existing R-hand atomics, not a lookup at ray build.** The alternative
(resolving `profile(weaponKey)` inside the hot ray/laser/model paths) would
have threaded weapon identity through three modules and made the laser
publish depend on a map lookup. Instead the six R-hand atomics stay the
single live truth every consumer already reads; the profile layer only
stashes them on a weapon-key change and re-loads the new key's values
(seeded from current on first sight). Consequences the design accepts: the
map lags the atomics between switches (stash points: switch + save), and
anything that overwrites the R atomics wholesale must re-apply the active
profile afterwards - which is exactly the preset-tail
`aim::reapply_weapon_profile()` hook (the flat-caught clobber). Same-frame
consistency is free because swap and consumers all run in the CalcView
tail on the game thread.
