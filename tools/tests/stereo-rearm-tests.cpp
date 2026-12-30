// stereo-rearm-tests.cpp - host tests for src/game/bioshock1r/stereo_rearm.h: stereo comes back after a load the
// watchdog took for a deadlock, at any frame rate, and stays off while nothing moves.
// Run `.\tools\host-test.ps1 stereo-rearm`.
#include "game/bioshock1r/stereo_rearm.h"

#include <cstdio>

using bvr::b1r::StereoRearm;

static int g_checks = 0, g_failed = 0;
static void check(const char* what, int got, int lo, int hi) {
    ++g_checks;
    if (got >= lo && got <= hi) return;
    ++g_failed;
    printf("FAIL %s: got %d, want %d to %d\n", what, got, lo, hi);
}

// Milliseconds until stereo is back when a frame comes every `frameMs`, or -1 within `forMs`.
static int back_after(int frameMs, int forMs) {
    StereoRearm r;
    int last = 0;
    for (int now = 100; now <= forMs; now += 100) {
        const int frames = frameMs > 0 ? now / frameMs : 0;
        const bool moving = frames != last;
        last = frames;
        if (r.step(moving)) return now;
    }
    return -1;
}

int main() {
    check("144 fps", back_after(7, 60000), 100, 1000);
    check("20 fps", back_after(50, 60000), 100, 1000);
    check("7 fps, the headset is off", back_after(143, 60000), 100, 1000);
    check("2 fps", back_after(500, 60000), 100, 3000);
    check("nothing moves", back_after(0, 60000), -1, -1);
    check("control: one frame in 1.5 s is a stall each time", back_after(1500, 60000), -1, -1);
    {
        StereoRearm r; // moves before a stall do not count after it
        for (int i = 0; i < 4; ++i) r.step(true);
        for (int i = 0; i < StereoRearm::kStillTicks; ++i) r.step(false);
        check("one frame after a stall", r.step(true), 0, 0);
    }
    printf("stereo-rearm: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
