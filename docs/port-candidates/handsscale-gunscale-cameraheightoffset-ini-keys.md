# `HandsScale` / `GunScale` / `CameraHeightOffset` ini keys

Kind: BS1-only work that BS2 and Infinite would have to reimplement.

**BS1 location:** `bioshock1r_adapter.cpp`

**Notes for a port:** The reader is ~30 lines of `GetPrivateProfile*`. BS2 and Infinite read their own `BioshockVR.ini` from their own data dirs, so the keys can carry the same names without collision.
