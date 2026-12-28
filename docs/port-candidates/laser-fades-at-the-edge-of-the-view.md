# The laser and the reticle fade at the edge of the view (2026-12-28)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `lc.opacity = loadout::EndInView::opacity(...)` before the adapter hands its laser over (`bioshock1r/aim.cpp`), and the same field of the aim dot

**Core default:** **1**, solid (`LaserConfig::opacity` and `AimDotConfig::opacity` in `openxr_runtime.h`)

**What it does:** The adapter gives each laser and dot an opacity, from 1 (solid) to 0 (gone).
BS1 lowers it as the ray's end nears the edge of the drawn view and shows nothing past it.

**Why it might not transfer:** The adapter has to know where its ray ends, and BS1 takes that from its engine trace.
The rule itself (`EndInView` in `bioshock1r/hand_loadout.h`) has no engine reads, so it can be copied.
