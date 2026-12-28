#pragma once
// Which of the game's movies are screens to read, and where their drawing goes. No engine reads here
// (tools/tests/screens-tests.cpp).
#include <cstring>

#include "game/bioshock1r/patterns.h"

namespace bvr::b1r::screens {

inline bool contains_ci(const char* hay, const char* needle) {
    const size_t nl = strlen(needle);
    if (!nl) return false;
    for (const char* p = hay; *p; ++p)
        if (_strnicmp(p, needle, nl) == 0) return true;
    return false;
}

// Matched against the movie's path ("..\FlashMovies\PausePC.swf"), so "Hacking" also finds "hackingPC.swf".
inline constexpr const char* kPanelMovies[] = {
    "PausePC",  "ingamemanual", "Maps",         "craftingstation", "PlasmidTraining", "Hacking",
    "GeneBank", "PlasmidEquip", "PlasmiNow",    "Warning",         "ComboLock",
    "Bathysphere", "EndingMovie", "Credits",     "NTSCColorBars",
};

// Opened from the main menu's scene, these two stand on the flat screen instead (camera.cpp): the menu's sign would hang
// in front of a panel.
inline constexpr const char* kFlatOverMenuScene[] = {"Credits", "NTSCColorBars"};

inline bool is_panel_movie(const char* name, bool menuScene = false) {
    if (menuScene)
        for (const char* m : kFlatOverMenuScene)
            if (contains_ci(name, m)) return false;
    for (const char* m : kPanelMovies)
        if (contains_ci(name, m)) return true;
    return false;
}

// The film at the end of the game and the credits after it.
inline bool is_ending(const char* name) { return contains_ci(name, "EndingMovie") || contains_ci(name, "Credits"); }

struct PanelPlan {
    bool pause; // the world stops being shown: the flat screen, unless the panel rides
    bool rides; // the panel goes where the HUD's Menus row says, over the live world
};
// `scene`: a scripted scene is on; it pushes PausePC.swf by itself, which is no pause unless the `player` opened it.
// `canRide`: the Menus row is not the flat screen. The ending is a film. The game hides the HUD first, plays it from a
// scripted scene, and draws no world under it: without the flat screen it is stretched over the view.
inline PanelPlan panel_plan(bool up, bool ending, bool scene, bool player, bool canRide) {
    const bool pause = up && (ending || !scene || player);
    return {pause, pause && !ending && canRide};
}

// PausePC.swf's page is one of its first lists, not a page opened from one. An unreadable page (-1) counts as a list.
inline bool is_menu_list_page(int page) {
    return page < 0 || page == patterns::kPausePage || page == patterns::kPauseNoDlcPage || page == patterns::kMainMenuPage;
}

// What the game plays over the whole live view: the black of a fade, such as the one before a bathysphere leaves, or a film,
// such as the green one of a harvested Little Sister.
inline bool is_view_fade(const char* name) { return contains_ci(name, "FadeOut") || contains_ci(name, "FadeIn"); }
inline bool is_view_film(const char* name) { return contains_ci(name, "GenericBinkContainer") || is_view_fade(name); }

// The death's full-screen effects stay in the eye images. So does a `film` over the view: on the HUD panel it is cut up with
// the HUD's pieces. A fade over the live view is not one of these: the HUD is still drawn under it, and would cover the view
// too (hud_elements::set_view_fade). A screen that opens meanwhile (the first death's message) is there to be read: it keeps its panel. The
// revival ends this at once: the HUD is back, with the prompt for the doors.
inline bool hud_in_frame(bool dying, bool film, bool panelUp) { return (dying || film) && !panelUp; }

} // namespace bvr::b1r::screens
