# 2026-12-30 - Hand stabilization filters the controller pose, off by default

A tester found that hand tremor shakes the F10 panel while it is dragged, and suggested general stabilization (issue #372).

General stabilization is offered as a setting: a one-euro filter (`src/core/util/one_euro.h`) on both controllers' grip and aim poses, where core locates them.
Every consumer reads the filtered pose, so the drawn hand, the weapon, the aim ray, the laser and the menu pointer stay together.
It is off unless a game calls `set_hand_smoothing`; BS1 offers it in F10 > Hands > Steadiness as a toggle and a strength from 0 to 1.
The strength sets the cutoff of a resting hand, 8 Hz down to 0.5 Hz; the speed terms (30 Hz per m/s, 4 Hz per rad/s) are first values that need a headset pass.

The F10 drag is steadied even with the setting off, because moving a panel does not suffer from a little delay.
With the setting on the drag adds no second filter.

Rejected: smoothing only the aim and the pointer, which separates the laser from the gun.
Rejected: filtering inside the BS1 adapter, which misses the menu pointer and the panel drag and touches many places.

Cost: some delay.
Swing to attack reads the filtered pose too; a swing is fast enough to pass nearly unchanged in the math, and that needs a headset check.
