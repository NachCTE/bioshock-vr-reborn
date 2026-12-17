# 2026-08-23 (session 64) - two mods, two routes to head-relative walking

Ported BRVR's `WalkDriftProbe` and it settled a question two sessions of theory
had not. On all 25 samples of a normal walking run: `pub -0.0`, and
`camYaw == pawnYaw`.

**The head-relative stick-rotation lane is inert here.** The body transfer keeps
the pawn's yaw under the camera, so the angle the composer would rotate the stick
by is always zero. BRVR does the opposite: it never writes the aim field and
redirects walking purely by rotating the stick, on the identity
`walk = aimFieldYaw + stickAngle + R` - which leaves aim, the weapon trace and
forced-move sequences untouched by construction.

Neither route is wrong, and this is not a call to switch: the field write is what
makes the *body* follow the head, which the stick rotation cannot do. But the
cost is now known and paid once - the scripted-landing gate above exists only
because we write the field.

It also retires a red herring: **`moveYawSign` scales a value that is almost
always zero**, so flipping it in a headset changes nothing. That is the expected
result and says nothing about whether the sign is right.
