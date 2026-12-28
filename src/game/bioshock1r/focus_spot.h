#pragma once
// Where the right edge of the thing the use or hack button would take is, for the HUD's prompt shown beside it (hud_elements, the Prompt
// piece's "At the thing"). The game keeps that thing in the controller's CurrentUseFocus / CurrentHackFocus.
#include "frame_context.h"

namespace bvr::b1r::focus_spot {

void tick(const FrameContext& fc, bool gameplay); // camera.cpp, every CalcView
bool get(float xrLocal[3]);                       // render thread: XR LOCAL, metres. False = nothing in focus

} // namespace bvr::b1r::focus_spot
