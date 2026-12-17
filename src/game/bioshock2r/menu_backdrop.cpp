#include "game/bioshock2r/menu_backdrop.h"

#include "core/util/log.h"

#include <windows.h>

#include <cstring>

namespace bvr::b2r {

void MenuBackdrop::tick(bool mainMenu, float pauseBand) {
    static constexpr int32_t kFill[kFields] = {-960, -960, -540, 1920, 1080};
    // The pause menu places the same movie in units of the frame, whatever its size: 1000 across and about 730 down,
    // from the centre. Measured with known sizes at 3012x3122 and 2400x1800 (2026-12-17). This puts it in the menus'
    // 16:9 band, at the scale the main menu's backdrop has there.
    int32_t pause[kFields]{};
    if (pauseBand > 0.0f) {
        const int32_t h = static_cast<int32_t>(730.0f * pauseBand + 0.5f);
        const int32_t band[kFields] = {-500, -500, -h / 2, 1000, h};
        memcpy(pause, band, sizeof band);
    }
    const int32_t* want = mainMenu ? kFill : pauseBand > 0.0f ? pause : nullptr;
    int32_t* field[kFields]{};
    if ((!want && !on_) || !find(field)) return;
    __try {
        bool unset = true, ours = on_;
        for (int i = 0; i < kFields; ++i) {
            unset = unset && *field[i] == 0;
            ours = ours && *field[i] == written_[i];
        }
        // Another movie's own sizes are left alone, both ways.
        if (want ? !(unset || ours) : !ours) {
            if (want) return;
        } else {
            for (int i = 0; i < kFields; ++i) *field[i] = want ? want[i] : 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    const bool on = want != nullptr;
    if (on != on_ || (on && memcmp(want, written_, sizeof written_) != 0))
        BVR_LOG("[menu] the %s menu's backdrop %s", mainMenu || (!on && wasMain_) ? "main" : "pause",
                on ? "fills the screen" : "is done");
    on_ = on;
    wasMain_ = mainMenu;
    if (on) memcpy(written_, want, sizeof written_);
}

} // namespace bvr::b2r
