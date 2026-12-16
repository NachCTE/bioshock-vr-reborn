# 2026-08-23 (session 64) - never write the field the engine is steering by

A scripted forced move steers the player by `Controller.Rotation`. The M7.5 body
transfer writes that same field every frame so the pawn's yaw follows the head.
The two had never met, because until s64 the head drive did not run during
scripted scenes - part 2's `PausePC.swf` fix changed that deliberately, to let
the player look around, and switched the transfer on inside scenes as a side
effect nobody costed. Headset result: look around during a scene and you land
"way off"; hold still and you land exactly right.

The transfer now stands down for `scripted_window() || bathysphere()`. The held
window is used rather than the raw `forced_move()` because BRVR threw a landing
3.7 m by letting an equivalent predicate break mid-scene.

**Two rules came out of it, and the second is the one with teeth:**

- **A feature that removes a gate is also a feature that arms everything that
  gate was incidentally holding off.** The PausePC fix was reviewed as "the head
  drive now runs during scenes". What it actually did was set `vrDriving` true
  inside scenes, and `vrDriving` is a precondition for machinery in three other
  files. Enumerate the consumers of a flag before flipping the flag.
- **The mod may steer the player, or the game may, and never both at once.**
