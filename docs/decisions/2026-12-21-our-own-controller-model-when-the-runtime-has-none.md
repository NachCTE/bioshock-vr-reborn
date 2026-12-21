# 2026-12-21 - our own controller model when the runtime has none

The controllers in the game's menus and in the F10 Controls preview come from the runtime (`2026-12-14-the-controllers-in-the-menus-come-from-the-runtime-in-quads.md`).
Virtual Desktop's VDXR does not offer `XR_EXT_interaction_render_model`, so on the owner's Quest 3 neither showed any controllers.

When the runtime lacks the extension, lists no models, or lists models of which none can be loaded, `controller_models` draws a controller of our own for each hand.
The runtime is asked again every second, and its models take over as soon as it has some.
The log says once which source is in use (`xr: controller models: the runtime offers none, drawing our own`).

The model is built in code at runtime (`src/core/vr/builtin_controller.cpp`): solids of revolution with elliptical sections, each with a solid colour.
It is an original shape of our own, not a copy of any vendor's controller.
It has the set of controls the bindings use, so the preview's labels have something to point at: a handle, a round head with a stick, two face buttons, a menu or system button, a thumbrest, a trigger and a grip button.
Each control is its own node, named the way the preview's matcher looks for one (`thumbstick`, `button_a` and so on).
It is built in metres in the OpenXR grip pose's space and placed on the grip pose from `get_hand_pose_raw`, in the layers' LOCAL space.
The left controller is the right one mirrored in x.
Its buffers go to the GPU once, the vertices and indices are dropped from the CPU as with the runtime's models, and `release()` frees them with the rest.

Rejected:
- Shipping a vendor's controller models: they belong to the vendor, and the repo ships no third-party art.
- A `.glb` made in Blender and embedded or shipped as a file: it would still be a file we must keep, an asset to license and load, and a second path through the reader, for a shape a few dozen lines describe.
- Showing nothing on such runtimes: the menu pointer and the preview's labels would point at empty space.
