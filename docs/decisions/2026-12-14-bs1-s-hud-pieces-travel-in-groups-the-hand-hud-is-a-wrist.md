# 2026-12-14: BS1's HUD pieces travel in groups; the hand HUD is a wrist watch

Pieces near the panel's edges (the spread, four corners) and pieces sent to a hand travel as one quad per group,
copied into the strip with the panel's layout kept. Interlocking art (the health and EVE gauges share one bitmap)
then needs no carving, and a group spends one layer however many pieces it holds. A group owns whatever it overlaps
of the centre pieces, so the ammo or plasmid name stays whole; a long subtitle can lose its left tip to it. Group
boxes get a margin, because the art runs past the measured rectangles.

The watch sits on the wrist in grip space (OpenXR: the back of the hand is -X on the left, +X on the right). It
follows a forearm axis from a two-bone arm estimated off the head in the planner, not the drawn arm's own solve,
which lives in game space on the game thread. That is close enough that bending the wrist does not move the watch.
It shows only from its own side. Each hand has its own placement: three moves and three turns in the panel's frame.
