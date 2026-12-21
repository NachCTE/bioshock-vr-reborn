# 2026-12-21 - the F10 panel is curved

The world-space F10 panel (`2026-12-21-the-f10-panel-stays-in-the-world.md`) left the curved panel as a follow-up, because the simulator could not compose a cylinder.
The simulator now composes one, so issue #79 gets its curved panel.

When the runtime offers `XR_KHR_composition_layer_cylinder`, the mod enables it, and the panel goes out as an `XrCompositionLayerCylinderKHR` in the world space (`g_space`).
The pose latched on open is now the cylinder's centre: the head position, with the same yaw-only orientation as the flat panel.
The radius is the panel's depth, so the curve's centre column sits exactly where the flat panel's centre sat.
The central angle is `2*atan(width/2/depth)`, the angle the flat panel's width spans from the head, so the panel covers the same view across.
The aspect ratio is the canvas's own width over height, so a pixel stays square on the curve.
That makes the curved panel a little shorter than the flat one, since the arc is shorter than the flat width at the same angle.

Every column of a cylinder centred on the head faces the eye straight on and sits at the same distance, so text at the edges is drawn as large as text in the middle.
A flat panel tilts away from the eye and moves further off towards its edges.

The pointer asks `overlay_panel_cylinder()` whether the panel is curved.
If it is, the aim ray is intersected with the vertical cylinder in the panel's frame, taking the far root so a ray from inside lands on the wall it points at.
The hit's angle from the centre gives the column and its height gives the row (`cylinder_pixel` in `src/core/ui/overlay_geometry.h`, host suite `overlay-geometry`).

A runtime without the extension gets the flat quad exactly as before: the instance does not enable it, `overlay_panel_cylinder()` answers false, and the old quad path and plane intersection run unchanged.
The panel is one layer either way, so the 16-layer budget does not move.
The simulator offers the extension by default, and `xrsim-launch.ps1 -NoCylinder` withholds it to check the fallback.

Rejected:
- A central angle equal to `width/depth`, which keeps the centre's pixel size of the flat panel: it widens the panel past the view it had, by about a quarter at a 90-degree panel.
- Keeping the flat panel's height with a stretched aspect ratio: the canvas would be drawn with tall pixels.
