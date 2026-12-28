#pragma once
// Which of the HUD movie's calls about the research camera's lens go through (host test: camera-lens-tests).
//
// The game's lens is a clip over the whole view. HideCameraOverlay plays that clip's closing from fully visible, so
// asking for it while the lens is already hidden shows the lens' rings for a moment. The game asks at every shot,
// and with the camera in the hand the lens is hidden then.
#include <cstring>

namespace bvr::b1r {

struct CameraLens {
    bool up = false;     // the movie shows the lens
    bool wanted = false; // the game's last word on it

    // The game's own call: true = drop it. `hand`: the camera in the hand stands in for the lens.
    bool on_call(const char* method, bool hand) {
        if (!strcmp(method, "InitializeMovie")) {
            up = wanted = false;
        } else if (!strcmp(method, "ShowCameraOverlay")) {
            wanted = true;
            if (hand) return true;
            up = true;
        } else if (!strcmp(method, "HideCameraOverlay")) {
            wanted = false;
            if (!up) return true;
            up = false;
        }
        return false;
    }

    // Every frame: the call the mod owes the movie, or null.
    const char* settle(bool hand, bool held) {
        if (hand && up) {
            up = false;
            return "HideCameraOverlay";
        }
        if (!hand && held && wanted && !up) {
            up = true;
            return "ShowCameraOverlay";
        }
        return nullptr;
    }
};

} // namespace bvr::b1r
