// eye_cant.h - issue #135: each eye's camera turned to the middle of that eye's own field of view, so one
// SYMMETRIC frustum (all the engine can render) is enough to cover it with fewer degrees. The layer is tagged with
// the same turn, so the geometry does not move. Pure math, host-tested (tools/tests/eye-cant-tests.cpp).
#pragma once
#include <cmath>
#include <initializer_list>

namespace bvr::b1r::eye_cant {

struct Cant {
    float yaw = 0.0f;   // radians, + turns the camera left (OpenXR +Y)
    float pitch = 0.0f; // radians, + turns it up (OpenXR +X), applied after the yaw
    float tanH = 0.0f;  // half extents the turned camera needs to hold the whole eye
    float tanV = 0.0f;
};

// `l r u d` as in XrFovf (radians; l and d negative on a normal eye).
inline Cant solve(float l, float r, float u, float d) {
    Cant c;
    c.yaw = -(l + r) * 0.5f;
    c.pitch = (u + d) * 0.5f;
    const float cy = cosf(c.yaw), sy = sinf(c.yaw), cp = cosf(c.pitch), sp = sinf(c.pitch);
    for (const float x : {tanf(l), tanf(r)}) {
        for (const float y : {tanf(u), tanf(d)}) {
            // The eye corner's ray (x, y, -1) in the turned camera: undo the yaw, then the pitch.
            const float ax = cy * x + sy, az = sy * x - cy;
            const float by = cp * y + sp * az, bz = cp * az - sp * y;
            const float h = fabsf(ax / bz), v = fabsf(by / bz);
            if (h > c.tanH) c.tanH = h;
            if (v > c.tanV) c.tanV = v;
        }
    }
    return c;
}

} // namespace bvr::b1r::eye_cant
