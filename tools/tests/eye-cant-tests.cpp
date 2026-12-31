// eye-cant-tests.cpp - host tests for src/game/bioshock1r/eye_cant.h (issue #135). Run `.\tools\host-test.ps1 eye-cant`.
//
// What has to hold:
//   covers    - turned by the same quaternion the layer is tagged with (yaw, then pitch), every corner of the eye's
//               own frustum lands inside tanH x tanV, and the outermost ones touch it (nothing rendered for nothing)
//   symmetric - an eye that is already symmetric is left alone
//   saves     - on a Quest 3 eye the turned frustum is smaller than the untouched symmetric one (the control: the
//               untouched one is what it is measured against)
#include "game/bioshock1r/eye_cant.h"
#include "core/util/xr_math.h"

#include <cmath>
#include <cstdio>

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, float got, float want) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.5f, want %.5f\n", what, got, want);
    }
}

static float rad(float deg) { return deg * 0.0174532925f; }

int main() {
    using bvr::b1r::eye_cant::solve;
    const float eyes[][4] = {{-54, 40, 44, -55}, {-40, 54, 44, -55}, {-54, 44, 55, -55}, {-30, 50, 60, -35}};
    for (const auto& e : eyes) {
        const float l = rad(e[0]), r = rad(e[1]), u = rad(e[2]), d = rad(e[3]);
        const auto c = solve(l, r, u, d);
        const float qy[4] = {0, sinf(c.yaw * 0.5f), 0, cosf(c.yaw * 0.5f)};
        const float qx[4] = {sinf(c.pitch * 0.5f), 0, 0, cosf(c.pitch * 0.5f)};
        float q[4], inv[4];
        bvr::xrmath::quat_mul(qy, qx, q);
        bvr::xrmath::quat_conj(q, inv);
        float maxH = 0, maxV = 0;
        for (const float x : {tanf(l), tanf(r)})
            for (const float y : {tanf(u), tanf(d)}) {
                const float v[3] = {x, y, -1.0f};
                float o[3];
                bvr::xrmath::quat_rotate(inv[0], inv[1], inv[2], inv[3], v, o);
                check(o[2] < 0, "corner in front", o[2], -1);
                maxH = fmaxf(maxH, fabsf(o[0] / o[2]));
                maxV = fmaxf(maxV, fabsf(o[1] / o[2]));
            }
        check(fabsf(maxH - c.tanH) < 1e-4f, "covers horizontally, tightly", c.tanH, maxH);
        check(fabsf(maxV - c.tanV) < 1e-4f, "covers vertically, tightly", c.tanV, maxV);
    }

    const auto s = solve(rad(-50), rad(50), rad(45), rad(-45));
    check(s.yaw == 0 && s.pitch == 0, "symmetric eye not turned", s.yaw, 0);
    check(fabsf(s.tanH - tanf(rad(50))) < 1e-5f, "symmetric eye H unchanged", s.tanH, tanf(rad(50)));
    check(fabsf(s.tanV - tanf(rad(45))) < 1e-5f, "symmetric eye V unchanged", s.tanV, tanf(rad(45)));

    const auto q3 = solve(rad(-54), rad(40), rad(44), rad(-55));
    const float ratio = q3.tanH * q3.tanV / (tanf(rad(54)) * tanf(rad(55)));
    check(q3.yaw > 0 && q3.pitch < 0, "left eye turns out and down", q3.yaw, rad(7));
    check(ratio > 0.79f && ratio < 0.82f, "Quest 3 pixel ratio", ratio, 0.807f);

    printf("eye-cant: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
