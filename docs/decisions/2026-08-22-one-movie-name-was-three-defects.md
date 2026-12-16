# 2026-08-22 (session 64 part 2) - one movie name was three defects

Three separately-reported problems from one headset run turned out to be two
causes, and finding that out cost less than fixing any one of them would have.

**`PausePC.swf` is on the playing-movie stack for the whole of a bathysphere ride
and every scripted scene**, not only at the pause menu. `screens::panel_screen_up()`
matched it, that fed `publish_ui_pause(true)`, and `uiPaused` is an unconditional
term in core's `wantCine` - so the cinematic quad engaged. The user saw two
things and reported them as unrelated: the ride rendering on a head-locked square
with black behind it, and the head being completely dead during scripted scenes.
The second follows from the first because `cinematic_active()` also gates the
head drive. **Same cause, and the quad drops in the same millisecond as
`bathysphere off`, which is what made it findable.**

Two plausible co-causes were ruled out rather than assumed, and both would have
sent the fix somewhere useless: `g_cineStereo` already defaults **true** so the
FOV-mismatch term contributes nothing even though the mismatch is real (80
rendered against 100 claimed), and `screen-only` engaged five seconds *after* the
quad, making it downstream rather than a trigger.

**The fix is a gate, not a new mechanism**: a panel screen counts as a UI pause
only when no scripted window and no bathysphere ride is running. It is narrow by
construction - at a real pause menu neither signal is set - and it is only
possible at all because part 1's signals exist. This is the first thing those
signals bought.

**RETRACTION of part 1's "FreezeGameplayRotation is redundant here".** That call
rested on a correct measurement (the head drive overwrites `rot->pitch` and
`rot->roll` absolutely) and an incomplete conclusion: yaw is not overwritten, it
is composed as `gameYawUnits + residualUnits`, so everything the game puts into
yaw reaches the view. The user reported exactly that - screenshake from world
events and being panned onto groups of enemies - and it is now built.

The lesson is worth more than the feature: **"two of the three axes are already
discarded" is not "the feature is redundant".** The one surviving axis was the
one the complaint was about. A per-axis audit owes a per-axis conclusion, and
this one stopped a step early.

**The freeze absorbs the delta rather than clamping the value**, so the view
declines to be turned instead of snapping back to a held heading. It is
camera-only by the user's explicit choice: aim and body still turn with the game,
so the crosshair can sit off centre after a large shake. The alternative -
steering the body to match - would write the aim field during events the game may
be steering, which is BRVR's graves 12 and 13, and was rejected as a bigger risk
than the symptom. The offset is bounded at 60 degrees and logs if it gets there,
because an unbounded offset is an unbounded divergence between where you are
looking and where the pawn is facing.

**The both-edges rule arrived through a third door.** BRVR's rule is that a
reference latched inside a scripted window must be dropped on both edges, or the
second scene of a session differences against a value left from the end of the
first. Here there is an additional gap BRVR did not have: the freeze filter only
runs while the head drive runs, so a menu or a cutscene stops calling it
entirely, and the yaw it would difference against on the way out is from before
the scene. Absorbing that would swallow the whole turn the scene just made. The
filter re-arms whenever more than 250 ms has passed since its last call - dt is
the only witness available that it was not being called at all.
