// grenade-arc-tests.cpp - host tests for src/game/bioshock1r/grenade_arc.h, the grenade launcher's flight path for
// the aim dots. Run `.\tools\host-test.ps1 grenade-arc`.
//
// What has to hold:
//   ammo   - the frag grenade and the proximity mine fall at 2200 UU/s, the RPG flies straight at 1000; only the frag
//            grenade is damped; other ammo (another gun's) has no entry
//   flight - the closed form lands on Havok's own steps (gravity, damping, move, 60 a second) with and without damping;
//            damping shortens the flight; with no gravity and no damping it is the straight line
//   trace  - an open sky gives every sample; a floor cuts the path at the point the closed-form flight meets it, and a
//            body with a radius lands that much earlier, its last point on the floor
//   along  - the path is walked by length: its start, a point inside a piece, clamped at both ends
#include "game/bioshock1r/grenade_arc.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace bvr::b1r::grenade_arc;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.4f want %.4f\n", what, got, want);
    }
}
static bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

int main() {
    // ---- ammo ----
    const Ammo* frag = find("GrenadeLauncher_FragGrenade");
    const Ammo* mine = find("GrenadeLauncher_StickyGrenade");
    const Ammo* rpg = find("GrenadeLauncher_RPG");
    check(frag && frag->falls && frag->speedUu == 2200.0f, "frag: falls at 2200", frag ? frag->speedUu : -1, 2200);
    check(mine && mine->falls && mine->speedUu == 2200.0f, "mine: falls at 2200", mine ? mine->speedUu : -1, 2200);
    check(frag && frag->damping == 1.0f, "frag: damped 1/s", frag ? frag->damping : -1, 1);
    check(mine && mine->damping == 0.0f, "mine: not damped", mine ? mine->damping : -1, 0);
    check(rpg && !rpg->falls && rpg->speedUu == 1000.0f, "RPG: straight at 1000", rpg ? rpg->speedUu : -1, 1000);
    check(!find("MachineGun_Bullet") && !find(nullptr), "another gun's ammo: none");

    // ---- flight ----
    const float o[3] = {100, 200, 300}, d[3] = {0.6f, 0.0f, 0.8f};
    float p[3];
    // Havok's step, one at a time, for `steps` steps: the reference the closed form has to land on.
    auto stepped = [&](float damping, int steps, double out[3]) {
        double v[3] = {d[0] * 2200.0, d[1] * 2200.0, d[2] * 2200.0};
        for (int k = 0; k < 3; ++k) out[k] = o[k];
        const double h = 1.0 / 60.0;
        for (int i = 0; i < steps; ++i) {
            v[2] -= kGravityUu * h;
            for (int k = 0; k < 3; ++k) {
                v[k] *= 1.0 - damping * h;
                out[k] += v[k] * h;
            }
        }
    };
    for (float damping : {0.0f, 1.0f}) {
        for (int steps : {1, 27, 60, 180}) {
            double want[3];
            stepped(damping, steps, want);
            at(o, d, 2200, kGravityUu, damping, steps / 60.0f, p);
            char what[64];
            snprintf(what, sizeof what, "damping %.0f, %d steps: on Havok's step", damping, steps);
            check(near(p[0], float(want[0]), 0.05f) && near(p[2], float(want[2]), 0.05f), what, p[2], want[2]);
        }
    }
    // The measured frag shot (7-BossFight, 2026-12-19): 2028.2 / 24.9 / 852.0 UU/s, at (251.46, -656.8) 82 steps out.
    {
        const float so[3] = {-1240.24f, -399.14f, -817.95f};
        const float sd[3] = {2028.2f / 2200.0f, 24.9f / 2200.0f, 852.0f / 2200.0f};
        at(so, sd, 2200, kGravityUu, 1.0f, 82 / 60.0f, p);
        check(near(p[0], 251.46f, 1.0f) && near(p[2], -656.8f, 1.0f), "the measured frag after 82 steps", p[0], 251.46);
    }
    at(o, d, 2200, 0.0f, 0.0f, 1.0f, p);
    check(near(p[0], 100 + 1320, 1e-2f) && near(p[2], 300 + 1760, 1e-2f), "no gravity, no damping: the straight line",
          p[2], 2060);
    // Negative controls: gravity bends the line, damping shortens the flight.
    at(o, d, 2200, kGravityUu, 0.0f, 1.0f, p);
    check(!near(p[2], 300 + 1760, 1.0f), "gravity bends the line (control)", p[2], 2060);
    float q[3];
    at(o, d, 2200, kGravityUu, 1.0f, 1.0f, q);
    check(q[0] < p[0] - 100.0f, "damping shortens the flight (control)", q[0], p[0]);

    // ---- trace ----
    float pts[kPoints][3];
    auto sky = [](const float*, const float*, float len) { return len; };
    const Ammo level{"level", 2200, true, 0.0f, 0.0f}, body{"body", 2200, true, 0.0f, 10.0f};
    const Ammo straight{"straight", 1000, false, 0.0f, 0.0f};
    check(trace(o, d, level, kGravityUu, sky, pts) == kPoints, "open sky: every sample");
    at(o, d, 2200, kGravityUu, 0.0f, kStepS * (kPoints - 1), p);
    check(near(pts[kPoints - 1][2], p[2], 1e-2f), "open sky: the last sample is the 3 s point", pts[kPoints - 1][2],
          p[2]);
    // A floor at z = 0: launched level from 150 UU up, the grenade meets it after about sqrt(2 * 150 / g) s.
    const float lo[3] = {0, 0, 150}, ld[3] = {1, 0, 0};
    auto floor0 = [](const float* from, const float* u, float len) {
        if (u[2] >= 0.0f) return len;
        const float h = -from[2] / u[2];
        return h >= 0.0f && h < len ? h : len;
    };
    const int n = trace(lo, ld, level, kGravityUu, floor0, pts);
    const float tHit = std::sqrt(2.0f * 150.0f / kGravityUu);
    check(n >= 2 && n < kPoints, "a floor cuts the path", n, 0);
    check(near(pts[n - 1][2], 0.0f, 1e-3f), "the path ends on the floor", pts[n - 1][2], 0);
    // The chord undershoots the curve a little: within a few percent of the closed-form landing.
    check(near(pts[n - 1][0], 2200 * tHit, 0.03f * 2200 * tHit), "it lands where the flight meets the floor",
          pts[n - 1][0], 2200 * tHit);
    // RPG: straight, the same floor is never met going level.
    // A body 10 UU round lands when its centre is 10 UU up: sooner, and its last point is on the floor.
    const float landX = pts[n - 1][0];
    const int nb = trace(lo, ld, body, kGravityUu, floor0, pts);
    const float tBody = std::sqrt(2.0f * 140.0f / kGravityUu);
    check(nb >= 2 && near(pts[nb - 1][2], 0.0f, 1e-3f), "a body lands with its bottom on the floor", pts[nb - 1][2], 0);
    check(near(pts[nb - 1][0], 2200 * tBody, 0.03f * 2200 * tBody) && pts[nb - 1][0] < landX - 20.0f,
          "a body lands where its centre is its radius up, short of the centre's landing", pts[nb - 1][0],
          2200 * tBody);
    check(trace(lo, ld, straight, kGravityUu, floor0, pts) == kPoints,
          "a straight flight never meets a floor below it");

    // ---- along ----
    const float line[3][3] = {{0, 0, 0}, {10, 0, 0}, {10, 20, 0}};
    check(near(length(line, 3), 30.0f, 1e-4f), "length", length(line, 3), 30);
    along(line, 3, 15.0f, p);
    check(near(p[0], 10, 1e-4f) && near(p[1], 5, 1e-4f), "15 along: inside the second piece", p[1], 5);
    along(line, 3, -4.0f, p);
    check(near(p[0], 0, 1e-4f) && near(p[1], 0, 1e-4f), "before the start: the start", p[0], 0);
    along(line, 3, 99.0f, p);
    check(near(p[0], 10, 1e-4f) && near(p[1], 20, 1e-4f), "past the end: the end", p[1], 20);

    printf("grenade-arc: %d check(s), %d failure(s)\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
