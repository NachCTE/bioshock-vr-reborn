#pragma once
// Where the head, moving out from the body's eye, meets a surface the player can see (hand_contact.cpp). Pure, tested
// by tools\tests\head-stop-tests.cpp.
//
// The engine's box trace also stops at a BlockingVolume, an invisible wall that keeps the player in, and the view went
// dark in open space beside one. The engine lets a line through those, so past one the surface is looked for with a line.

#include <cmath>

namespace bvr::b1r::head_stop {

struct Hit {
    bool any = false;
    bool visible = false;   // false: a volume with nothing drawn
    float at[3] = {};       // the box's centre (the point, for a line) where it stops
    float normal[3] = {};
};

constexpr float kMinCos = 1.0f / 3.0f;   // a line that grazes a surface more than this is treated as this steep

// `trace(start, end, extent)` returns a Hit for a box of that half size, 0 a line. True when the head's box meets a
// visible surface on the way from `base` to `head`; `stop` is then the box's centre there.
template <class Trace>
bool find(const float base[3], const float head[3], float extent, Trace&& trace, float stop[3]) {
    Hit h = trace(base, head, extent);
    if (h.any && !h.visible) {
        const float v[3] = {head[0] - base[0], head[1] - base[1], head[2] - base[2]};
        const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (len < 0.01f) return false;
        // The line reaches further than the head by what the box would touch ahead of its centre.
        const float far_ = 1.0f + extent / kMinCos / len;
        const float end[3] = {base[0] + v[0] * far_, base[1] + v[1] * far_, base[2] + v[2] * far_};
        h = trace(base, end, 0.0f);
        if (!h.any || !h.visible) return false;
        const float* n = h.normal;
        const float cos = std::fabs(v[0] * n[0] + v[1] * n[1] + v[2] * n[2]) / len;
        const float touch = extent * (std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2])) / std::fmax(cos, kMinCos);
        const float d[3] = {h.at[0] - base[0], h.at[1] - base[1], h.at[2] - base[2]};
        const float s = std::fmax(0.0f, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - touch);
        if (s >= len) return false;
        for (int i = 0; i < 3; ++i) h.at[i] = base[i] + v[i] * (s / len);
    }
    if (h.any)
        for (int i = 0; i < 3; ++i) stop[i] = h.at[i];
    return h.any;
}

} // namespace bvr::b1r::head_stop
