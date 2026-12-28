// The research camera's lens on the HUD: what is dropped, and what the mod asks for itself.
#include "game/bioshock1r/camera_lens.h"

#include <cstdio>

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        printf("FAILED: %s\n", what);
    }
}
static bool is(const char* a, const char* b) { return a && b ? !strcmp(a, b) : a == b; }

int main() {
    using bvr::b1r::CameraLens;
    {
        CameraLens l;
        check(l.on_call("ShowCameraOverlay", true), "in the hand: the lens is not shown");
        check(l.on_call("HideCameraOverlay", true), "in the hand: a shot does not close a lens that is not up");
        check(l.on_call("HideCameraOverlay", false), "put away: nor does putting the camera away");
    }
    {
        CameraLens l;
        check(!l.on_call("ShowCameraOverlay", false), "flat: the lens is shown");
        check(!l.on_call("HideCameraOverlay", false), "flat: a shot closes it");
    }
    {
        CameraLens l; // raised before the mod saw the camera in the hand
        l.on_call("ShowCameraOverlay", false);
        check(is(l.settle(true, true), "HideCameraOverlay"), "already up: closed once");
        check(is(l.settle(true, true), nullptr), "already up: and only once");
        check(l.on_call("HideCameraOverlay", true), "already up: the next shot does not close it again");
    }
    {
        CameraLens l; // the camera in the hand switched off, or its model not readable
        l.on_call("ShowCameraOverlay", true);
        check(is(l.settle(false, false), nullptr), "no hand camera: nothing while a menu is up");
        check(is(l.settle(false, true), "ShowCameraOverlay"), "no hand camera: the game's lens is the viewfinder");
        check(is(l.settle(false, true), nullptr), "no hand camera: asked once");
        l.on_call("HideCameraOverlay", false);
        check(is(l.settle(false, true), nullptr), "no hand camera: the game's own hide stands");
    }
    {
        CameraLens l;
        l.on_call("ShowCameraOverlay", false);
        check(!l.on_call("InitializeMovie", false) && !l.up, "a new movie starts without a lens");
        check(!l.on_call("ActivateShutter", true), "other calls go through");
    }
    printf("camera-lens: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
