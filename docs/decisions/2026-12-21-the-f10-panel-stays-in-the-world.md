# 2026-12-21 - the F10 panel stays in the world where it opened

Stage 1 of our own VR menu (issue #79) starts by moving the F10 panel out of the head and into the world.
The panel already had its own quad layer and its own offscreen canvas (2026-10-11), so no new render path was needed.

When the panel's texture first appears, the frame-submit thread latches a pose in the world space (`g_space`).
The centre is the head position plus the head's forward direction, flattened to yaw, times the HUD depth.
The panel is upright and faces the head; its size is the head-locked size at that depth, so it opens looking exactly as it did.
The pose holds until the panel closes, and the next open latches again in front of wherever the player looks.
`overlay_panel_pose()` hands that pose to the controller pointer, which now intersects the aim ray with the panel's own plane.
A latched panel skips the pointer's head-forward gate, since it can sit beside the head.

On close the overlay swapchain and the canvas texture are released, and both come back lazily on the next open.
That keeps the menu's GPU memory out of the 32-bit address space while it is not shown, level loads included.

A clicks like the trigger and B closes the panel.
The game sees neither A nor B while the panel is up, nor until both are released after it closes, so a B held past the close is not a fresh press in the game.
The mask works on the game-facing pad, so a face button remapped to another action is not masked.

Rejected for now:
- A curved panel (`XR_KHR_composition_layer_cylinder`): the simulator only composes quads and the cube, so a cylinder could not be verified without a headset. It is a follow-up, with a flat-quad fallback.
- Following the head after a delay: the point of the stage is a panel you can look around, and the open gesture already places it.
