# 2026-08-23 - the walk direction owes the same yaw the camera got

Reported alongside the arms: "the walking direction is now going to the wrong
place", appearing the moment the rotation freeze became a default.

`publish_move_yaw_offset` rotates the movement stick by the head-vs-body error,
`residual - moved`, so stick-forward tracks where you are looking. The freeze and
the scripted-scene turn both move the CAMERA away from the pawn without moving
the pawn - that is the whole point of camera-only - so the true camera-to-pawn
angle became `residual - moved + yaw_adjust` and the published value was short by
exactly the freeze offset. The view looked one way and the walk went another.

Fixed by adding the same integer the camera was adjusted by, so the two cannot
drift apart by construction.

**The general shape, and it is the third time this session:** a camera-only
adjustment is never only a camera adjustment. Everything derived from the
camera-to-pawn relationship - the movement stick here, the aim ray, the
viewmodel - owes the same term. Enumerate those consumers when adding one.
