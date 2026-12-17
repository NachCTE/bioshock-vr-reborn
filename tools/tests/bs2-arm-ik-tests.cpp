// bs2-arm-ik-tests.cpp - host tests for src/game/bioshock2r/arm_ik.h, BS2's copy of the
// arm solver. Run with `.\tools\host-test.ps1 bs2-arm-ik`. Pure math: no game.
//
// What BS2 adds over BS1's copy (tools\tests\arm-ik-tests.cpp covers the shared solve):
// the two upper-arm twist bones. They must ride the upper arm - stay on the solved
// shoulder-elbow segment at their reference fraction - and the wrist join must hold.
#include "game/bioshock2r/arm_ik.h"

#include <cstdio>

using namespace bvr::b2r::arm_ik;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.6f want %.6f\n", what, got, want);
    }
}
static void set(Bone& b, Vec p, Quat q) {
    put(p, b.p);
    for (int i = 0; i < 4; ++i) b.q[i] = q.v[i];
}

int main() {
    // A bent arm: upper arm 30 along its +X, forearm 28, the upper twists at 1/3 and 2/3.
    Ref r;
    const Vec S{0, 20, 0};
    const Quat qu = axis_angle({0, 0, 1}, -0.3f);
    const Vec E = S + rotate(qu, {30.0f, 0, 0});
    const Quat qf = mul(axis_angle({0, 1, 0}, 0.7f), qu);
    const Vec W = E + rotate(qf, {28.0f, 0, 0});
    set(r.clavicle, S + Vec{-12, -4, 2}, qu);
    set(r.upper, S, qu);
    set(r.fore, E, qf);
    set(r.twist[0], E + rotate(qf, {9.0f, 0, 0}), qf);
    set(r.twist[1], E + rotate(qf, {18.0f, 0, 0}), qf);
    set(r.upperTwist[0], S + rotate(qu, {10.0f, 0, 0}), qu);
    set(r.upperTwist[1], S + rotate(qu, {20.0f, 0, 0}), qu);
    put(W, r.wristP);
    for (int i = 0; i < 4; ++i) r.wristQ[i] = qf.v[i];

    for (int t = 0; t < 8; ++t) {
        Input in;
        in.shoulder = S;
        in.wrist = W + Vec{-6.0f + t * 2.0f, 4.0f - t, 3.0f * (t % 3)};
        for (int i = 0; i < 4; ++i) in.wristQ[i] = qf.v[i];
        in.pole = across(E - S, W - S);
        in.outward = {0, 1, 0};
        in.priorPole = in.pole;
        Output o;
        const bool ok = pose(r, in, o);
        check(ok, "pose");
        if (!ok) continue;
        check(length(posed_wrist(r, o) - in.wrist) < 0.01f, "wrist join", length(posed_wrist(r, o) - in.wrist), 0);
        const Vec seg = o.joints.elbow - o.joints.shoulder;
        for (int k = 0; k < 2; ++k) {
            const Vec off = vec(o.upperTwist[k].p) - o.joints.shoulder;
            const float frac = dot(off, seg) / dot(seg, seg);
            const float want = (k + 1) / 3.0f;
            check(fabsf(frac - want) < 0.01f, "upper twist along the arm", frac, want);
            check(length(across(off, seg * (1.0f / length(seg)))) < 0.01f, "upper twist on the segment",
                  length(across(off, seg * (1.0f / length(seg)))), 0);
        }
    }
    printf("bs2-arm-ik: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
