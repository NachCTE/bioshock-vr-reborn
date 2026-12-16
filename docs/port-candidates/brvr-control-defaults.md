# BRVR control defaults (d-pad modifier 1, left stick selects, R3 jump)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_pad_brvr_defaults(true)`

**Core default:** the pre-s63 legacy heuristic

**Why it might not transfer:** The modifier choice is HARDWARE-dependent, not game-dependent (see `docs/CONTROLS.md`) - but which stick can be spared while selecting is not. On a game where the left stick is doing something else, flipping it is wrong.
