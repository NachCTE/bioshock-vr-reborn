# 2026-07-30 - measuring first killed the fix we were about to build

**2026-07-30 (session 30): measuring first killed the fix we were about to build.** The
release-blocking wrench bug had a well-argued leading hypothesis - the wrench is an `AWeapon`,
our origin substitution moves its fire start, melee is a short trace - and a designed fix
behind two levers. Measured in-headset with the wrench equipped: the weapon seam took ZERO
calls and every ability-seam call was a plasmid. Melee reaches neither seam, so `vraim seam
weapon off`, `vraim origin off` and a melee carve-out in `substitute()` would all have done
exactly nothing. The measurement cost one read-only console command and one play session; the
fix would have cost a build, an in-headset round, and a false belief that the bug was closed.
The corollary that made it cheap: `vraim probe on` + `vraim off` installs the hooks with
substitution refused, so the diagnostic run cannot change the behaviour it is measuring. Any
future "is this seam involved at all" question should start there. Note the one trap - VR
PRESET 1 re-arms `aim on` and `origin on`, so read-only mode has to be re-armed after a preset
press.
