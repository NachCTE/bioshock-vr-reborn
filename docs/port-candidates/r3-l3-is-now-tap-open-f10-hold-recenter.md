# R3+L3 is now TAP = open F10, HOLD = recenter

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_input.cpp`, the chord block

**Risk to BS2 / Infinite:** **A behaviour change BS2 and Infinite never opted into.** All three drain `take_recenter_chord()` (`bioshock2r/camera.cpp:2419`, `bioshockinf/camera.cpp:1551`), and a TAP used to recenter - it now opens the panel instead, with recenter moved to a ~600 ms hold. Nothing becomes unreachable, but the muscle memory changes. Splitting it per game would need a third routing rule for one gesture; revisit only if a tester objects.
