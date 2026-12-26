#include "menu_online.h"
#include "menu_scene.h"
#include "patterns.h"
#include "screens.h"
#include "core/util/log.h"

#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::menu_online {
namespace {

// int32_t* __cdecl CreateContext(out, key, secret, options): the address of the service's handle, -1 for none.
using CreateFn = int32_t*(__cdecl*)(void* out, void* key, void* secret, void* options);
CreateFn g_original = nullptr;
std::atomic<bool> g_off{true};

// Decided once a run: a connection already made would go on without its menu.
bool off_this_run() {
    static const bool s_off = [] {
        const bool isOff = off();
        BVR_LOG("[menuonline] 2K services: %s", isOff ? "off, the game does not connect" : "the game's own");
        return isOff;
    }();
    return s_off;
}

int32_t* __cdecl detour(void* out, void* key, void* secret, void* options) {
    static int32_t s_none = -1;
    return off_this_run() ? &s_none : g_original(out, key, secret, options);
}

void hide_account(void* movie) {
    __try {
        void* iface = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + patterns::kFlashMovieInterfaceOffset);
        if (!iface) return;
        using SetVariableFn = void(__thiscall*)(void*, const char* path, const char* value);
        const SetVariableFn set = (*reinterpret_cast<SetVariableFn**>(iface))[patterns::kMovieInterfaceSetVariableSlot];
        if (memcmp(reinterpret_cast<const void*>(set), patterns::kMovieInterfaceSetVariableHead,
                   sizeof patterns::kMovieInterfaceSetVariableHead) != 0)
            return;
        set(iface, "_root.NXAccountOption._visible", "0");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

} // namespace

bool install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* target = const_cast<uint8_t*>(image.base) + patterns::kCreateOnlineContextRva;
    if (!bvr::pattern_scan::is_memory_valid(target, patterns::kCreateOnlineContextSizeAt +
                                                        sizeof patterns::kCreateOnlineContextSize) ||
        memcmp(target, patterns::kCreateOnlineContextHead, sizeof patterns::kCreateOnlineContextHead) != 0 ||
        memcmp(target + patterns::kCreateOnlineContextTailAt, patterns::kCreateOnlineContextTail,
               sizeof patterns::kCreateOnlineContextTail) != 0 ||
        memcmp(target + patterns::kCreateOnlineContextSizeAt, patterns::kCreateOnlineContextSize,
               sizeof patterns::kCreateOnlineContextSize) != 0) {
        BVR_LOG("[menuonline] the 2K connection does not match at RVA 0x%X - the services stay",
                patterns::kCreateOnlineContextRva);
        return false;
    }
    MH_STATUS st = MH_CreateHook(target, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original));
    if (st == MH_OK) st = MH_EnableHook(target);
    if (st != MH_OK) {
        BVR_LOG("[menuonline] hooking the 2K connection failed: %s - the services stay", MH_StatusToString(st));
        g_original = nullptr;
        return false;
    }
    BVR_LOG("[menuonline] the 2K connection hooked at %p (RVA 0x%X)", target, patterns::kCreateOnlineContextRva);
    return true;
}

void set_off(bool on) { g_off.store(on, std::memory_order_relaxed); }
bool off() { return g_off.load(std::memory_order_relaxed); }

// The page's script shows the clip each time the page opens. Elsewhere in the movie there is no such clip.
void on_movie_advanced(void* movie) {
    if (!g_original || !strstr(screens::top_movie(), "PausePC") ||
        menu_scene::movie_page(movie) != patterns::kMainMenuPage || !off_this_run())
        return;
    hide_account(movie);
}

} // namespace bvr::b1r::menu_online
