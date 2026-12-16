# 2026-10-25: BS1 hands hold slots; a cast is run once per hand that asked

The owner's plan is mix-and-match: any weapon or plasmid in either hand, the same or mixed, each hand with its own
wheel. The engine holds one hand item at a time. `hand_loadout.h` (pure, host-tested) is the layer between: per
PHYSICAL hand a slot (empty, a weapon, a plasmid, with its profile key), and a trigger router that feeds each slot's
trigger to the game's matching fire trigger and latches each plasmid hand's pull, because the cast arrives later
from an anim notify. The cast seam (`UAttackAbility::InitiateDamage`) then runs the cast once per hand in the plan,
aiming each along its own hand's ray. Step one fills the slots by rule (dual-wielded plasmids: the right hand holds
the plasmid in hand too); the wheels will fill them instead, and the router and the per-hand cast stay as they
are. Rejected: casting a second time on every cast (the right hand could not cast alone, and the game's own
scripted casts would double); a second ability actor (the game has one ability slot, `Hands +0x454`).
