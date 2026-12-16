# 2026-08-23 - the arm hide was written against a falsified mechanism

Removed, not left in place. It hid the rig with the hands actor's DrawScale,
which is BRVR's mechanism and correct there - but this repo measured **rig-actor
DrawScale as geometry-inert** in session 63 (ENGINE_NOTES: "rig-actor DrawScale
does not size geometry; weapon-actor DrawScale does"), which is why the arms did
not hide during the balcony sequence. The port contradicted this tree's own
measurement, which is the exact failure the "never copy a number across without
re-deriving it" rule exists to prevent, and the finding was already written down
in this repo one session earlier.

The mechanism that DOES work here is the bone-cluster collapse `hide_inactive`
uses - but its reference capture and restore both live inside `drive()`, which
the new "the engine owns your hands" gate deliberately stops calling during a
scene. So the hide needs either a collapse path that survives without the drive,
or a restore hoisted out of it the way session 29 hoisted the sleeve latch. That
is real work and it is queued rather than bodged.
