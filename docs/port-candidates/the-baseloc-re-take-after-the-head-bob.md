# The `baseLoc` re-take after the head-bob substitution

Kind: BS1-only work that BS2 and Infinite would have to reimplement.

**BS1 location:** `bioshock1r/camera.cpp`

**Notes for a port:** The s63 gun-bob fix. Any game that adopts the head-bob removal above inherits this bug the moment it does - the viewmodel and the aim ray are built on a snapshot taken BEFORE the substitution. Port the fix in the same change, not after.
