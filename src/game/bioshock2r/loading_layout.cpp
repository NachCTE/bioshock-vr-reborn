#include "game/bioshock2r/loading_layout.h"

#include "core/util/log.h"
#include "game/bioshock2r/patterns.h"

#include <MinHook.h>

#include <cstdint>

namespace bvr::b2r::loading_layout {
namespace {

using SetViewportFn = void(__fastcall*)(void* movie, void* edx, int x, int y, int w, int h);
using SetPairFn = void(__fastcall*)(void* movie, void* edx, float x, float y);
SetViewportFn g_setViewport = nullptr;
SetPairFn g_setOffset = nullptr;
SetPairFn g_setScale = nullptr;
void* const* g_movies[2] = {};
void* g_boxed = nullptr; // the loading movie last letterboxed; stale once it is gone. Game thread only.

bool loading_movie(void* movie) { return movie && (movie == *g_movies[0] || movie == *g_movies[1]); }

// Thiscalls, taken as fastcalls whose edx is unused.
void __fastcall set_viewport_detour(void* movie, void* edx, int x, int y, int w, int h) {
    if (loading_movie(movie)) {
        g_boxed = nullptr;
        if (w > 0 && h > 0 && w * 9 < h * 16) {
            const int band = w * 9 / 16;
            static bool s_logged = false;
            if (!s_logged) {
                s_logged = true;
                BVR_LOG("[b2r] loading screen: viewport %dx%d -> %dx%d at y %d (16:9, letterboxed)", w, h, w, band,
                        y + (h - band) / 2);
            }
            y += (h - band) / 2;
            h = band;
            g_boxed = movie;
        }
    }
    g_setViewport(movie, edx, x, y, w, h);
    if (movie == g_boxed) g_setScale(movie, edx, 1.0f, 1.0f);
}

// The engine also squeezes the stage's x by 0.75 on a near-square frame. Across the 16:9 band the stage fits as it is.
void __fastcall set_scale_detour(void* movie, void* edx, float sx, float sy) {
    if (movie == g_boxed && loading_movie(movie)) sx = sy = 1.0f;
    g_setScale(movie, edx, sx, sy);
}

// The engine's own fit for a tall frame shifts the stage sideways by half the spare height. In the letterbox there
// is no spare height.
void __fastcall set_offset_detour(void* movie, void* edx, float x, float y) {
    if (movie == g_boxed && loading_movie(movie)) x = 0.0f;
    g_setOffset(movie, edx, x, y);
}

bool hook(void* target, void* detour, void** original) {
    return target && MH_CreateHook(target, detour, original) == MH_OK && MH_EnableHook(target) == MH_OK;
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    void* viewport = patterns::resolve_gameswf_set_viewport(image);
    void* offset = patterns::resolve_gameswf_set_offset(image);
    void* scale = patterns::resolve_gameswf_set_scale(image);
    for (int i = 0; i < 2; ++i)
        g_movies[i] = reinterpret_cast<void* const*>(image.base + patterns::kLoadingMovieGlobalRvas[i]);
    if (!viewport || !offset || !scale ||
        !hook(scale, reinterpret_cast<void*>(&set_scale_detour), reinterpret_cast<void**>(&g_setScale)) ||
        !hook(offset, reinterpret_cast<void*>(&set_offset_detour), reinterpret_cast<void**>(&g_setOffset)) ||
        !hook(viewport, reinterpret_cast<void*>(&set_viewport_detour), reinterpret_cast<void**>(&g_setViewport))) {
        BVR_LOG("[b2r] loading screen: gameswf viewport not hooked - the layout stays as the engine fits it");
        return;
    }
    BVR_LOG("[b2r] loading screen: letterboxed to 16:9 on a narrower frame");
}

} // namespace bvr::b2r::loading_layout
