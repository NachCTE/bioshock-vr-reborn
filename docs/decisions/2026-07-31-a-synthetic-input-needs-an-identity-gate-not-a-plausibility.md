# 2026-07-31 - a synthetic input needs an identity gate, not a plausibility gate

**2026-07-31 (session 31): a synthetic input needs an identity gate, not a plausibility gate.**
A swing composes a full right trigger, and RT with a gun in hand is a SHOT. The gate is
therefore the equipped holdable's class name (`aim::weapon_key_is("Wrench")`, reusing the
per-weapon profile key rather than resolving the holdable a second time), never a heuristic
like "the hand is moving like melee". Everything else about the gesture is a comfort tuning
knob; that one line is the safety property, and it is the first thing the flat checklist tests.
