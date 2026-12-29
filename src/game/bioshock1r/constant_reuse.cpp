#include "game/bioshock1r/constant_reuse.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"

#include <windows.h>
#include <MinHook.h>

namespace bvr::b1r::constant_reuse {
namespace {

using UploadFn = void*(__fastcall*)(void* pool, void* edx, const void* data, uint32_t floats);
UploadFn g_upload = nullptr;

// The scene draws through one pool per stage; two more belong to each of the engine's side contexts, which upload a
// single float and are left alone. The only caller holds the device's critical section, so no lock of our own.
struct Stage {
    void* pool = nullptr;
    Last last;
};
Stage g_stage[2];
uint32_t g_oldest = 0;

void* __fastcall UploadDetour(void* pool, void* edx, const void* data, uint32_t floats) {
    if (floats <= 16) return g_upload(pool, edx, data, floats);
    Stage* s = g_stage[0].pool == pool ? &g_stage[0] : g_stage[1].pool == pool ? &g_stage[1] : nullptr;
    if (s) {
        if (void* buffer = s->last.find(*static_cast<const Ring* const*>(pool), data, floats)) return buffer;
    } else {
        s = &g_stage[g_oldest];
        g_oldest ^= 1;
        s->pool = pool;
    }
    void* buffer = g_upload(pool, edx, data, floats);
    s->last.store(data, floats, buffer);
    return buffer;
}

} // namespace

void install() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    if (!patterns::rva_trusted()) return; // another build of the exe: every draw uploads, as in the game
    uint8_t* target = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + patterns::kConstantUploadRva;
    if (memcmp(target, patterns::kConstantUploadPrologue, sizeof patterns::kConstantUploadPrologue) != 0) {
        BVR_LOG("[constants] REFUSED: RVA 0x%X does not begin as derived", patterns::kConstantUploadRva);
        return;
    }
    MH_STATUS st = MH_CreateHook(target, reinterpret_cast<void*>(&UploadDetour), reinterpret_cast<void**>(&g_upload));
    if (st == MH_OK) st = MH_EnableHook(target);
    BVR_LOG("[constants] a draw with the last draw's constants keeps their buffer: %s", MH_StatusToString(st));
}

} // namespace bvr::b1r::constant_reuse
