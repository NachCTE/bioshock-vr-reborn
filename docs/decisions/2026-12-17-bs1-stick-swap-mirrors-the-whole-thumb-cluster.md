# 2026-12-17 - The stick swap mirrors each stick with its click and thumbrest

Issue #76 asks for a left-handed option to walk with the right stick and turn with the left.
The XR composer swaps the whole thumb cluster: the stick, its click and its thumbrest are read from the other controller.
The swap happens where the composer reads the actions, so the game, the F10 panel, the hand dial and the recorder all see an ordinary pad.
Every existing stick setting keeps its meaning with left read as the walking side and right as the turning side.
That keeps the one hard rule of the ammo modifier true by construction: a thumbrest modifier stays on the other hand from the stick it modifies.

Rejected: swapping the two axes alone.
The ammo select reads the turning stick, so it would land under the walking thumb, and the R3 jump would move to the stick that turns.
Each of those would need its own fix, and a thumbrest modifier could end up on the same hand as its stick.

Rejected: a second set of settings named by physical side.
It doubles the F10 rows for one option; a note under Controller shortcuts says how to read left and right instead.

The button icons and the controls screen (`button_icons.cpp`) mirror with the swap, so a prompt shows the controller the hand actually touches.
The swap is off by default and only BS1 sets it (`docs/port-candidates/stick-swap.md`).
