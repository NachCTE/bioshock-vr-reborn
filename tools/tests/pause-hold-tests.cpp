// The mod's own pause (src/game/bioshock1r/pause_hold.h): the game stands still while the F10 menu or the headset's
// menu is open, goes on when it closes, and a pause that is not ours is never touched.
#include "game/bioshock1r/pause_hold.h"

#include <cstdio>

using bvr::b1r::PauseHold;

static int g_failed = 0;
static void check(bool ok, const char* what, int got, int want) {
    if (ok) return;
    ++g_failed;
    printf("FAIL %s: got %d, want %d\n", what, got, want);
}

// The game's side: one pause flag, which SetPause and the game's own screens share.
struct Game {
    PauseHold hold;
    bool wanted = false, paused = false, gameplay = true, screenUp = false, refuses = false;
    uint64_t now = 1000;
    int pauses = 0, resumes = 0;
    void frames(int n) {
        for (int i = 0; i < n; ++i, now += 11) {
            const PauseHold::Act act = hold.step(wanted, paused, gameplay, screenUp, now);
            if (act == PauseHold::Act::Pause) {
                ++pauses;
                if (!refuses) hold.ours = paused = true;
            } else if (act == PauseHold::Act::Resume) {
                ++resumes;
                paused = false;
            }
        }
    }
    void expect(const char* what, bool wantPaused, int wantPauses, int wantResumes) {
        printf("  %s: paused %d, %d pause and %d resume calls\n", what, paused, pauses, resumes);
        check(paused == wantPaused, what, paused, wantPaused);
        check(pauses == wantPauses, what, pauses, wantPauses);
        check(resumes == wantResumes, what, resumes, wantResumes);
    }
};

int main() {
    {
        Game g;
        g.frames(50);
        g.expect("play", false, 0, 0);
        g.wanted = true;
        g.frames(500);
        g.expect("menu open", true, 1, 0);
        g.wanted = false;
        g.frames(50);
        g.expect("menu closed", false, 1, 1);
    }
    {
        Game g; // the headset's menu for one frame at a time
        for (int i = 0; i < 40; ++i) {
            g.wanted = i % 2 == 0;
            g.frames(1);
        }
        g.wanted = false;
        g.frames(1);
        check(!g.paused, "short flashes leave the game running", g.paused, 0);
        check(g.pauses == g.resumes, "short flashes: each pause is given back", g.resumes, g.pauses);
    }
    {
        Game g; // the player's own pause menu
        g.paused = g.screenUp = true;
        g.wanted = true;
        g.frames(100);
        g.wanted = false;
        g.frames(100);
        g.expect("over the pause menu", true, 0, 0);
    }
    {
        Game g; // a pause without a screen: the game's own
        g.paused = true;
        g.wanted = true;
        g.frames(100);
        g.wanted = false;
        g.frames(100);
        g.expect("over a pause of the game", true, 0, 0);
    }
    {
        Game g; // a machine stops the world without the pause flag
        g.screenUp = true;
        g.wanted = true;
        g.frames(100);
        g.expect("over a machine", false, 0, 0);
        g.screenUp = false;
        g.frames(100);
        g.expect("the machine closed under the menu", true, 1, 0);
    }
    {
        Game g; // a screen that opened over our pause and left the flag alone
        g.wanted = true;
        g.frames(10);
        g.screenUp = true;
        g.wanted = false;
        g.frames(100);
        g.expect("a screen over our pause", true, 1, 0);
        g.screenUp = false;
        g.frames(10);
        g.expect("that screen closed", false, 1, 1);
    }
    {
        Game g; // refused for a second, then accepted
        g.refuses = g.wanted = true;
        g.frames(91);
        check(g.pauses >= 4 && g.pauses <= 5, "calls in a refused second", g.pauses, 4);
        g.refuses = false;
        g.frames(30);
        check(g.paused, "accepted later", g.paused, 1);
    }
    {
        Game g; // a new level comes up running
        g.wanted = true;
        g.frames(10);
        g.wanted = false;
        g.paused = false;
        g.frames(10);
        g.expect("a new level", false, 1, 0);
    }
    {
        Game g;
        g.gameplay = false;
        g.wanted = true;
        g.frames(100);
        g.expect("outside play", false, 0, 0);
    }
    { // negative control: the check sees a game left paused
        const int before = g_failed;
        printf("  negative control, one FAIL expected: ");
        check(false, "control", 1, 0);
        if (g_failed != before + 1) return 2;
        g_failed = before;
    }
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
