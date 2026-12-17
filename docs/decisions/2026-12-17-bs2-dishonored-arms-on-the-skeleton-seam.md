# 2026-12-17 - BS2's Dishonored-style arms: two-bone IK on the existing skeleton seam, shoulder at a body's place

BS2's followed arms are BS1's two-bone solver (copied into `src/game/bioshock2r/arm_ik.h`), run on the same component-space pose bank the hand drive already writes.
No bone-palette or vertex seam was added.

Why the skeleton seam is enough:
a frame dump showed BS2 skins on the CPU like BS1 (no vertex-shader constant buffer is large enough for a bone palette; skinned meshes come out of a dynamic stride-32 vertex ring), so the bone pose the mod writes is exactly what gets drawn.
The core of the Dishonored design, one rigid correction per hand on the live animated pose, was already what `bones.cpp` did; the missing piece was the arm joining the hand to the body.

The shoulder is NOT the rig's own.
The viewmodel rig puts its shoulders where a flat-screen viewmodel needs them: about 33 cm in front of the eye, 24 cm down and 38 cm out.
With that shoulder a hand held at arm's length folded the elbow past the hand and stretched the skin into sheets.
The solve instead places the shoulder where a body's is, from the eye: 8 cm back, 18 cm out and 28 cm down by default (22 cm down clipped the near view in the headset).
The three numbers are F10 sliders (Hands > Arms, Advanced) and persist in `vrpreset.ini`.
The clavicle translates with the shoulder and the upper spine moves to the mid-point of the two shoulders, so the skin around the shoulder follows instead of tearing.

The repaint that defends the written pose against the engine's restamps re-solves the IK bones (write kind 3) rather than recomposing them as rigid bones; recomposing them was the in-headset flicker between the two arm styles.

Hand placement follows BS1's BRVR split: the rotation from the aim pose, the position from the grip pose.
The left cluster anchors on the wrist, so its default forward offset is -7 cm to land the palm on the handle; the right cluster already anchors on the palm pivot (63).
Anchoring the left on its pivot (62) was tried and rejected: that bone is not in the palm, and the hand broke.

Rejected: a GPU bone-palette or vertex-ring seam (nothing to hook, the skinning is on the CPU), and keeping the rig's shoulder (the folded elbow).
Known limit: the shoulder follows the whole head pose, pitch included, so looking down lowers the shoulders with the view.
