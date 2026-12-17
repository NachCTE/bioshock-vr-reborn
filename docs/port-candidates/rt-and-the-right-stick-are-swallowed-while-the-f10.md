# RT and the right stick are swallowed while the F10 panel is open

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `xinput_bridge.cpp` `compose_synthetic`

**Risk to BS2 / Infinite:** Applies to all three games. Trigger = click, right stick = scroll, and only while the panel is visible - the cost is "you cannot shoot or turn with the menu open". The left stick stays live. Harmless in principle; untested on BS2/Infinite.
