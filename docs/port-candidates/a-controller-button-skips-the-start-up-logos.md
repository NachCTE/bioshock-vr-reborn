# A controller button skips the start-up logos (2026-12-13)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_intro_skip_enter(true)` in the adapter's `init()`; it turns itself off the first time vrinput goes on

**Core default:** off: only the keyboard skips the logos

**Why it might not transfer:** BS1 opts in because its logos play before the game takes a pad, and only a key skips them. Until vrinput first goes on, a face button, menu or trigger press is sent as Enter, held 100 ms (the game polls the key and misses a tap), and only while the game window has the focus. Another game needs this only if its logos also ignore the pad and skip on Enter; check both first. Simulator-tested on BS1.
