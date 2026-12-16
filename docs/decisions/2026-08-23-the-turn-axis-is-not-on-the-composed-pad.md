# 2026-08-23 (session 64) - the turn axis is not on the composed pad

The gameplay rotation freeze shipped fixed and was still wrong in a way worth
recording, because the reasoning that produced it was sound at every step.

It excludes itself while the player is turning, which is what lets it hold the
game's rotation back without touching the stick. It read that stick from
`last_composed_sticks()` - the value the game is about to receive - which is the
obvious place and the wrong one. **Anything that claims the turn axis zeroes it
there**: snap turn sets `out.rx = 0` outright and keeps the step for itself, and
the F10 overlay zeroes it so scrolling a menu does not spin the view.

So "is the player turning?" answered NO permanently, the freeze absorbed the
player's own turn along with the game's, and the view could not be turned at all.
Reported as *"the view is fixed and turning the camera does nothing, like how the
cutscenes were before this fix"* - the user recognising the symptom of a
different bug, which is what made it findable.

**Read intent from `last_xr_pad()`, not from the composed pad.** The composed pad
answers "what will the game do"; a comfort filter is asking "what did the player
ask for", and those differ by design wherever the mod claims an axis.
