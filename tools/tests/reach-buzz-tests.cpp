// The reach cue (src/game/bioshock1r/reach_buzz.h): one knock per entry into the reach, or the steady buzz.
#include "game/bioshock1r/reach_buzz.h"

#include <cstdio>

using bvr::b1r::ReachBuzz;

static int g_failed = 0;

// Stays in reach from `from` for `forMs`, asked every 8 ms; how many pulses go out.
static int stay(ReachBuzz& b, uint64_t from, uint64_t forMs) {
    int sent = 0;
    for (uint64_t t = from; t < from + forMs; t += 8) {
        float amp = 0.35f;
        int ms = 60;
        if (b.step(t, 50, amp, ms)) ++sent;
    }
    return sent;
}

static void check(const char* what, int got, int lo, int hi) {
    if (got >= lo && got <= hi) return;
    ++g_failed;
    printf("FAIL %s: got %d, want %d..%d\n", what, got, lo, hi);
}

int main() {
    ReachBuzz b;
    check("tap: one knock while the hand stays", stay(b, 1000, 1000), 1, 1);
    check("tap: a gap shorter than the hand leaving is the same visit", stay(b, 2100, 100), 0, 0);
    check("tap: a new knock after leaving", stay(b, 3000, 500), 1, 1);
    bvr::b1r::g_reachBuzzContinuous = true;
    ReachBuzz c;
    check("continuous: it keeps buzzing", stay(c, 1000, 1000), 15, 20);
    printf("reach-buzz: %d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
