#pragma once
// The order the one-toggle `vrstereo on|off` arms and drops its parts in, pure (issue #66). Host-tested by
// tools\tests\vrstereo-plan-tests.cpp; scenedraw.cpp's apply_vrstereo runs the steps on the game thread.
//
// Four switches make up VR on BS1: the master VR enable (the XR session, which paces the game to the headset),
// structural 1t, the camera-mode request (the head drives the camera) and the stereo doubling. The toggle used
// to own only the last three. So `vrstereo off` left the session up and the game still paced to the headset
// until "VR enabled" was unticked as well, and after "VR enabled" was unticked `vrstereo on` armed everything
// but the session, which stayed down until something else (the VR preset) enabled it again. The toggle now owns
// all four: ON enables VR first so the session comes up under the rest, OFF disables it last.
//
// 1t and stereo are left out when they already hold, because their commands install hooks and log refusals.
// The VR enable and the camera mode are plain requests that log only a change, so they are always sent.

namespace bvr::b1r::vrstereo_plan {

enum class Step : unsigned char { VrOn, OneTOn, CameraOn, StereoOn, StereoOff, CameraOff, OneTOff, VrOff };

struct Plan {
    Step steps[4] = {};
    int count = 0;
};

// oneT, stereo: whether structural 1t and the stereo doubling are armed now.
inline Plan plan(bool on, bool oneT, bool stereo) {
    Plan p;
    if (on) {
        p.steps[p.count++] = Step::VrOn;
        if (!oneT) p.steps[p.count++] = Step::OneTOn;
        p.steps[p.count++] = Step::CameraOn;
        if (!stereo) p.steps[p.count++] = Step::StereoOn;
    } else {
        if (stereo) p.steps[p.count++] = Step::StereoOff;
        p.steps[p.count++] = Step::CameraOff;
        if (oneT) p.steps[p.count++] = Step::OneTOff;
        p.steps[p.count++] = Step::VrOff;
    }
    return p;
}

} // namespace bvr::b1r::vrstereo_plan
