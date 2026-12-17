# 2026-10-11: BS1 opts into a separate native F10 composition layer

`overlay::set_separate_layer(true)` is additive and off by default; only BS1 enables it.
The ImGui canvas uses OpenXR's recommended eye dimensions independently of the game render
and temporal output. `layer_texture()` supplies its premultiplied-alpha texture to an
independent head-locked XR quad, submitted last at the HUD depth. Its extent follows the
headset FOV. The controller origin and direction intersect that same finite-depth plane
in head coordinates, then map into canvas pixels. A later `draw_mirror()` draws the same
ImGui data at backbuffer scale after every eye consumer and the desktop HUD composition.
Both native and mirror draws preserve all OM targets; game resize drops only backbuffer
references and the native canvas is reusable. Session/swapchain teardown releases the XR
overlay swapchain. Existing adapters keep their prior path. BS1 temporal processing no
longer reads panel visibility: DLSS, TAA, source validity and AFW history continue normally.
The layer does not join the background pace-feed snapshot, which already retains only
the base game layer while the headset is unfocused.
