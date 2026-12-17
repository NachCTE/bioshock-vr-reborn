# 2026-07-23 - xinput1_3.dll proxy shim + separate bioshockvr.dll

**2026-07-23 · xinput1_3.dll proxy shim + separate bioshockvr.dll.** Proxy is proven on this
exact exe (itsloopyo). dxgi/d3d11 proxies are KnownDLLs-risky; dinput8 is the documented
fallback. Owning XInputGetState gives the synthetic-gamepad lane for free. Two DLLs so the
fat module iterates without touching the shim.
