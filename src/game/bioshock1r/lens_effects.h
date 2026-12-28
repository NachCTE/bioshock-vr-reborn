#pragma once

// The game plays its full-screen effects as sprites held in front of the camera: water on the lens, the red flash and the
// lightning of the first plasmid, blood, frost, the memory flashbacks. They are sized to cover a monitor. In the headset
// each was a rectangle in the middle of the view, so they are made to fill the view of both eyes.
namespace bvr::b1r::lens_effects {

void tick(void* playerController); // game thread, every CalcView

} // namespace bvr::b1r::lens_effects
