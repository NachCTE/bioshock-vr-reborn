// pair-drop-tests.cpp - host tests for src/core/vr/pair_drop.h: a stereo pair that missed its XR frame misses it whole.
// Run `.\tools\host-test.ps1 pair-drop`.
//
// Plays the unfocused present loop on a clock: a present waits up to 20 ms for the headset's next frame, one request at
// a time, and the left present keeps its frame open for the right one.
//
// What has to hold, for headsets of 10 to 120 frames a second and any drawing time:
//   whole    - no frame carries the right eye alone
//   live     - neither eye goes longer than a few frames without a new picture
//   control  - without the rule the left eye stands still for seconds, so the suite can fail
//   lone     - left presents with no right ones, and flat ones, still get frames
#include "core/vr/pair_drop.h"

#include <algorithm>
#include <cstdio>

static int g_checks = 0, g_fails = 0;

struct Result {
    double gap[2] = {0, 0}; // the longest time an eye went without a new picture, ms
    int alone = 0;          // frames with a right eye and an old left one
    int frames = 0;
};

// eyes: the presents in turn, repeated. work: ms the game draws before each present.
static Result play(double hz, double work, const int (&eyes)[2], bool rule) {
    const double period = 1000.0 / hz, deadline = 20.0;
    bvr::vr::PairDrop drop;
    Result r;
    double now = 0, last[2] = {0, 0}, due = 0;
    bool waiting = false, pairOpen = false;
    for (int i = 0; now < 10000.0; ++i) {
        const int eye = eyes[i % 2];
        now += work;
        bool frame = pairOpen;
        if (!frame && !(rule && drop.skip())) {
            if (!waiting) { waiting = true; due = std::max(due + period, now); }
            frame = due <= now + deadline;
            now = frame ? std::max(now, due) : now + deadline;
            if (frame) waiting = false;
        }
        if (!frame) { drop.no_frame(eye); continue; }
        ++r.frames;
        if (eye > 0 && !pairOpen) ++r.alone;
        pairOpen = eye < 0 && eyes[(i + 1) % 2] > 0;
        const int e = eye > 0 ? 1 : 0;
        r.gap[e] = std::max(r.gap[e], now - last[e]);
        last[e] = now;
    }
    for (int e = 0; e < 2; ++e) r.gap[e] = std::max(r.gap[e], now - last[e]);
    return r;
}

static void check(bool ok, const char* what, double hz, double work, const Result& r) {
    ++g_checks;
    if (ok) return;
    ++g_fails;
    printf("  FAIL %s: %.0f Hz, %.1f ms a present: gap left %.0f right %.0f ms, %d alone of %d frames\n", what, hz, work,
           r.gap[0], r.gap[1], r.alone, r.frames);
}

int main() {
    const int pair[2] = {-1, 1}, left[2] = {-1, -1}, flat[2] = {0, 0};
    double worst = 0;
    for (double hz : {10.0, 20.0, 30.0, 36.0, 40.0, 45.0, 60.0, 72.0, 90.0, 120.0})
        for (double work = 0.5; work <= 12.0; work += 0.5) {
            // the next frame, plus the presents until a left one can take it
            const double limit = 2.0 * (1000.0 / hz + 20.0 + 2.0 * work);
            const Result on = play(hz, work, pair, true), off = play(hz, work, pair, false);
            check(on.alone == 0, "whole", hz, work, on);
            check(on.gap[0] <= limit && on.gap[1] <= limit, "live", hz, work, on);
            worst = std::max(worst, off.gap[0]);
            for (const auto& eyes : {left, flat}) {
                const Result r = play(hz, work, {eyes[0], eyes[1]}, true);
                check(r.frames > 0 && r.gap[0] <= 2.0 * limit, "lone", hz, work, r);
            }
        }
    ++g_checks;
    if (worst < 1000.0) { ++g_fails; printf("  FAIL control: without the rule the left eye waits only %.0f ms\n", worst); }
    printf("pair-drop: %d checks, %d failed (without the rule the left eye stands up to %.0f ms)\n", g_checks, g_fails, worst);
    return g_fails ? 1 : 0;
}
