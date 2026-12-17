# 2026-08-22 (session 64) - where the game's rotation actually reaches the player

The queued next-step was two toggles: freeze injected rotation during gameplay,
and drop injected vertical rotation during scripted events. Reading the CalcView
body before building either changed what got built, and the measurement is worth
recording because it retires half the work rather than doing it.

**During ordinary VR gameplay the game's pitch and roll already never reach the
player.** `camera.cpp` overwrites `rot->pitch` and `rot->roll` *absolutely* from
the head, and writes yaw as `gameYaw + headResidual`. Screen shake, weapon kick
and the auto-pan toward enemies all arrive as those deltas - and two of the three
axes are discarded by construction. This fell out of the head drive long ago and
had never been written down, which is why BRVR's `FreezeGameplayRotation`
(exactly that feature, and a real win *there*) read as a gap here.

**What is left of it is a yaw latch**, which is the one axis that is genuinely
risky: yaw feeds `driveYawOffsetRad` into `body::on_calcview`, which steers the
pawn, and BRVR's graves 12 and 13 are both about that coupling. Small prize,
sharp edge. **Deliberately not ported**; if it is ever wanted, it needs its own
session and its own headset run, not a rider on this one.

**The authored rotation does reach the player in exactly one case: when the head
drive does not run at all**, and CalcView's rotator passes through untouched.
That is a scripted or cinematic camera taking the view. It is the case the
comfort complaint was actually about, and it is the only case
`apply_rotation_policy` touches - so the control reads "when the game takes the
camera, follow its rotation: both axes / horizontal only / neither".

**The scene term is not decoration.** A menu also stops the head drive. Gating on
the drive alone would latch a menu's framing and log on every inventory open, so
the policy additionally requires `cinematic_hold() || scripted_window()`.

**Pitch is held absolutely, not differenced.** An authored pitch slew is removed
entirely and the horizon stays where the shot opened, rather than the shot
drifting by whatever it accumulated before the policy engaged.

**One control that already existed got a panel entry rather than a rewrite.**
`cine_drive()` (off / authored / authored+look) has been implemented and
preset-saved as `cineDrive` since session 29 and has only ever been reachable
from the `vrcine drive` console command. Authored+look - the head adding a
look-around delta on top of an authored shot - is squarely this section's
subject, so it is surfaced in the same F10 group. This is the third time a
session has proposed building something the panel already had.
