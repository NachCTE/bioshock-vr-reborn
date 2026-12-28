# A new camera reference when the runtime moves LOCAL (2026-12-27)

Kind: core reports it to every game; only BS1 acts on it.

**Opt-in line:** compare `HeadPose::space` with the one the recenter was taken in, and recenter with the height when it changed (`bioshock1r/recenter_plan.h`, used in `bioshock1r/camera.cpp`)

**Core default:** the number is filled in for every live head pose, and nothing else changes

**Why it might not transfer:** BS2 and Infinite keep their own recenter reference in LOCAL, so a headset that connects during play should leave their camera about 1.6 m low too, but nobody has checked. Not headset-tested.
