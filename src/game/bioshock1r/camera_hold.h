#pragma once
// The free hand on the research camera, pure (tools/tests/camera-hold-tests.cpp). The game has no pose for it, so it is
// the holding hand's own, reflected in the camera's middle plane: both hands grip the camera by its two ends. The hand
// takes hold by coming near its place and lets go by moving away; the camera still points with the holding hand alone.

#include "hand_compose.h"
#include "mirror_math.h"

#include <cmath>
#include <cstdint>

namespace bvr::b1r::camera_hold {

using arm_ik::Quat;
using arm_ik::Vec;

constexpr float kTakeCm = 8.0f;     // the free palm this near its place takes hold
constexpr float kLetGoCm = 14.0f;   // and this far from it lets go
constexpr float kEaseMs = 150.0f;

// `wrist`: the holding hand's wrist rotation; `palm`: its palm. `camera`: the camera in that wrist's bone frame (R's
// first column is the axis from end to end); `palmLocal`: the palm in the same frame; `scale`: world units per rig
// unit. `twin`: the rig's basis from the holding wrist to the other one (mirror_math.h mbLeft / mbRight).
inline bool place(const Quat& wrist, Vec palm, const mirror::Aff& camera, Vec palmLocal, float scale,
                  const mirror::Aff& twin, Quat* q, Vec* p) {
    const Vec axis{camera.R[0], camera.R[3], camera.R[6]};
    const float len = arm_ik::length(axis);
    if (!(len > 1e-6f)) return false;
    const Vec n = arm_ik::rotate(wrist, axis * (1.0f / len));
    const Vec centre = palm + arm_ik::rotate(wrist, (arm_ik::vec(camera.t) - palmLocal) * scale);
    const mirror::Aff s = mirror::reflection(n, centre);
    const float zero[3] = {}, one[3] = {1, 1, 1};
    mirror::Aff turn = twin;
    turn.t[0] = turn.t[1] = turn.t[2] = 0.0f;
    float oq[4], op[3], os[3];
    if (!mirror::to_frame(mirror::mul(s, mirror::mul(mirror::from_frame(wrist.v, zero, one), turn)), oq, op, os))
        return false;
    *q = arm_ik::normalized(arm_ik::quat(oq));
    *p = mirror::apply(s, palm);
    return true;
}

struct Hold {
    bool on = false;
    float w = 0.0f;
    uint64_t ms = 0;
};

// How much the hold applies now, 0..1. `offCm`: the free palm from its place; `can`: the camera is held, both hands are
// known.
inline float tick(Hold& h, bool can, float offCm, uint64_t now) {
    h.on = can && offCm < (h.on ? kLetGoCm : kTakeCm);
    const float step = h.ms && now >= h.ms ? static_cast<float>(now - h.ms) / kEaseMs : 0.0f;
    h.ms = now;
    h.w = h.on ? (std::fmin)(1.0f, h.w + step) : (std::fmax)(0.0f, h.w - step);
    return hand_compose::smootherstep(h.w);
}

} // namespace bvr::b1r::camera_hold
