# `TurnAxisMax` / turn-curve shaping

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_input.cpp`

**Risk to BS2 / Infinite:** Derived from BS1's turn-rate cliff (0.98 -> ~105 deg/s, 1.00 -> ~200). **BS2 and Infinite have their own sensitivity curves and the cliff may sit elsewhere or not exist** - re-measure before trusting the cap.
