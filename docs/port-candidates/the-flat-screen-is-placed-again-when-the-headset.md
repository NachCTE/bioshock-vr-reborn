# The flat screen is placed again when the headset first takes focus (2026-12-13)

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_runtime.cpp` `pump_events`, the first `XR_SESSION_STATE_FOCUSED`

**Risk to BS2 / Infinite:** All three games. The anchor was set while the headset still showed something else, so the screen sat wherever the player looked then; it is now dropped once and set again from the first focused pose. Only the first focus does this, so a later focus loss (dashboard, headset off) keeps the screen where it is. Untested on BS2/Infinite.
