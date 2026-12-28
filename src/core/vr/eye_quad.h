#pragma once
// A flat screen in the world as one eye sees it: its corners in that eye image's clip space, so it can be drawn into the
// image itself. Pure math (XR conventions: +X right, +Y up, -Z forward, meters).

#include "core/util/xr_math.h"

namespace bvr::eye_quad {

struct Eye { float pos[3], quat[4], tanL, tanR, tanU, tanD; };   // tan of XrFovf's signed angles
struct Quad { float pos[3], quat[4], w, h; };

// Top left, top right, bottom left, bottom right. w is the depth, so a corner behind the eye has none to divide by and
// the rasterizer clips it.
inline void corners(const Eye& eye, const Quad& screen, float clip[4][4]) {
    float inv[4];
    xrmath::quat_conj(eye.quat, inv);
    for (int i = 0; i < 4; ++i) {
        const float l[3] = {(i & 1 ? 0.5f : -0.5f) * screen.w, (i & 2 ? -0.5f : 0.5f) * screen.h, 0};
        float p[3], v[3];
        xrmath::quat_rotate(screen.quat[0], screen.quat[1], screen.quat[2], screen.quat[3], l, p);
        for (int k = 0; k < 3; ++k) p[k] += screen.pos[k] - eye.pos[k];
        xrmath::quat_rotate(inv[0], inv[1], inv[2], inv[3], p, v);
        const float d = -v[2];
        clip[i][0] = (2 * v[0] - (eye.tanL + eye.tanR) * d) / (eye.tanR - eye.tanL);
        clip[i][1] = (2 * v[1] - (eye.tanU + eye.tanD) * d) / (eye.tanU - eye.tanD);
        clip[i][2] = 0;
        clip[i][3] = d;
    }
}

} // namespace bvr::eye_quad
