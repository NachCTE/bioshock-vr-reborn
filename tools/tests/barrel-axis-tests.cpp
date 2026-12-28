// barrel-axis-tests.cpp - host tests for src/game/bioshock1r/barrel_axis.h, which axis of a held gun is its barrel.
// Run `.\tools\host-test.ps1 barrel-axis`.
//
// What has to hold:
//   body   - the pick is the gun body's +X however the gun is turned, a gun caught mid reload included
//   socket - the muzzle socket's pick is its axis nearest the body's +X, for every way a socket can be authored;
//            none when no axis comes within 60 degrees, or the socket could not be read
#include "game/bioshock1r/barrel_axis.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace bvr::b1r::barrel_axis;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.3f want %.3f\n", what, got, want);
    }
}

// Rows: the X, Y and Z axes of a frame turned by yaw, then pitch (degrees).
static void turned(float yawDeg, float pitchDeg, float out[3][3]) {
    const float k = 3.14159265f / 180.0f;
    const float cy = std::cos(yawDeg * k), sy = std::sin(yawDeg * k), cp = std::cos(pitchDeg * k), sp = std::sin(pitchDeg * k);
    const float m[3][3] = {{cp * cy, cp * sy, sp}, {-sy, cy, 0}, {-sp * cy, -sp * sy, cp}};
    memcpy(out, m, sizeof m);
}

int main() {
    const float ray[3] = {1, 0, 0}; // where the player aims
    int sock = -1;
    float dot = 0;

    // body: the gun turned any way against the ray
    int oldRuleWrong = 0;
    for (int yaw = -180; yaw < 180; yaw += 30)
        for (int pitch = -90; pitch <= 90; pitch += 30) {
            float body[3][3];
            turned(float(yaw), float(pitch), body);
            const int got = pick(body, body, false, &sock, &dot);
            check(got == 0, "the body's +X, however the gun is turned", got, 0);
            if (nearest(body, ray, &dot) != 0) ++oldRuleWrong;
        }
    // NEGATIVE CONTROL: the axis nearest the fire ray, the rule before #217, is wrong for a gun turned away
    check(oldRuleWrong > 0, "control: nearest the ray picks another axis for a turned gun", oldRuleWrong, 1);

    // socket: each signed axis authored along the barrel in turn
    float body[3][3];
    turned(35, 20, body);
    for (int want = 0; want < 6; ++want) {
        const float s = want & 1 ? -1.0f : 1.0f;
        float socket[3][3];
        for (int c = 0; c < 3; ++c) {
            socket[want / 2][c] = s * body[0][c];
            socket[(want / 2 + 1) % 3][c] = s * body[1][c];
            socket[(want / 2 + 2) % 3][c] = body[2][c];
        }
        const int got = pick(socket, body, true, &sock, &dot);
        check(got == want && std::fabs(dot - 1.0f) < 1e-4f, "the socket axis along the body", got, want);
        check(pick(socket, body, false, &sock, &dot) == 0 && sock == want, "the body's pick ignores the socket", sock, want);
    }

    // none
    const float unread[3][3] = {};
    check(pick(unread, body, true, &sock, &dot) == kNone, "an unread socket gives no axis", sock, -1);
    const float skew[3][3] = {{0, 1, 0}, {0, 1, 0}, {0, 0.95f, 0.3f}}; // all across +X
    const float level[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    check(pick(skew, level, true, &sock, &dot) == kNone, "a socket with no axis along the body gives none", dot, 0);

    printf("barrel-axis: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
