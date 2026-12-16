#include "game/bioshock2r/menu_backdrop.h"

#include "core/util/log.h"

#include <windows.h>

namespace bvr::b2r {

void MenuBackdrop::tick(bool mainMenu) {
    static constexpr int32_t kFill[kFields] = {-960, -960, -540, 1920, 1080};
    int32_t* field[kFields]{};
    if ((!mainMenu && !on_) || !find(field)) return;
    __try {
        bool unset = true, ours = true;
        for (int i = 0; i < kFields; ++i) {
            unset = unset && *field[i] == 0;
            ours = ours && *field[i] == kFill[i];
        }
        // Another movie's own sizes are left alone, both ways.
        if (mainMenu ? unset : ours)
            for (int i = 0; i < kFields; ++i) *field[i] = mainMenu ? kFill[i] : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (mainMenu != on_) BVR_LOG("[menu] the main menu's backdrop %s", mainMenu ? "fills the screen" : "is done");
    on_ = mainMenu;
}

} // namespace bvr::b2r
