# 2026-07-31 - Core's `decode_ray_block` shape does not generalise past Vengeance, and the replacement is offline-first

**2026-07-31 (session 36) · Core's `decode_ray_block` shape does not generalise past Vengeance,
and the replacement is offline-first.** The `(2tanH, 0, -tanH, 0, 0, -2tanV, tanV)` helper is a
BioShock 1 and 2 fact. UE3 hands the shader a 4x4, so `decode-framedump.ps1 -ScanMatrix` recovers
the tangents from column norms (`tanH = |c3|/|c0|`), where the object scale cancels and a
per-object constant buffer is therefore usable. A live equivalent inside `hud_capture` is
deliberately NOT built yet: it would be core machinery with no consumer until the Infinite offset
is actually known. Revisit at I5.
