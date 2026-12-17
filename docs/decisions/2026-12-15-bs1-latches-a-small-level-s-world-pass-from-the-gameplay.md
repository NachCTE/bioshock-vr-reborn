# 2026-12-15: BS1 latches a small level's world pass from the gameplay view

A level with fewer than 32 depth-tested draws never reaches a confident interval, so the identity latch has nothing to remember.
The one-room test map `VRTest`, entered with `-loadmap`, drew 25 and stayed on the flat screen until a splicer came into view.
The BS1 camera now reports each gameplay CalcView with no menu up, and while that report is fresh and nothing is latched, the end-of-interval verdict latches the busiest target as the world.
A lower threshold was rejected: as the s65 note says, any number has a wall behind it somewhere.
A load or a menu stops the reports (no CalcView, or a panel up), so a loading screen still goes to the flat screen.
In a retail level the 32-draw rule is met first and nothing is seeded.
