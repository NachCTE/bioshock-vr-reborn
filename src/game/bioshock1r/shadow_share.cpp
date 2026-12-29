#include "game/bioshock1r/shadow_share.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/scenedraw.h"

#include <windows.h>
#include <MinHook.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cstring>

namespace bvr::b1r::shadow_share {
namespace {

using Microsoft::WRL::ComPtr;

struct ShadowList {
    const uint8_t* infos;
    int count;
};
// What an info's second word points to: the caster and what is attached to it.
struct Casters {
    uintptr_t main;
    const uintptr_t* attached;
    int count;
};

using BatchFn = void(__fastcall*)(void* scene, void* edx, uint8_t* device, const ShadowList* list, const int* target);
using BeginFn = void(__fastcall*)(void* device, void* edx, const int* target);
using DepthFn = void(__fastcall*)(void* scene, void* edx, void* device, void* info);
using EndFn = void(__fastcall*)(void* device, void* edx);
BatchFn g_batch = nullptr;
BeginFn g_begin = nullptr;
DepthFn g_depth = nullptr;
EndFn g_end = nullptr;

// All of it belongs to the game thread, which builds the scene.
bool g_stereo = false;
bool g_skipDrawing = false; // inside a batch whose atlas is already drawn
Drawn g_drawn;
Key g_key;

// The atlas and its quarter-size copy; the projection may read both.
constexpr int kTextures = 2;
struct Views {
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
};
Views g_own[Drawn::kMax][kTextures];
ID3D11RenderTargetView* g_madeFor[kTextures] = {};

template <typename T>
T& at(uint8_t* p, uint32_t offset) {
    return *reinterpret_cast<T*>(p + offset);
}

struct EngineTexture {
    uint8_t* object = nullptr;
    ID3D11RenderTargetView*& surface() const { return at<ID3D11RenderTargetView*>(object, patterns::kTargetSurfaceOffset); }
    ID3D11RenderTargetView*& rtv() const { return at<ID3D11RenderTargetView*>(object, patterns::kTargetRtvOffset); }
    ID3D11ShaderResourceView*& srv() const { return at<ID3D11ShaderResourceView*>(object, patterns::kTargetSrvOffset); }
};

bool engine_textures(uint8_t* device, EngineTexture (&out)[kTextures]) {
    uint8_t* driver = at<uint8_t*>(device, patterns::kDeviceDriverOffset);
    uint8_t* targets = driver ? at<uint8_t*>(driver, patterns::kDriverTargetsOffset) : nullptr;
    if (!targets) return false;
    out[0].object = at<uint8_t*>(targets, patterns::kTargetsShadowAtlasOffset);
    out[1].object = at<uint8_t*>(targets, patterns::kTargetsShadowSmallOffset);
    for (const EngineTexture& t : out)
        if (!t.object || !t.rtv() || t.surface() != t.rtv() || !t.srv()) return false;
    return true;
}

bool make_like(const EngineTexture& from, Views& to) {
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> texture, copy;
    ComPtr<ID3D11Device> d3d;
    from.rtv()->GetResource(&resource);
    from.rtv()->GetDevice(&d3d);
    if (FAILED(resource.As(&texture))) return false;
    D3D11_TEXTURE2D_DESC desc;
    D3D11_RENDER_TARGET_VIEW_DESC rtvDesc;
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
    texture->GetDesc(&desc);
    from.rtv()->GetDesc(&rtvDesc);
    from.srv()->GetDesc(&srvDesc);
    return SUCCEEDED(d3d->CreateTexture2D(&desc, nullptr, &copy)) &&
           SUCCEEDED(d3d->CreateRenderTargetView(copy.Get(), &rtvDesc, &to.rtv)) &&
           SUCCEEDED(d3d->CreateShaderResourceView(copy.Get(), &srvDesc, &to.srv));
}

// Makes the atlas of batch `i` when it is needed for the first time.
bool own_atlas(int i, const EngineTexture (&engine)[kTextures]) {
    for (int t = 0; t < kTextures; ++t) {
        if (g_own[i][t].srv) continue;
        g_own[i][t] = {};
        if (!make_like(engine[t], g_own[i][t])) {
            g_own[i][t] = {};
            static bool logged = false;
            if (!logged) BVR_LOG("[shadows] could not make an atlas for batch %d", i);
            logged = true;
            return false;
        }
    }
    return true;
}

// The engine finds the atlas through its texture objects, so the batch's own one stands in there while it runs. The
// second build runs under an exception guard, so the engine's views go back on that path too.
void run_with_own_atlas(int i, const EngineTexture (&engine)[kTextures], bool drawn, void* scene, uint8_t* device,
                        const ShadowList* list, const int* target) {
    ID3D11RenderTargetView* rtv[kTextures];
    ID3D11ShaderResourceView* srv[kTextures];
    for (int t = 0; t < kTextures; ++t) {
        rtv[t] = engine[t].rtv();
        srv[t] = engine[t].srv();
        engine[t].surface() = engine[t].rtv() = g_own[i][t].rtv.Get();
        engine[t].srv() = g_own[i][t].srv.Get();
    }
    g_skipDrawing = drawn;
    __try {
        g_batch(scene, nullptr, device, list, target);
    } __finally {
        g_skipDrawing = false;
        for (int t = 0; t < kTextures; ++t) {
            engine[t].surface() = engine[t].rtv() = rtv[t];
            engine[t].srv() = srv[t];
        }
    }
}

void __fastcall BatchDetour(void* scene, void* edx, uint8_t* device, const ShadowList* list, const int* target) {
    EngineTexture engine[kTextures];
    if (!g_stereo || !engine_textures(device, engine)) {
        g_batch(scene, edx, device, list, target);
        return;
    }
    for (int t = 0; t < kTextures; ++t) {
        if (g_madeFor[t] == engine[t].rtv()) continue;
        for (auto& own : g_own) own[t] = {}; // the game made its textures anew
        g_madeFor[t] = engine[t].rtv();
        g_drawn.clear();
    }

    start_batch(g_key, target);
    for (int i = 0; i < list->count; ++i) {
        const auto* info = reinterpret_cast<const uint32_t*>(list->infos + i * kInfoWords * 4);
        const auto* casters = reinterpret_cast<const Casters*>(info[1]);
        add_shadow(g_key, info, casters->main, casters->attached, casters->count);
    }

    const bool second = scenedraw::in_second_build();
    int i = second ? g_drawn.find(g_key) : g_drawn.add(g_key);
    if (i < 0 || !own_atlas(i, engine))
        g_batch(scene, edx, device, list, target);
    else
        run_with_own_atlas(i, engine, second, scene, device, list, target);
}

void __fastcall BeginDetour(void* device, void* edx, const int* target) {
    if (!g_skipDrawing) g_begin(device, edx, target);
}
void __fastcall DepthDetour(void* scene, void* edx, void* device, void* info) {
    if (!g_skipDrawing) g_depth(scene, edx, device, info);
}
void __fastcall EndDetour(void* device, void* edx) {
    if (!g_skipDrawing) g_end(device, edx);
}

} // namespace

void begin_frame(bool stereo) {
    g_stereo = stereo;
    g_drawn.clear();
}

void install() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    if (!patterns::rva_trusted()) return; // another build of the exe: every eye draws its own, as in the game
    struct Hook {
        uint32_t rva;
        const uint8_t* prologue;
        size_t prologueSize;
        void* detour;
        void** original;
    };
    // The batch comes last: nothing is skipped before the other three are in place.
    const Hook hooks[] = {
        {patterns::kShadowBeginRva, patterns::kShadowBeginPrologue, sizeof patterns::kShadowBeginPrologue,
         reinterpret_cast<void*>(&BeginDetour), reinterpret_cast<void**>(&g_begin)},
        {patterns::kShadowDepthRva, patterns::kShadowDepthPrologue, sizeof patterns::kShadowDepthPrologue,
         reinterpret_cast<void*>(&DepthDetour), reinterpret_cast<void**>(&g_depth)},
        {patterns::kShadowEndRva, patterns::kShadowEndPrologue, sizeof patterns::kShadowEndPrologue,
         reinterpret_cast<void*>(&EndDetour), reinterpret_cast<void**>(&g_end)},
        {patterns::kShadowBatchRva, patterns::kShadowBatchPrologue, sizeof patterns::kShadowBatchPrologue,
         reinterpret_cast<void*>(&BatchDetour), reinterpret_cast<void**>(&g_batch)},
    };
    uint8_t* image = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    for (const Hook& h : hooks) {
        if (memcmp(image + h.rva, h.prologue, h.prologueSize) != 0) {
            BVR_LOG("[shadows] REFUSED: RVA 0x%X does not begin as derived", h.rva);
            return;
        }
        MH_STATUS st = MH_CreateHook(image + h.rva, h.detour, h.original);
        if (st == MH_OK) st = MH_EnableHook(image + h.rva);
        if (st != MH_OK) {
            BVR_LOG("[shadows] hook at RVA 0x%X failed: %s", h.rva, MH_StatusToString(st));
            return;
        }
    }
    BVR_LOG("[shadows] the second eye takes the first one's shadow maps");
}

} // namespace bvr::b1r::shadow_share
