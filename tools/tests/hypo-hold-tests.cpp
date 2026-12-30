// The reload button held for an EVE hypo (src/game/bioshock1r/hypo_hold.h): a short press reaches the game as one press,
// a hold injects once and never reaches it, and with nothing to inject the button is the game's from the first frame.
#include "game/bioshock1r/hypo_hold.h"

#include <cstdio>
#include <initializer_list>

using bvr::b1r::HypoHold;
using bvr::b1r::HypoSwap;

static int g_failed = 0;
static void check(bool ok, const char* what, int got, int want) {
    if (ok) return;
    ++g_failed;
    printf("FAIL %s: got %d, want %d\n", what, got, want);
}

struct Pad {
    HypoHold hold;
    uint64_t now = 1000;
    bool x = false;
    int presses = 0, injects = 0, downMs = 0;
    void run(bool down, bool ready, int ms, int step = 11) {
        for (int t = 0; t < ms; t += step, now += step) {
            const HypoHold::Out o = hold.step(down, ready, now);
            if (o.x && !x) ++presses;
            if (o.x) downMs += step;
            if (o.inject) ++injects;
            x = o.x;
        }
    }
    void expect(const char* what, int wantPresses, int wantInjects) {
        char s[96];
        snprintf(s, sizeof s, "%s: presses the game got", what);
        check(presses == wantPresses, s, presses, wantPresses);
        snprintf(s, sizeof s, "%s: injections", what);
        check(injects == wantInjects, s, injects, wantInjects);
        snprintf(s, sizeof s, "%s: the button left down", what);
        check(!x, s, x, 0);
    }
};

int main() {
    for (int step : {7, 11, 33, 50}) { // 144, 90, 30 and 20 reads a second
        Pad p;
        p.run(true, true, 150, step);
        check(!p.x, "short press: kept back while it could still be a hold", p.x, 0);
        p.run(false, true, 400, step);
        p.expect("short press", 1, 0);
        check(p.downMs >= 100, "short press: long enough for a slow game (ms)", p.downMs, 100);
    }
    {
        Pad p;
        p.run(true, true, 3000);
        p.run(false, true, 400);
        p.expect("long hold", 0, 1);
        p.run(true, true, 600);
        p.run(false, true, 400);
        p.expect("a second hold", 0, 2);
    }
    { // full bar, no hypo, a machine to hack, no gun + plasmid: as before, on the press and for as long as it is held
        Pad p;
        p.run(true, false, 1);
        check(p.x, "not ready: at the game on the first frame", p.x, 1);
        p.run(true, false, 2000);
        check(p.x, "not ready: still held", p.x, 1);
        p.run(true, true, 2000); // ready in the middle of the game's own press: still the game's
        p.run(false, true, 400);
        p.expect("not ready", 1, 0);
    }
    { // a hackable machine comes into view during the hold: the press goes to the game, nothing is injected
        Pad p;
        p.run(true, true, 200);
        p.run(true, false, 50);
        check(p.x, "hack in view mid-hold: at the game", p.x, 1);
        p.run(true, true, 1000);
        p.run(false, true, 400);
        p.expect("hack in view mid-hold", 1, 0);
    }
    { // two quick presses are two presses, also when the second starts before the first was handed on
        Pad p;
        p.run(true, true, 80);
        p.run(false, true, 50);
        p.run(true, true, 200);
        p.run(false, true, 400);
        p.expect("two quick presses", 2, 0);
    }
    { // the bar fills up at the injection while the button is still down: that hold stays taken
        Pad p;
        p.run(true, true, 600);
        p.run(true, false, 1000);
        p.run(false, false, 400);
        p.expect("held on past the injection", 0, 1);
    }
    { // the game's hands: plasmids, the hypo once they idle, the gun back once the injection is over
        HypoSwap s;
        using A = HypoSwap::Act;
        check(s.step(false, false, 1000) == A::None, "swap: nothing unasked", 1, 0);
        check(s.step(true, false, 1000) == A::Plasmids, "swap: the plasmids first", 0, 1);
        check(s.step(false, false, 1300) == A::None, "swap: waits for the hands", 1, 0);
        check(s.step(false, true, 1600) == A::Use, "swap: the hypo once they idle", 0, 1);
        check(s.step(false, true, 1611) == A::None, "swap: not back before the injection began", 1, 0);
        check(s.step(false, false, 1700) == A::None, "swap: not back during it", 1, 0);
        check(s.step(false, true, 3300) == A::Weapons, "swap: the gun back after it", 0, 1);
        check(s.step(false, true, 3311) == A::None, "swap: over", 1, 0);
        s.step(true, false, 5000); // refused by the game
        s.step(false, true, 5400);
        check(s.step(false, true, 5500) == A::None, "swap refused: waits a little", 1, 0);
        check(s.step(false, true, 6100) == A::Weapons, "swap refused: the gun back", 0, 1);
        s.step(true, false, 9000); // the switch never lands
        check(s.step(false, false, 12000) == A::Weapons, "swap stuck: given up", 0, 1);
        check(s.step(false, false, 12011) == A::None, "swap stuck: over", 1, 0);
    }
    { // negative control: the check sees a press that leaked
        const int before = g_failed;
        printf("  negative control, one FAIL expected: ");
        check(false, "control", 1, 0);
        if (g_failed != before + 1) return 2;
        g_failed = before;
    }
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
