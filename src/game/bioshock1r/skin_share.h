#pragma once
// One skinning for both eyes (Stereo). The scene is built twice a frame and the game skins every skeletal mesh on the
// CPU in each build, although the result does not depend on the camera. Here the second build keeps the buffers the
// first one skinned (patterns.h, kDynPoolResetRva). The skinning itself runs in our loop (skin_kernel.h).

namespace bvr::b1r::skin_share {

// Hooks the engine functions once; Stereo calls it when it starts. Refused: both eyes skin, as in the game.
void install();

// `skinshare on|off|status` (on from the start; off is for comparing).
void handle_command(const char* args);

} // namespace bvr::b1r::skin_share
