#pragma once

namespace bvr::b1r::startup_windows {

// SteamVR puts the game's window on its theater screen until the headset switches to VR. Hides the 343x82 splash, which
// it stretches into a banner, and makes the game window black instead of white until its first frame. That window must
// stay visible: Steam closes its own menu in the headset when it appears.
void install();

} // namespace bvr::b1r::startup_windows
