# Hands stopped at walls (2026-12-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_hand_offset(hand, d)` each frame from the adapter, which reads the controller with `get_hand_pose_raw` (BS1: `bioshock1r/hand_contact.cpp`)

**Core default:** zero: the controller as it is

**Why it might not transfer:** The offset is game-agnostic; the line check behind it is not. BS1 calls its level's SingleLineCheck through a vtable slot (patterns.h). BS2 must derive its own, and Infinite (UE3) has a different trace API altogether.
