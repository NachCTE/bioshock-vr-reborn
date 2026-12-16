# 2026-10-25: the BS1 reticle finds its distance in the eye's depth, not a trace

The sibling mods place the reticle by the engine's ray trace. BS1 cannot call its trace. The temporal pipeline
already makes each fresh eye's linear view depth with the viewmodel masked, so a 2-thread compute shader marches
the reticle rays through it and the CPU reads the hit back a frame or two later (no stall). The look is BO3 Zombies
VR's shipped aim aid: white at 90 %, 5 mrad, on a dark rim.
