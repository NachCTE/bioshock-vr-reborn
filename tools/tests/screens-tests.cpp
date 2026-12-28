// screens-tests.cpp - host tests for src/game/bioshock1r/screens_plan.h: which movies are screens to read, and what a
// death does to them. Run `.\tools\host-test.ps1 screens`.

#include "game/bioshock1r/screens_plan.h"

#include <cstdio>
#include <initializer_list>

using namespace bvr::b1r::screens;

static int g_checks = 0, g_fails = 0;
static void check(bool got, bool want, const char* what) {
    ++g_checks;
    if (got == want) return;
    ++g_fails;
    printf("  FAIL %s: got %d want %d\n", what, got, want);
}

int main() {
    // As the engine names them. A screen that is not known is cut into the HUD's pieces.
    for (const char* m : {"PausePC", "Maps", "craftingstation", "PlasmiNow", "PlasmidEquip", "GeneBank", "Hacking", "Warning",
                          "PlasmidTrainingContainer", "ingamemanual", "combolock"}) {
        char path[64];
        snprintf(path, sizeof(path), "..\\FlashMovies\\%s.swf", m);
        check(is_panel_movie(path), true, m);
    }
    for (const char* m : {"..\\FlashMovies\\HUDRadial.swf", "..\\FlashMovies\\HUDPC.swf", "..\\FlashMovies\\Fadeout.swf", ""})
        check(is_panel_movie(m), false, m);

    check(hud_in_frame(false, false, false), false, "in play the HUD is on its panel");
    check(hud_in_frame(true, false, false), true, "the death's effects stay in the frame");
    check(hud_in_frame(false, true, false), true, "its white fade does too");
    check(hud_in_frame(true, false, true), false, "the first death's message is a panel");
    check(hud_in_frame(false, true, true), false, "a menu opened under the fade is a panel");

    printf("screens: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails != 0;
}
