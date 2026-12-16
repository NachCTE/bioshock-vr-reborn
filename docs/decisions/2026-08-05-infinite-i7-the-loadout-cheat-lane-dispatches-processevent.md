# 2026-08-05 - Infinite I7: the loadout/cheat lane dispatches ProcessEvent on the OWNING OBJECT; the console script-exec bridge is a recorded structural negative

**2026-08-05 (session 42) · Infinite I7: the loadout/cheat lane dispatches ProcessEvent on
the OWNING OBJECT; the console script-exec bridge is a recorded structural negative.**
Measured in a gameplay save: every script-side exec through ConsoleCommand is inert (god,
AllWeapons, behindview, viewmode - pixel-identical screenshots) while C++ handlers stay
proven; the give-family names do not exist in a full GNames dump; XCheatManager is never
instantiated (the PC carries only CheatClass at +0x344), so the entire CheatManager
vocabulary is structurally unreachable - not gated, absent. The design consequence: the
reflect lane grew `bsifields` (walk the latched PC's pointer fields, identify UObjects by
class name via the live-derived UObject::Name +0x18, hook-parameter objects only - never a
scan) and `bsicallat` (the bsicall gate stack against an explicit object), and grants go by
ProcessEvent on the pawn (AcquireWeapon wants a weapon object - the s43 seam). The
alternative - resurrecting the console bridge or constructing a CheatManager - was
declined: both mean building engine machinery the shipped game deliberately does not run.
