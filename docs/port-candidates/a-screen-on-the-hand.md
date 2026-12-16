# A screen on the hand (2026-12-15)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_hand_screen({true, hand, {x, y, z}, sizeM, halfFovDeg})` each frame the screen should show (BS1: `research_camera.cpp`)

**Core default:** off

**Why it might not transfer:** Two quad layers on the hand's aim pose: the left eye's image inside a cone along the aim, and a framed ring over it. BS1 uses it for the research camera. It is a crop of the eye image, so it has the eye's parallax and shows only what the eye sees. Simulator-checked on BS1.
