# 2026-07-25 - Aim seam: hook implementations, and let the engine keep its spread

**2026-07-25 - Aim seam: hook implementations, and let the engine keep its spread.** Three
findings shaped M6. (1) The engine ships a readable symbol table for name-based natives
(registration string `int<Class>exec<Func>` -> `.data` entry -> impl pointer), so
`pattern_scan::find_native_function` resolves aim symbols with no hardcoded addresses and no
prologue scanning - and dumping that table offline is now the first stop for any engine
question. (2) Those `exec` thunks are script-entry only: hooking all four aim thunks caught
ZERO calls while shooting, because C++ callers go straight to the implementation. The shipped
seams are therefore the implementations, resolved via the RTTI-derived vtable slot (weapon) or
a prologue-checked RVA (ability). (3) Substituting at `GetPerfectFireStart` rather than at the
spread function keeps per-weapon accuracy: the engine applies `ApplyAimError` to our direction
afterwards, so a shotgun still spreads. Substitution is value-driven (each out-param the
engine filled with a position gets the hand's origin, each direction gets the hand's
direction, zeros are left alone) because the same function's out-param order differs between
the two signatures. Ownership gates read the weapon's owning pawn / the ability's instigator
and compare against the AShockPlayer vtable - the same check the engine makes itself - so AI
fire keeps its own aim. Rejected: writing the pawn/controller Rotation field (it also drives
movement direction and pawn facing, and cannot give the two hands independent aim), and
hooking `APawn::GetViewDirection` (live-proven never called during a shot).
