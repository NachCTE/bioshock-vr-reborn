#pragma once

// The game runs water down the lens when the player surfaces or walks under a fall: one sprite held in front of the
// camera, sized to cover a monitor. In the headset its edges showed, a flat sheet hanging ahead for a few seconds, so
// the sprite is made wide enough for both eyes.
namespace bvr::b1r::lens_water {

void tick(void* playerController); // game thread, every CalcView

} // namespace bvr::b1r::lens_water
