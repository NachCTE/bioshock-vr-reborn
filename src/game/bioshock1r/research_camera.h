#pragma once
// The research camera as a camera in the hand (2026-12-15).
//
// Flat, the camera is a lens drawn over the whole view (the HUD movie's CameraOverlay) and the photo is of what the
// player's view holds. In VR that lens is a box in front of the eyes. Here instead:
//
// - The HUD's ShowCameraOverlay is dropped (wheel_state's call hook asks drop_hud_call), so no lens over the view,
//   and the depth-of-field blur the camera draws over the view is skipped.
// - A prop with the camera's own mesh (the world pickup's, ResearchCameraPickupItem) is held in the camera hand: the
//   hands' scripted attachment, placed each frame on the hand's aim pose (the spare magazine's way, dropped_part.h).
// - Core's hand screen (set_hand_screen) shows on the back of it what the camera sees: the cone about the hand's
//   aim, cut out of the eye image, under a lens frame.
// - The photo is of that cone. CameraDamageFactory::CalculatePhoto builds its view by calling eventPlayerCalcView
//   (ENGINE_NOTES "The research camera in the hand"); while it runs, the camera hook answers with the camera's
//   pose, and the controller's FOVAngle is the cone's angle.
//
// Off (F10 or `vrcam off`) the camera is the game's own again.

#include "core/hooks/pattern_scan.h"
#include "frame_context.h"

namespace bvr::b1r::research_camera {

// Hook CalculatePhoto (byte-checked; without it the photo stays the head's view).
void init(const bvr::pattern_scan::ProcessImage& image);
// Game thread, every gameplay CalcView after the hands are placed.
void on_calcview(const FrameContext& ctx);
// Game thread, the camera hook: inside CalculatePhoto, `loc` and `rot` become the camera's (true).
bool photo_view(FVector* loc, FRotator* rot);
// Game thread, each of the HUD movie's calls: `method` is to be dropped (camera_lens.h, and the HUD's shutter).
bool drop_hud_call(const char* method);
// `vrcam on|off|status|probe|body <fwd> <right> <up>|turn <pitch> <yaw> <roll>|screen <x> <y> <z>|size <m>|fov <deg>|
// mesh <path>`. Game thread.
void handle_command(const char* args);

void set_enabled(bool on);
bool enabled();
bool in_hand(); // game thread: the camera is what the weapon hand holds
float size();   // of the camera in the hand over its mesh, before the hands' size
void set_cone_deg(float fullAngle); // the cone's full angle: the photo's FOV and the screen's picture
float cone_deg();
// 2026-12-16, F10 > Hands > Research camera: 0-2 the body in R_grip (uu), 3-5 its turn (deg), 6 its size, 7-9 the
// screen on the aim pose (cm: right, up, back), 10 the screen's side (cm), 11-13 the screen and the photo's cone
// turned against the aim pose (deg: pitch, yaw, roll), 14 the screen on (1) or off (0), 16 its shape (0 round,
// 1 square). 7-10 are the screen on the
// camera's back in the model's units (across, up, out; side). Any thread.
float tuning(int i);
void set_tuning(int i, float v);

} // namespace bvr::b1r::research_camera
