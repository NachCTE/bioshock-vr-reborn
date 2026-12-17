# F10 "D-pad modifier" controls (added 2026-08-22)

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `xinput_bridge.cpp`

**Risk to BS2 / Infinite:** The panel now offers the five BRVR modes to every game. BS2 and Infinite default to the legacy heuristic and are unaffected until someone picks a mode - but the control is now reachable, so a mode CAN be selected on an untested game. It logs what it did.
