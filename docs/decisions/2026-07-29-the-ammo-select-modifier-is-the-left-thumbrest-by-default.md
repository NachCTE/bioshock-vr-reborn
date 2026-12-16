# 2026-07-29 - the ammo-select modifier is the LEFT thumbrest by default, with an automatic click fallback

**2026-07-29 (session 23): the ammo-select modifier is the LEFT thumbrest by default,
with an automatic click fallback.** A thumbrest modifier is necessarily cross-hand -
a thumb cannot rest on the pad and push the stick beside it - so the modifier is the
LEFT pad while the slot directions stay on the RIGHT stick, leaving existing muscle
memory intact. Two consequences the design handles explicitly: (1) a thumb PARKED on
the pad is not a deliberate gesture, so in thumbrest mode turn is suppressed only
while the stick is actually pushed past the select threshold, not for the whole rest;
(2) not every controller has a thumbrest (Pico has none; some SteamVR setups do not
report one), so the stick click keeps working until a real thumbrest touch is
observed, after which the mapping is exactly what was chosen. Overlay combo
"Ammo-select modifier" and `vrinput ammomod click|thumbrest|both` switch it.
