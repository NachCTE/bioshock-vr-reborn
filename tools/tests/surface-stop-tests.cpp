// surface-stop-tests.cpp - host tests for src/game/bioshock1r/surface_stop.h, which surface stops the head (and closes
// the comfort veil), a hand and the gun. Run `.\tools\host-test.ps1 surface-stop`.
//
// What has to hold:
//   volume  - a blocking volume alone never stops the head, however deep the head is in it
//   behind  - a wall behind a volume stops the head where the box trace alone would, straight on and at a slant
//   inside  - a hand already in a volume, from the wrist to the gun, still moves freely there and stops at a wall
//   wall    - with no volume the box trace's own answer is used
#include "game/bioshock1r/surface_stop.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace bvr::b1r::surface_stop;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.4f want %.4f\n", what, got, want);
    }
}

// A world of planes facing +x: everything at x < plane is solid. The engine's rule: a line passes through a volume.
struct Plane {
    float x;
    bool visible;
};
struct World {
    std::vector<Plane> planes;
    Hit operator()(const float a[3], const float b[3], float extent) const {
        Hit best;
        float bestT = 1.0f;
        for (const Plane& p : planes) {
            if (extent == 0.0f && !p.visible) continue;
            const float x = p.x + extent;
            if (b[0] >= x || a[0] <= b[0]) continue;
            const float t = std::fmax(0.0f, (a[0] - x) / (a[0] - b[0]));
            if (t > bestT || (best.any && t == bestT)) continue;
            bestT = t;
            best.any = true;
            best.visible = p.visible;
            for (int i = 0; i < 3; ++i) best.at[i] = a[i] + (b[i] - a[i]) * t;
            best.normal[0] = 1.0f;
        }
        return best;
    }
};

int main() {
    constexpr float kBox = 14.0f;
    float stop[3] = {}, n[3] = {};
    // ---- volume: measured on 1-Medical, the volume 33 behind the body's eye and the wall 170 behind it ----
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    const World open{{{-33.4f, false}, {-169.8f, true}}};
    const float back[3] = {-22.8f, -26.6f, 28.0f};
    check(open(eye, back, kBox).any, "control: the box alone does meet the volume");
    check(!find(eye, back, kBox, open, stop, n), "a head leaned back to a volume: nothing");
    const float through[3] = {-80.0f, 0.0f, 28.0f};
    check(!find(eye, through, kBox, open, stop, n), "a head past a volume: nothing");

    // ---- behind: a volume in front of a wall changes nothing about the wall ----
    for (const float* h : {back, through}) {
        const World both{{{-28.0f, false}, {-34.0f, true}}};
        const World wall{{{-34.0f, true}}};
        float want[3] = {};
        const bool w = find(eye, h, kBox, wall, want, n);
        const bool g = find(eye, h, kBox, both, stop, n);
        check(w && g, "a wall behind a volume stops the head", g, w);
        for (int i = 0; i < 3; ++i) check(std::fabs(stop[i] - want[i]) < 0.01f, "where the wall alone would", stop[i], want[i]);
    }
    const float near_[3] = {-15.0f, 0.0f, 0.0f};
    const World deep{{{-28.0f, false}, {-34.0f, true}}};
    check(!find(eye, near_, kBox, deep, stop, n), "the wall still out of the box's reach: nothing");

    // ---- inside: the hand's box, a link that starts past the volume's face ----
    constexpr float kHand = 4.0f;
    const World past{{{-28.0f, false}, {-60.0f, true}}};
    const float wrist[3] = {-40.0f, 0.0f, 0.0f}, tip[3] = {-50.0f, 5.0f, 0.0f}, deepTip[3] = {-70.0f, 0.0f, 0.0f};
    check(past(wrist, tip, kHand).any, "control: the box alone is held in the volume");
    check(!find(wrist, tip, kHand, past, stop, n), "a hand inside a volume: free");
    check(find(wrist, deepTip, kHand, past, stop, n), "and stopped by the wall in it");
    check(std::fabs(stop[0] + 56.0f) < 0.01f, "the box's half size before that wall", stop[0], -56);
    check(n[0] == 1.0f && n[1] == 0.0f && n[2] == 0.0f, "with the wall's normal", n[0], 1);

    // ---- wall ----
    const World wall{{{-34.0f, true}}};
    const float into[3] = {-30.0f, 0.0f, 0.0f};
    check(find(eye, into, kBox, wall, stop, n), "a wall stops the head");
    check(std::fabs(stop[0] + 20.0f) < 0.01f, "the box's half size before it", stop[0], -20);
    check(!find(eye, eye, kBox, World{{{5.0f, false}}}, stop, n), "no lean inside a volume: nothing");

    printf("surface-stop: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
