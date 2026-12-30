// Host tests for src/game/bioshock1r/grip_tilt.h: the hand keeps one angle to the controller's ray. // tools\host-test.ps1 grip-tilt
#include "game/bioshock1r/grip_tilt.h"

#include <cmath>
#include <cstdio>

static int g_checks = 0, g_fails = 0;
static bool near(double got, double want, double by) { return std::fabs(got - want) <= by; }
static void check(bool ok, const char* what, double got, double want) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.3f want %.3f\n", what, got, want);
    }
}

using namespace bvr::b1r;

// Degrees the grip's forward stands above the aim ray.
static double above(const float grip[4], const float aim[4]) {
    const float fwd[3] = {0, 0, -1}, up[3] = {0, 1, 0};
    float g[3], a[3], u[3];
    bvr::xrmath::quat_rotate(grip[0], grip[1], grip[2], grip[3], fwd, g);
    bvr::xrmath::quat_rotate(aim[0], aim[1], aim[2], aim[3], fwd, a);
    bvr::xrmath::quat_rotate(aim[0], aim[1], aim[2], aim[3], up, u);
    return std::atan2(g[0] * u[0] + g[1] * u[1] + g[2] * u[2], g[0] * a[0] + g[1] * a[1] + g[2] * a[2]) * 57.29578;
}

int main() {
    // Any controller attitude; its aim is the runtime's angle below the grip.
    const float kAngles[] = {60.0f, 42.8f};
    const float turns[][3] = {{0, 0, 0}, {0.6f, 0, 0}, {-0.4f, 1.1f, 0.3f}, {0.9f, -2.0f, -1.2f}};
    for (const auto& t : turns) {
        float held[4];
        bvr::xrmath::xr_local_trim_quat(t[0], t[1], t[2], held);
        for (const float angle : kAngles) { // Touch in VDXR, Steam Frame in SteamVR
            float down[4], aim[4], grip[4];
            bvr::xrmath::quat_axis_angle(1, 0, 0, -angle / 57.29578f, down);
            bvr::xrmath::quat_mul(held, down, aim);
            check(near(above(held, aim), angle, 0.1), "control: the runtime's own grip has its own angle", above(held, aim), angle);
            touch_grip_from_aim(aim, grip);
            check(near(above(grip, aim), 60, 0.1), "the drawn hand's grip stands 60 degrees over the ray", above(grip, aim), 60);
            const double dot = std::fabs(grip[0] * held[0] + grip[1] * held[1] + grip[2] * held[2] + grip[3] * held[3]);
            const double moved = 2 * std::acos(dot > 1 ? 1 : dot) * 57.29578;
            check(near(moved, 60 - angle, 0.2), "a Touch grip stays, a Frame grip turns by the difference", moved, 60 - angle);
        }
    }
    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
