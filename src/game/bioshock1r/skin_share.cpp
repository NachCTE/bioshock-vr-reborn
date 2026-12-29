#include "game/bioshock1r/skin_share.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/scenedraw.h"
#include "game/bioshock1r/skin_kernel.h"
#include "game/bioshock1r/skin_share_pool.h"

#include <windows.h>
#include <MinHook.h>

#include <atomic>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::skin_share {
namespace {

using ResetFn = void(__fastcall*)(uint8_t* device, void* edx);
using DispatchFn = void(__fastcall*)(void* device, void* edx, uint8_t** streams, int count);
using SizeFn = int(__fastcall*)(void* stream, void* edx);

ResetFn g_reset = nullptr;
DispatchFn g_dispatch = nullptr;
const uint8_t* g_base = nullptr;
bool g_installed = false;
std::atomic<bool> g_on{true};

// Per eye, since the last status line: dispatch calls, streams handed in, streams that kept their buffer, time.
struct Totals {
    std::atomic<uint32_t> calls{0}, streams{0}, kept{0}, resized{0};
    std::atomic<uint64_t> ticks{0};
};
Totals g_eye[2];

void __fastcall ResetDetour(uint8_t* device, void* edx) {
    if (g_on.load(std::memory_order_relaxed) && scenedraw::in_second_build())
        release_all_but_skins(device, g_base + patterns::kSkinStreamVtableRva,
                              g_base + patterns::kDynVertexBufferVtableRva);
    else
        g_reset(device, edx);
}

void __fastcall DispatchDetour(void* device, void* edx, uint8_t** streams, int count) {
    Totals& t = g_eye[scenedraw::in_second_build() ? 1 : 0];
    for (int i = 0; i < count; ++i) {
        uint8_t* buffer = at<uint8_t*>(streams[i], patterns::kStreamBufferOffset);
        if (!buffer) continue;
        const SizeFn size = at<SizeFn*>(streams[i], 0)[patterns::kStreamSizeSlot];
        (keep_or_detach(buffer, size(streams[i], nullptr)) ? t.kept : t.resized).fetch_add(1, std::memory_order_relaxed);
    }
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    g_dispatch(device, edx, streams, count);
    QueryPerformanceCounter(&b);
    t.calls.fetch_add(1, std::memory_order_relaxed);
    t.streams.fetch_add(count, std::memory_order_relaxed);
    t.ticks.fetch_add(b.QuadPart - a.QuadPart, std::memory_order_relaxed);
}

void __cdecl skin_vertices(const uint8_t* rigid, int rigidCount, const uint8_t* skinned, int skinnedCount,
                           const uint8_t* palette, uint8_t* out) {
    skin_kernel::run(rigid, rigidCount, skinned, skinnedCount, palette, out);
}

// The engine's own convention (patterns.h, kSkinVerticesRva) to cdecl.
__declspec(naked) void SkinVerticesDetour() {
    __asm {
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push edx
        push ecx
        call skin_vertices
        add esp, 24
        ret
    }
}

template <size_t N>
bool hook(uint32_t rva, const uint8_t (&prologue)[N], void* detour, void** original) {
    void* target = const_cast<uint8_t*>(g_base) + rva;
    if (memcmp(target, prologue, N) != 0) {
        BVR_LOG("[skinshare] REFUSED: RVA 0x%X does not begin as derived", rva);
        return false;
    }
    MH_STATUS st = MH_CreateHook(target, detour, original);
    if (st == MH_OK || st == MH_ERROR_ALREADY_CREATED) st = MH_EnableHook(target);
    if (st == MH_OK || st == MH_ERROR_ENABLED) return true;
    BVR_LOG("[skinshare] hook at RVA 0x%X failed: %s", rva, MH_StatusToString(st));
    return false;
}

void log_status() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    for (int e = 0; e < 2; ++e) {
        Totals& t = g_eye[e];
        const uint32_t calls = t.calls.exchange(0, std::memory_order_relaxed);
        const double n = calls ? calls : 1;
        const double ms = 1000.0 * static_cast<double>(t.ticks.exchange(0, std::memory_order_relaxed)) / f.QuadPart;
        BVR_LOG("[skinshare] %s, eye %d: %u dispatches, each %.1f streams, %.1f kept, %.3f ms; %u changed size",
                !g_installed ? "NOT HOOKED" : g_on.load(std::memory_order_relaxed) ? "on" : "off", e + 1, calls,
                t.streams.exchange(0, std::memory_order_relaxed) / n, t.kept.exchange(0, std::memory_order_relaxed) / n,
                ms / n, t.resized.exchange(0, std::memory_order_relaxed));
    }
}

} // namespace

void install() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    g_base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    if (!patterns::rva_trusted()) return; // another build of the exe: each eye skins its own
    // The dispatch first: its size check has to be there before any buffer is kept.
    g_installed = hook(patterns::kSkinDispatchRva, patterns::kDynPoolPrologue,
                       reinterpret_cast<void*>(&DispatchDetour), reinterpret_cast<void**>(&g_dispatch)) &&
                  hook(patterns::kDynPoolResetRva, patterns::kDynPoolPrologue, reinterpret_cast<void*>(&ResetDetour),
                       reinterpret_cast<void**>(&g_reset));
    if (g_installed) BVR_LOG("[skinshare] hooked: the second eye keeps the meshes the first one skinned");
    if (hook(patterns::kSkinVerticesRva, patterns::kSkinVerticesPrologue,
             reinterpret_cast<void*>(&SkinVerticesDetour), nullptr))
        BVR_LOG("[skinshare] the vertex skinner is ours");
}

void handle_command(const char* args) {
    log_status();
    if (strncmp(args, "on", 2) == 0) g_on.store(true, std::memory_order_relaxed);
    if (strncmp(args, "off", 3) == 0) g_on.store(false, std::memory_order_relaxed);
}

} // namespace bvr::b1r::skin_share
