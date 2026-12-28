// barrel-compose-tests.cpp - host tests for src/game/bioshock1r/barrel_compose.h, the muzzle composed on the drawn
// grip socket. Run `.\tools\host-test.ps1 barrel-compose`.
//
// What has to hold:
//   compose     - muzzle = S * R * L, with S turned and moved any way
//   calibration - R comes out the same whichever recent compose the lagging weapon actor was placed by
//   refusals    - no compose, an actor off the socket, a gun turning about the socket
#include "game/bioshock1r/barrel_compose.h"

#include <cmath>
#include <cstdio>

using namespace bvr::b1r;
using namespace bvr::b1r::barrel_compose;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.4f want %.4f\n", what, got, want);
    }
}
static void near3(const float a[3], const float b[3], const char* what) {
    for (int c = 0; c < 3; ++c) check(std::fabs(a[c] - b[c]) < 1e-3f, what, a[c], b[c]);
}

static arm_ik::Quat turn(float x, float y, float z, float deg) {
    return arm_ik::axis_angle(arm_ik::Vec{x, y, z}, deg * 3.14159265f / 180.0f);
}
static Socket socket(const float p[3], const arm_ik::Quat& q) {
    Socket s;
    for (int c = 0; c < 3; ++c) s.p[c] = s.rawP[c] = p[c];
    for (int c = 0; c < 4; ++c) s.q[c] = s.rawQ[c] = q.v[c];
    return s;
}

int main() {
    // A quarter turn about Z, by hand: L forward comes out along +Y from the socket.
    {
        const float p[3] = {10, 20, 30}, R[4] = {0, 0, 0, 1}, L[3] = {5, 0, 0}, want[3] = {10, 25, 30};
        float out[3];
        point(socket(p, turn(0, 0, 1, 90)), R, L, out);
        near3(out, want, "compose, by hand");
    }
    // Any socket pose: S * R * L against the same worked out in two steps.
    const arm_ik::Quat R = arm_ik::normalized(turn(0.3f, 1.0f, -0.2f, 37));
    const float L[3] = {42, -1.5f, 6};
    const float p[3] = {1000, -250, 75};
    const arm_ik::Quat S = arm_ik::normalized(turn(-0.5f, 0.4f, 1.0f, 118));
    {
        const arm_ik::Vec inActor = arm_ik::rotate(R, arm_ik::vec(L));
        const arm_ik::Vec w = arm_ik::rotate(S, inActor);
        const float want[3] = {p[0] + w.x, p[1] + w.y, p[2] + w.z};
        float out[3];
        point(socket(p, S), R.v, L, out);
        near3(out, want, "compose, any pose");
        Socket scaled = socket(p, S);
        scaled.scale = 2.0f;
        const float want2[3] = {p[0] + 2 * w.x, p[1] + 2 * w.y, p[2] + 2 * w.z};
        point(scaled, R.v, L, out);
        near3(out, want2, "compose, a corrected draw's scale");
        // NEGATIVE CONTROL: the two turns do not commute, so S and R swapped must miss
        float swapped[3];
        point(socket(p, R), S.v, L, swapped);
        check(std::fabs(swapped[0] - want[0]) + std::fabs(swapped[1] - want[1]) + std::fabs(swapped[2] - want[2]) > 1.0f,
              "control: swapped turns differ");
    }
    // The actor lags: it sits where any one of the recent composes put the socket. R is the same from each.
    Socket ring[4];
    for (int i = 0; i < 4; ++i) {
        const float at[3] = {p[0] + 2.0f * i, p[1], p[2]}; // the hand moving, 2 uu a compose
        ring[i] = socket(at, S);
    }
    for (int lag = 0; lag < 4; ++lag) {
        const arm_ik::Quat actor = arm_ik::normalized(arm_ik::mul(S, R));
        float got[4], dist = -1.0f;
        const char* err = calibrate(ring, 4, ring[lag].rawP, actor.v, got, &dist);
        check(!err, "calibration from a lagged slot", lag);
        check(dist < 1e-3f, "matched distance", dist, 0);
        float dot = 0;
        for (int c = 0; c < 4; ++c) dot += got[c] * R.v[c];
        check(std::fabs(std::fabs(dot) - 1.0f) < 1e-4f, "R independent of the lag", std::fabs(dot), 1);
    }
    // Refusals.
    float got[4], dist = 0;
    const float off[3] = {p[0], p[1] + 1.0f, p[2]};
    check(calibrate(ring, 4, off, S.v, got, &dist) != nullptr, "an actor off the socket", dist, kMatchUu);
    check(calibrate(ring, 0, p, S.v, got, &dist) != nullptr, "no compose");
    ring[3] = socket(p, arm_ik::normalized(arm_ik::mul(turn(1, 0, 0, 2), S))); // rolled about the socket
    check(calibrate(ring, 4, ring[0].rawP, S.v, got, &dist) != nullptr, "a gun turning about the socket");

    printf("barrel-compose: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
