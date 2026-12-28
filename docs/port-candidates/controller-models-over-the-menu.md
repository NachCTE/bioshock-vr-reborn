# Controller models over the menu (2026-12-14)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** rides on `bvr::vr::request_menu_pointer(hand)`: the held controllers are drawn only while the menu pointer is requested without a drawn hand's ray

**Core default:** no models

**Why it might not transfer:** `core/vr/controller_models.cpp` takes the models from the runtime (`XR_EXT_interaction_render_model`), so nothing is game-specific. The instance enables the three render-model extensions whenever the runtime offers them, in every game; only the drawing waits for the pointer.
