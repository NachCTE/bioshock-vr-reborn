# 2026-08-23 - the freeze inverted head look, and the body transfer is why

*"Looking left and right is inverted, but up and down is correct when looking."*
The asymmetry is the whole diagnosis: `body::on_calcview` only ever transfers
YAW.

The M7.5 body transfer steers the pawn to follow your head, which moves the
ENGINE's yaw by that amount. One frame later the rotation freeze sees the engine
yaw move while the stick is centred, cannot tell it from the game turning you,
and absorbs it - cancelling exactly the amount the body had just followed. Turn
your head left, the view slides right. Pitch is untouched because the body never
transfers pitch.

`body::on_calcview` already returns the exact integer it took - the same value
`g_recenterYawUnits` absorbs, which is what makes that invariant a theorem rather
than a tolerance. `scripted::note_body_yaw(moved)` now feeds the freeze the same
integer, and it subtracts it from the delta before deciding what the game
injected. Exact both ways, nothing left over.

**The shape to remember:** a filter that classifies engine state as "the game did
this" must be told about every change the MOD itself caused, or it will fight its
own machinery.
