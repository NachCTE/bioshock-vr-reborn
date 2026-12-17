# F10 panel driven by the controller

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::overlay::set_pad_drive(true)`

**Core default:** panel is mouse and keyboard; nothing injected

**Why it might not transfer:** The ray-as-cursor maths is game-agnostic, but it is only *reachable* on a game whose chord opens the panel (above), and it composes with the RT/right-stick swallow already listed in the row below. Low risk, entirely untested on the other two.
