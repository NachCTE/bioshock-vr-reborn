#pragma once
// Which of the game's movies are screens to read. No engine reads here (tools/tests/screens-tests.cpp).
#include <cstring>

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
};

inline bool is_panel_movie(const char* name) {
    for (const char* m : kPanelMovies)
        if (contains_ci(name, m)) return true;
    return false;
}

} // namespace bvr::b1r::screens
