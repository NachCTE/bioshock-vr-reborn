#include "game/bioshock2r/menu_pause.h"

#include "core/ui/overlay.h"
#include "core/util/log.h"

#include <windows.h>

namespace bvr::b2r {

void MenuPause::tick(bool allowed) {
    const bool menu = bvr::overlay::visible();
    if (!menu && !ours_) return;
    const State now = state();
    if (now == State::Unknown) return;
    if (now == State::Running) ours_ = false; // resumed by the game, or a new level
    if (menu) {
        const uint64_t ms = GetTickCount64();
        if (now == State::Paused || !allowed || ms < nextTryMs_) return;
        nextTryMs_ = ms + 250; // the game refuses while the player dies or teleports
        ours_ = set_paused(true);
        if (ours_) BVR_LOG("[menu] game paused while the menu is up");
    } else if (ours_) {
        ours_ = false;
        if (handed_over()) return;
        set_paused(false);
        BVR_LOG("[menu] menu closed, game resumed");
    }
}

} // namespace bvr::b2r
