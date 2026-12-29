#include "game/bioshock1r/shadow_pack.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"

#include <windows.h>

#include <MinHook.h>

#include <cstring>

namespace bvr::b1r::shadow_pack {
namespace {

using FindFn = int(__thiscall*)(Layout*, int node, uint32_t w, uint32_t h, int grow);
FindFn g_find = nullptr;
thread_local Finder t_finder; // the engine packs other layouts too, wherever it likes

int __fastcall FindDetour(Layout* layout, void*, int node, uint32_t w, uint32_t h, int grow) {
    if (node == 0) {
        node = t_finder.find(*layout, w, h, (grow & 0xFF) != 0);
        if (node == -1) return -1;
    }
    return g_find(layout, node, w, h, grow);
}

} // namespace

void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    if (!patterns::rva_trusted()) return; // another build of the exe: the engine searches by itself
    uint8_t* at = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + patterns::kAtlasFindRva;
    if (memcmp(at, patterns::kAtlasFindPrologue, sizeof patterns::kAtlasFindPrologue) != 0) {
        BVR_LOG("[shadows] REFUSED: RVA 0x%X does not begin as derived", patterns::kAtlasFindRva);
        return;
    }
    MH_STATUS st = MH_CreateHook(at, reinterpret_cast<void*>(&FindDetour), reinterpret_cast<void**>(&g_find));
    if (st == MH_OK) st = MH_EnableHook(at);
    if (st != MH_OK)
        BVR_LOG("[shadows] hook at RVA 0x%X failed: %s", patterns::kAtlasFindRva, MH_StatusToString(st));
}

} // namespace bvr::b1r::shadow_pack
