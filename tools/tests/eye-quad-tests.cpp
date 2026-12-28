// Host tests for core/vr/eye_quad.h: a menu drawn into an eye's own image (under the hands, on SteamVR).
#include "core/vr/eye_quad.h"

#include <cmath>
#include <cstdio>

namespace {
int g_failed = 0;
void check(bool ok, const char* what, double got, double want) {
    if (!ok) ++g_failed;
    printf("  [%s] %s: %.5f against %.5f\n", ok ? "PASS" : "FAIL", what, got, want);
}
bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }
} // namespace

int main() {
    using namespace bvr::eye_quad;
    float c[4][4];

    // A level eye with an even view of 45 degrees to each side; a menu 2 m wide and 1 m high, 2 m ahead.
    const Eye level{{0, 0, 0}, {0, 0, 0, 1}, -1, 1, 1, -1};
    const Quad menu{{0, 0, -2}, {0, 0, 0, 1}, 2, 1};
    corners(level, menu, c);
    check(near(c[0][0] / c[0][3], -0.5) && near(c[0][1] / c[0][3], 0.25), "top left", c[0][0] / c[0][3], -0.5);
    check(near(c[1][0] / c[1][3], 0.5) && near(c[1][1] / c[1][3], 0.25), "top right", c[1][0] / c[1][3], 0.5);
    check(near(c[2][0] / c[2][3], -0.5) && near(c[2][1] / c[2][3], -0.25), "bottom left", c[2][1] / c[2][3], -0.25);
    check(near(c[3][0] / c[3][3], 0.5) && near(c[3][1] / c[3][3], -0.25), "bottom right", c[3][1] / c[3][3], -0.25);

    // Each eye sees it from its own place: 64 mm apart at 2 m is 0.032 of the tangent, whole menu.
    Eye left = level, right = level;
    left.pos[0] = -0.032f;
    right.pos[0] = 0.032f;
    float r[4][4];
    corners(left, menu, c);
    corners(right, menu, r);
    check(near(c[0][0] / c[0][3] - r[0][0] / r[0][3], 0.032), "the eyes' disparity", c[0][0] / c[0][3] - r[0][0] / r[0][3], 0.032);

    // An uneven view, the eye turned and moved, the menu carried along: the picture must not change with the pose.
    const Eye uneven{{0, 0, 0}, {0, 0, 0, 1}, -1.38f, 0.84f, 0.97f, -1.43f};
    corners(uneven, menu, c);
    const double wantX = 2 * (-0.5 + 1.38) / (0.84 + 1.38) - 1, wantY = 2 * (0.25 + 1.43) / (0.97 + 1.43) - 1;
    check(near(c[0][0] / c[0][3], wantX), "an uneven view, across", c[0][0] / c[0][3], wantX);
    check(near(c[0][1] / c[0][3], wantY), "an uneven view, up", c[0][1] / c[0][3], wantY);
    Eye turned = uneven;
    turned.pos[0] = 0.2f; turned.pos[1] = 1.6f; turned.pos[2] = -0.3f;
    bvr::xrmath::xr_local_trim_quat(-0.2f, 0.6f, 0.1f, turned.quat);
    Quad carried = menu;
    bvr::xrmath::quat_rotate(turned.quat[0], turned.quat[1], turned.quat[2], turned.quat[3], menu.pos, carried.pos);
    for (int i = 0; i < 3; ++i) carried.pos[i] += turned.pos[i];
    for (int i = 0; i < 4; ++i) carried.quat[i] = turned.quat[i];
    corners(turned, carried, r);
    double worst = 0;
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k) worst = std::fmax(worst, std::fabs(r[i][k] - c[i][k]));
    check(worst < 1e-4, "a turned eye sees a menu that turned with it the same", worst, 0);

    // The control: without the menu turning along it must differ.
    corners(turned, menu, r);
    check(std::fabs(r[0][0] / r[0][3] - c[0][0] / c[0][3]) > 0.1, "control: a menu left in place moves", r[0][0] / r[0][3], c[0][0] / c[0][3]);

    // Beside the head and turned across it: one side is behind the eye, and says so.
    Quad side = menu;
    side.pos[2] = 0;
    bvr::xrmath::quat_axis_angle(0, 1, 0, 1.2f, side.quat);
    corners(level, side, c);
    check((c[0][3] > 0) != (c[1][3] > 0), "a menu through the eye's plane has one side behind", c[0][3], c[1][3]);

    printf("eye-quad: %d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
