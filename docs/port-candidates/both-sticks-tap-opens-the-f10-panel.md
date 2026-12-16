# Both-sticks TAP opens the F10 panel

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_chord_tap_opens_panel(true)`

**Core default:** one recenter on the chord's rising edge, instantly

**Why it might not transfer:** Adopt it **with** the panel pad drive below or not at all: a tap that opens a panel you cannot then click is worse than no tap. It also delays recenter by `kChordHoldMs` (600 ms), which is a real change to the one gesture that has to work when the view is already wrong.
