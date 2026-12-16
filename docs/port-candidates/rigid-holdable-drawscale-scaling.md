# Rigid-holdable DrawScale scaling

Kind: BS1-only work that BS2 and Infinite would have to reimplement.

**BS1 location:** `bioshock1r/bones.cpp`, the `ds_*` lane

**Notes for a port:** Headset-confirmed on BS1 2026-08-22: the WEAPON actor's `DrawScale` (+0x2AC) sizes geometry, the RIG actor's does not. **The offset and the dirty protocol are BS1's own** - derive them fresh for BS2, and Infinite is UE3, where the shape itself is suspect. BS2's melee weapons may not even be rigid.
