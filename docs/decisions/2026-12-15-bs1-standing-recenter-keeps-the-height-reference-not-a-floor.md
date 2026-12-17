# 2026-12-15: BS1 standing recenter keeps the height reference, not a floor

A standing recenter (F10 Recenter mode, Standing) zeroes the head's yaw and level position and keeps the height of the recenter pose.
The player's real ducking and kneeling then move the view 1:1, and turning back to the room's front never re-zeroes the height.
The mod still uses only the LOCAL reference space, so the aim, body and hand calibration that sits on that pose pipeline is unchanged.
A floor-referenced space (`LOCAL_FLOOR` or `STAGE`) would know the player's real height, but it would touch every consumer of the head pose.
The height is set by the first recenter of a session and by the first recenter after Standing is chosen, so the player stands up and presses Recenter once.
Seated stays the default and keeps the old behaviour: every recenter also sets the height.
