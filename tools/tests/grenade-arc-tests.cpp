// grenade-arc-tests.cpp - host tests for src/game/bioshock1r/grenade_arc.h, the grenade launcher's flight path for
// the aim dots. Run `.\tools\host-test.ps1 grenade-arc`.
//
// What has to hold:
//   ammo   - the frag grenade and the proximity mine fall at 2200 UU/s, the RPG flies straight at 1000; other ammo
//            (another gun's) has no entry
//   flight - a point t seconds out is the launch line minus g t^2 / 2 straight down; with no gravity it is the line
//   trace  - an open sky gives every sample; a floor cuts the path at the point the closed-form flight meets it
//   along  - the path is walked by length: its start, a point inside a piece, clamped at both ends
#include "game/bioshock1r/grenade_arc.h"

#include <cmath>
#include <cstdio>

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
    check(rpg && !rpg->falls && rpg->speedUu == 1000.0f, "RPG: straight at 1000", rpg ? rpg->speedUu : -1, 1000);
    check(!find("MachineGun_Bullet") && !find(nullptr), "another gun's ammo: none");

    // ---- flight ----
    const float o[3] = {100, 200, 300}, d[3] = {0.6f, 0.0f, 0.8f};
    float p[3];
    at(o, d, 2200, kGravityUu, 1.0f, p);
    check(near(p[0], 100 + 1320, 1e-2f), "x after 1 s", p[0], 1420);
    check(near(p[2], 300 + 1760 - 0.5f * kGravityUu, 1e-2f), "z after 1 s: up 1760, down g/2", p[2],
          300 + 1760 - 0.5f * kGravityUu);
    at(o, d, 2200, 0.0f, 1.0f, p);
    check(near(p[2], 300 + 1760, 1e-2f), "no gravity: the straight line", p[2], 2060);
    // Negative control: with gravity the point is NOT on the straight line.
    at(o, d, 2200, kGravityUu, 1.0f, p);
    check(!near(p[2], 300 + 1760, 1.0f), "gravity bends the line (control)", p[2], 2060);

    // ---- trace ----
    float pts[kPoints][3];
    auto sky = [](const float*, const float*, float len) { return len; };
    check(trace(o, d, 2200, kGravityUu, sky, pts) == kPoints, "open sky: every sample");
    check(near(pts[kPoints - 1][2], o[2] + 0.8f * 2200 * 3.0f - 0.5f * kGravityUu * 9.0f, 0.5f),
          "open sky: the last sample is the 3 s point", pts[kPoints - 1][2],
          o[2] + 0.8f * 2200 * 3.0f - 0.5f * kGravityUu * 9.0f);
    // A floor at z = 0: launched level from 150 UU up, the grenade meets it after sqrt(2 * 150 / g) s.
    const float lo[3] = {0, 0, 150}, ld[3] = {1, 0, 0};
    auto floor0 = [](const float* from, const float* u, float len) {
        if (u[2] >= 0.0f) return len;
        const float h = -from[2] / u[2];
        return h >= 0.0f && h < len ? h : len;
    };
    const int n = trace(lo, ld, 2200, kGravityUu, floor0, pts);
    const float tHit = std::sqrt(2.0f * 150.0f / kGravityUu);
    check(n >= 2 && n < kPoints, "a floor cuts the path", n, 0);
    check(near(pts[n - 1][2], 0.0f, 1e-3f), "the path ends on the floor", pts[n - 1][2], 0);
    // The chord undershoots the curve a little: within a few percent of the closed-form landing.
    check(near(pts[n - 1][0], 2200 * tHit, 0.03f * 2200 * tHit), "it lands where the flight meets the floor",
          pts[n - 1][0], 2200 * tHit);
    // RPG: straight, the same floor is never met going level.
    check(trace(lo, ld, 1000, 0.0f, floor0, pts) == kPoints, "a straight flight never meets a floor below it");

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
