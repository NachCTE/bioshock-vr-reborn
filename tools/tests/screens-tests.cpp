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
                          "PlasmidTrainingContainer", "ingamemanual", "combolock", "Bathysphere", "EndingMovieSavedGatherers",
                          "EndingMovieHarvestedGatherers", "CreditsContainer", "NTSCColorBars"}) {
        char path[64];
        snprintf(path, sizeof(path), "..\\FlashMovies\\%s.swf", m);
        check(is_panel_movie(path), true, m);
    }
    for (const char* m : {"..\\FlashMovies\\HUDRadial.swf", "..\\FlashMovies\\HUDPC.swf", "..\\FlashMovies\\Fadeout.swf", ""})
        check(is_panel_movie(m), false, m);
    for (const char* m : {"..\\FlashMovies\\CreditsContainer.swf", "..\\FlashMovies\\NTSCColorBars.swf"})
        check(is_panel_movie(m, true), false, "from the main menu's scene: the flat screen");
    check(is_panel_movie("..\\FlashMovies\\PausePC.swf", true), true, "the main menu itself is a panel");

    check(is_view_film("..\\FlashMovies\\GenericBinkContainer.swf"), true, "the harvest's film is over the view");
    check(is_view_film("..\\FlashMovies\\Fadeout.swf"), true, "the fade before a bathysphere leaves is over the view");
    check(is_view_fade("..\\FlashMovies\\Fadeout.swf"), true, "a fade is shown alone, without the HUD under it");
    check(is_view_fade("..\\FlashMovies\\GenericBinkContainer.swf"), false, "a film is no fade: it stays in the frame");
    for (const char* m : {"..\\FlashMovies\\HUDRadial.swf", "..\\FlashMovies\\PlasmidTrainingContainer.swf", ""})
        check(is_view_film(m), false, m);

    check(hud_in_frame(false, false, false), false, "in play, from the revival on, the HUD is on its panel");
    check(hud_in_frame(true, false, false), true, "the death's effects stay in the frame");
    check(hud_in_frame(true, false, true), false, "the first death's message is a panel");
    check(hud_in_frame(false, true, false), true, "a film stays in the frame");
    check(hud_in_frame(false, true, true), false, "a screen over a film is a panel");

    for (const char* m : {"..\\FlashMovies\\EndingMovieSavedGatherers.swf", "..\\FlashMovies\\EndingMovieHarvestedGatherers.swf",
                          "..\\FlashMovies\\CreditsContainer.swf"})
        check(is_ending(m), true, m);
    for (const char* m : {"..\\FlashMovies\\PausePC.swf", "..\\FlashMovies\\GenericBinkContainer.swf", ""})
        check(is_ending(m), false, m);
    for (const bool scene : {false, true}) {
        const PanelPlan end = panel_plan(true, true, scene, false, true);
        check(end.pause && !end.rides, true, "the ending is on the flat screen, in a scripted scene or not");
    }
    check(panel_plan(true, false, false, true, true).rides, true, "the pause menu goes where its row says");
    check(panel_plan(true, false, false, true, false).rides, false, "the flat screen, if its row says so");
    check(panel_plan(true, false, true, false, true).pause, false, "a panel a scene pushed is no pause");
    check(panel_plan(true, false, true, true, true).pause, true, "a pause the player makes in a scene is one");
    check(panel_plan(false, true, false, true, true).pause, false, "no panel, no pause");

    // Where the "VR settings" button shows.
    for (int page : {1, 47, 28, -1}) check(is_menu_list_page(page), true, "a list page");
    for (int page : {18, 5, 4, 2, 3, 0, 48}) check(is_menu_list_page(page), false, "a sub-page"); // 18 Load Game, 5 Options

    printf("screens: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails != 0;
}
