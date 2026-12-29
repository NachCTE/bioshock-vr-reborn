// texture-order-turn-tests.cpp - host tests for src/game/bioshock1r/texture_order_turn.h, which eye's build orders the
// texture streaming. Run `.\tools\host-test.ps1 texture-order-turn`.
#include "game/bioshock1r/texture_order_turn.h"

#include <cstdio>
#include <cstring>

using bvr::b1r::TextureOrderTurn;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, const char* got, const char* want) {
    ++g_checks;
    if (strcmp(got, want) != 0) {
        ++g_fails;
        printf("  FAIL %s: got %s want %s\n", what, got, want);
    }
}

// Plays frames of one ('1') or two ('2') builds. Out: which build ran the pass, per frame - L, R, B(oth) or '-'.
static const char* play(TextureOrderTurn& turn, const char* frames) {
    static char out[64];
    size_t n = 0;
    for (; frames[n]; ++n) {
        const bool left = turn.first();
        const bool right = frames[n] == '2' && turn.second();
        out[n] = left && right ? 'B' : left ? 'L' : right ? 'R' : '-';
    }
    out[n] = 0;
    return out;
}

int main() {
    { TextureOrderTurn t; check("one pass a frame, the eyes in turn", play(t, "222222"), "LRLRLR"); }
    { TextureOrderTurn t; check("single builds always run it", play(t, "1111"), "LLLL"); }
    // Stereo stops doubling on the frame whose pass was the second's: that one frame goes without, no other does.
    { TextureOrderTurn t; check("the second build stops coming", play(t, "21111"), "L-LLL"); }
    { TextureOrderTurn t; check("and comes back", play(t, "2112222"), "L-LLRLR"); }
    { TextureOrderTurn t; check("every other frame doubled", play(t, "21212121"), "L-L-L-L-"); }
    // More than one pass inside one second build: the first of them decides, the rest are repeats.
    {
        TextureOrderTurn t;
        play(t, "2");
        t.first();
        char got[3] = {t.second() ? 'R' : '-', t.second() ? 'R' : '-', 0};
        check("a repeat in the second build", got, "R-");
    }
    // Negative control: the check can fail.
    {
        TextureOrderTurn t;
        ++g_checks;
        if (strcmp(play(t, "22"), "BB") == 0) { ++g_fails; printf("  FAIL control: both builds ran it\n"); }
    }

    printf("texture-order-turn: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
