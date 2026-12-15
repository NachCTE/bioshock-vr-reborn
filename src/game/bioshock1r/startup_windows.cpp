#include "game/bioshock1r/startup_windows.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"
#include "game/shared/startup_windows.h"

#include <windows.h>
#include <MinHook.h>

#include <cstring>

namespace bvr::b1r::startup_windows {
namespace {

// The engine hides the cursor and locks it inside the window, so nobody could drag the window or leave it. A VR game has
// no use for mouse look.
void __fastcall SetMouseCaptureDetour(void*, void*, int, int, int) {}

// The engine starts with the mouse as the active device, and any key press brings it back, so the menus showed their
// cursor in the headset until the controllers were read. The jump over the cursor becomes unconditional.
bool hide_menu_cursor(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* test = const_cast<uint8_t*>(image.base) + patterns::kMovieCursorTestRva;
    if (!bvr::pattern_scan::is_memory_valid(test, sizeof patterns::kMovieCursorTest) ||
        memcmp(test, patterns::kMovieCursorTest, sizeof patterns::kMovieCursorTest) != 0)
        return false;
    uint8_t* jump = test + sizeof patterns::kMovieCursorTest - 1;
    DWORD old = 0;
    if (!VirtualProtect(jump, 1, PAGE_EXECUTE_READWRITE, &old)) return false;
    *jump = 0xEB;
    VirtualProtect(jump, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), jump, 1);
    return true;
}

bvr::game::StartupWindows g_windows(patterns::kSplashDialogId, patterns::kGameWindowClass);

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* capture = const_cast<uint8_t*>(image.base) + patterns::kSetMouseCaptureRva;
    if (!bvr::pattern_scan::is_memory_valid(capture, sizeof patterns::kSetMouseCaptureHead) ||
        memcmp(capture, patterns::kSetMouseCaptureHead, sizeof patterns::kSetMouseCaptureHead) != 0 ||
        MH_CreateHook(capture, reinterpret_cast<void*>(&SetMouseCaptureDetour), nullptr) != MH_OK ||
        MH_QueueEnableHook(capture) != MH_OK)
        BVR_LOG("[b1r] the engine's mouse capture is not hooked, the cursor stays locked in the game window");
    g_windows.install(image); // applies the queued capture hook with its own
    if (!hide_menu_cursor(image)) BVR_LOG("[b1r] the menu's mouse cursor is not hidden");
}

} // namespace bvr::b1r::startup_windows
