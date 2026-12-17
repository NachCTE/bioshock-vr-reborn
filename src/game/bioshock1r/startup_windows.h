#pragma once

#include "core/hooks/pattern_scan.h"

namespace bvr::b1r::startup_windows {

// SteamVR puts the game's window on its theater screen until the headset switches to VR. Hides the 343x82 splash, which
// it stretches into a banner, and makes the game window black instead of white until its first frame. That window must
// stay visible: Steam closes its own menu in the headset when it appears.
// It also makes that window an ordinary one: half the desktop's height, free to drag and to resize in its own proportions, with the mouse never locked in it,
// and the game running when it loses the focus.
void install(const bvr::pattern_scan::ProcessImage& image);

} // namespace bvr::b1r::startup_windows
