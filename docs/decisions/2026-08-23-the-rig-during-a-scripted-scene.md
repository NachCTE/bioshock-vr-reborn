# 2026-08-23 (session 64) - the rig during a scripted scene

Two halves of one idea, both defaulted ON after a headset session.

**The engine owns your hands.** A scripted scene now joins the session-29
cinematic gate: the controller stops driving the bone cluster and `bones::release`
hands the skeleton back, so the authored animation plays and the rig cannot be
dragged around mid-scene.

**The rig hides while a scene has nothing for your hands to do** - i.e. while
`scripted_window()` is open and `scripted_anim()` is false, which is exactly the
forced-move phase where the game is walking you into position - and comes back
the instant an animation starts, because that animation is what you are meant to
be watching.

**Hidden by the actor's DrawScale, never by collapsing bones.** BRVR's reason
transfers exactly: this file clears the skeleton's dirty byte so the engine does
not re-evaluate over our writes, so a collapse would freeze the very bone array
anything watching the rig would need to read. DrawScale leaves the array alone.
It never writes exact zero either - the attach path inverse-decomposes chain
scale, the same division that makes bone 43 untouchable.

**This is cheaper here than in BRVR, and the reason is the signal.** BRVR had to
infer "is an animation playing" from rig MOTION (`ArmHide_HandMotion`, with a
threshold and a 4-second hold) because its own `CurrentlyExecutingScriptedHand-
AnimationSequence` flag never locked. Ours locked on the first run, so the gate
is the flag itself and there is no threshold to tune.

The unhide is applied ABOVE the gate's early return, deliberately. Session 29's
collapsed-hand bug was precisely a restore living inside code the gate had
already skipped, and the same shape would have left the arms hidden for the rest
of a scene.
