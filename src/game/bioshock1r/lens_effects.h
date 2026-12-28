#pragma once

#include "core/hooks/pattern_scan.h"
#include "game/shared/ue_math.h"

// The game plays its full-screen effects as sprites held in front of the camera: water on the lens, the red flash and the
// lightning of the first plasmid, blood, frost, the memory flashbacks. They are sized to cover a monitor. In the headset
// each was a rectangle in the middle of the view, so they are made to fill the view of both eyes.
namespace bvr::b1r::lens_effects {

void install(const bvr::pattern_scan::ProcessImage& image); // a camera animation leaves the headset's angle of view alone
void tick(void* playerController); // game thread, every CalcView

// Telekinesis' whirlpool and burst hang on the hands actor itself. On a monitor that is the eye, looking where the player
// aims, so the whirlpool is seen from inside. In the headset the eye is elsewhere, and it was seen from outside with a hard
// edge: so it is put around the eye, and it points where the casting hand aims. Game thread.
void on_hands_event(void* hands, const wchar_t* event); // after the event has run
void place_on_aim(const FVector& eye);                  // every frame, once the camera is known

} // namespace bvr::b1r::lens_effects
