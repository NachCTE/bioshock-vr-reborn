# Head-bob / landing-dip / damage-shake removal

Kind: BS1-only work that BS2 and Infinite would have to reimplement.

**BS1 location:** `bioshock1r/camera.cpp`, gated on `g_killHeadBob`

**Notes for a port:** Substitutes `Pawn.Location + eyeHeight` for the camera origin. **Depends on BS1's `+0x550` eye-height field being STATIC** (measured: spread 0.00). Re-measure the equivalent field before assuming the same trick works.
