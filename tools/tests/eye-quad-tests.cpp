// Host tests for core/vr/eye_quad.h: an eye's image on a quad in front of a menu (the hands over it on SteamVR).
#include "core/vr/eye_quad.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
int g_failed = 0;
void check(bool ok, const char* what, double got, double want) {
    if (!ok) ++g_failed;
    printf("  [%s] %s: %.5f against %.5f\n", ok ? "PASS" : "FAIL", what, got, want);
}
// Where the eye sees the quad's point (u right, v down, 0..1), as the image's own u and v.
void seen(const bvr::eye_quad::Eye& e, const bvr::eye_quad::Quad& q, float u, float v, float out[3]) {
    const float l[3] = {(u - 0.5f) * q.w, (0.5f - v) * q.h, 0};
    float p[3], inv[4], r[3];
    bvr::xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], l, p);
    for (int i = 0; i < 3; ++i) p[i] += q.pos[i] - e.pos[i];
    bvr::xrmath::quat_conj(e.quat, inv);
    bvr::xrmath::quat_rotate(inv[0], inv[1], inv[2], inv[3], p, r);
    out[2] = -r[2];
    out[0] = (r[0] / out[2] - e.tanL) / (e.tanR - e.tanL);
    out[1] = (e.tanU - r[1] / out[2]) / (e.tanU - e.tanD);
}
} // namespace

int main() {
    using namespace bvr::eye_quad;
    // A left eye with an uneven view, turned 35 degrees and tilted.
    Eye e{{0.2f, 1.6f, -0.3f}, {}, -1.38f, 0.84f, 0.97f, -1.43f};
    bvr::xrmath::xr_local_trim_quat(-0.2f, 0.6f, 0.1f, e.quat);

    double worst = 0, depth = 0;
    const Quad q = across(e, 1.3f);
    for (float u : {0.0f, 0.3f, 1.0f})
        for (float v : {0.0f, 0.6f, 1.0f}) {
            float s[3];
            seen(e, q, u, v, s);
            worst = std::fmax(worst, std::fmax(std::fabs(s[0] - u), std::fabs(s[1] - v)));
            depth = std::fmax(depth, std::fabs(s[2] - 1.3f));
        }
    check(worst < 1e-4, "every point of the image stays where the eye drew it", worst, 0);
    check(depth < 1e-4, "the quad is flat at its depth", depth, 0);

    // The control: centred on the view axis, as for an even view, the image shifts.
    Eye even = e;
    even.tanL = -(even.tanR = (e.tanR - e.tanL) * 0.5f);
    float s[3];
    seen(e, across(even, 1.3f), 0.5f, 0.5f, s);
    check(std::fabs(s[0] - 0.5) > 0.05, "control: a quad on the view axis shows it shifted", s[0], 0.5);

    // A menu 1.5 m ahead of a level eye, turned 40 degrees: its near edge counts.
    Eye level{{0, 0, 0}, {0, 0, 0, 1}, -1, 1, 1, -1};
    Quad menu{{0, 0, -1.5f}, {}, 1.2f, 0.8f};
    bvr::xrmath::quat_axis_angle(0, 1, 0, 0.7f, menu.quat);
    const float edge = 1.5f - 0.6f * std::sin(0.7f);
    check(std::fabs(nearest(level, menu, 4) - edge) < 1e-3, "the menu's near edge gives the depth", nearest(level, menu, 4), edge);
    menu.pos[2] = 1.5f;
    check(nearest(level, menu, 4) == 4, "a menu behind the head gives the far depth", nearest(level, menu, 4), 4);

    // The turned eye's quad at 1.3 m: a dot on the view axis at 1.2 m is in front of it, one at 1.4 m is not.
    for (float d : {1.2f, 1.4f}) {
        const float ahead[3] = {0, 0, -d};
        float p[3];
        bvr::xrmath::quat_rotate(e.quat[0], e.quat[1], e.quat[2], e.quat[3], ahead, p);
        for (int i = 0; i < 3; ++i) p[i] += e.pos[i];
        check(in_front(q, p) == (d < 1.3f), "a dot counts as in front of the hands' quad", d, 1.3);
    }

    printf("eye-quad: %d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
