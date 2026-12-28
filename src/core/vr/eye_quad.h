#pragma once
// One eye's image as a flat picture in the world: a quad across the eye's frustum shows it exactly as its projection
// layer does, from the pose it was drawn with. Pure math (XR conventions: +X right, +Y up, -Z forward, meters).

#include "core/util/xr_math.h"

namespace bvr::eye_quad {

struct Eye { float pos[3], quat[4], tanL, tanR, tanU, tanD; };   // tan of XrFovf's signed angles
struct Quad { float pos[3], quat[4], w, h; };

// The quad that fills `eye`'s frustum at `depth` in front of it.
inline Quad across(const Eye& eye, float depth) {
    Quad q{};
    const float c[3] = {(eye.tanL + eye.tanR) * 0.5f * depth, (eye.tanU + eye.tanD) * 0.5f * depth, -depth};
    xrmath::quat_rotate(eye.quat[0], eye.quat[1], eye.quat[2], eye.quat[3], c, q.pos);
    for (int i = 0; i < 3; ++i) q.pos[i] += eye.pos[i];
    for (int i = 0; i < 4; ++i) q.quat[i] = eye.quat[i];
    q.w = (eye.tanR - eye.tanL) * depth;
    q.h = (eye.tanU - eye.tanD) * depth;
    return q;
}

// The least depth of `screen` where `eye` sees it, or `farDepth` when it is not in view or farther than that.
inline float nearest(const Eye& eye, const Quad& screen, float farDepth) {
    constexpr int kSteps = 16;
    float inv[4];
    xrmath::quat_conj(eye.quat, inv);
    float best = farDepth;
    for (int y = 0; y <= kSteps; ++y)
        for (int x = 0; x <= kSteps; ++x) {
            const float l[3] = {(static_cast<float>(x) / kSteps - 0.5f) * screen.w,
                                (static_cast<float>(y) / kSteps - 0.5f) * screen.h, 0};
            float p[3], v[3];
            xrmath::quat_rotate(screen.quat[0], screen.quat[1], screen.quat[2], screen.quat[3], l, p);
            for (int i = 0; i < 3; ++i) p[i] += screen.pos[i] - eye.pos[i];
            xrmath::quat_rotate(inv[0], inv[1], inv[2], inv[3], p, v);
            const float d = -v[2];
            if (d < 0.05f || d >= best || v[0] < eye.tanL * d || v[0] > eye.tanR * d || v[1] < eye.tanD * d ||
                v[1] > eye.tanU * d)
                continue;
            best = d;
        }
    return best;
}

// Whether the point `p` is on the side of `q` that its viewer is on.
inline bool in_front(const Quad& q, const float p[3]) {
    const float back[3] = {0, 0, 1};
    float n[3];
    xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], back, n);
    return (p[0] - q.pos[0]) * n[0] + (p[1] - q.pos[1]) * n[1] + (p[2] - q.pos[2]) * n[2] > 0;
}

} // namespace bvr::eye_quad
