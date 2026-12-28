#include "swf_purge.h"
#include "swf_purge_gate.h"
#include "patterns.h"
#include "core/util/log.h"

#include <windows.h>
#include <MinHook.h>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::swf_purge {
namespace {

// Both are __thiscall without stack arguments: a __fastcall detour takes `this` in ecx and ignores edx.
using RunFn = uint32_t(__fastcall*)(void* self, void* edx);
using PurgeFn = void(__fastcall*)(void* self, void* edx);
RunFn g_run = nullptr;
PurgeFn g_purge = nullptr;
LoadingThread g_loading;

uint32_t __fastcall run_detour(void* self, void* edx) {
    const DWORD thread = GetCurrentThreadId();
    g_loading.enter(thread);
    const uint32_t result = g_run(self, edx);
    g_loading.leave(thread);
    return result;
}

void __fastcall purge_detour(void* self, void* edx) {
    if (g_loading.may_purge(GetCurrentThreadId())) g_purge(self, edx);
}

} // namespace

bool install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* run = const_cast<uint8_t*>(image.base) + patterns::kLoadingScreenRunRva;
    uint8_t* purge = const_cast<uint8_t*>(image.base) + patterns::kSwfTexturePurgeRva;
    const uint8_t* runTail = run + patterns::kLoadingScreenRunTailAt;
    if (!bvr::pattern_scan::is_memory_valid(run, patterns::kLoadingScreenRunTailAt + sizeof patterns::kLoadingScreenRunTail) ||
        !bvr::pattern_scan::is_memory_valid(purge, sizeof patterns::kSwfTexturePurgeHead) ||
        memcmp(run, patterns::kLoadingScreenRunHead, sizeof patterns::kLoadingScreenRunHead) != 0 ||
        memcmp(runTail, patterns::kLoadingScreenRunTail, sizeof patterns::kLoadingScreenRunTail) != 0 ||
        memcmp(purge, patterns::kSwfTexturePurgeHead, sizeof patterns::kSwfTexturePurgeHead) != 0) {
        BVR_LOG("[swfpurge] the loading screen's code does not match at RVA 0x%X / 0x%X - left as the game has it",
                patterns::kLoadingScreenRunRva, patterns::kSwfTexturePurgeRva);
        return false;
    }
    // The purge first: with only the other hook in, nothing would change.
    MH_STATUS st = MH_CreateHook(purge, reinterpret_cast<void*>(&purge_detour), reinterpret_cast<void**>(&g_purge));
    if (st == MH_OK) st = MH_EnableHook(purge);
    if (st == MH_OK) st = MH_CreateHook(run, reinterpret_cast<void*>(&run_detour), reinterpret_cast<void**>(&g_run));
    if (st == MH_OK) st = MH_EnableHook(run);
    if (st != MH_OK) {
        BVR_LOG("[swfpurge] hooking the loading screen failed: %s - left as the game has it", MH_StatusToString(st));
        return false;
    }
    BVR_LOG("[swfpurge] the loading screen's thread leaves the Flash textures alone (RVA 0x%X, 0x%X)",
            patterns::kLoadingScreenRunRva, patterns::kSwfTexturePurgeRva);
    return true;
}

} // namespace bvr::b1r::swf_purge
