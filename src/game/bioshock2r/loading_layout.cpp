#include "game/bioshock2r/loading_layout.h"

#include "core/util/log.h"
#include "game/bioshock2r/patterns.h"

#include <MinHook.h>

#include <intrin.h>

#include <cstdint>
#include <cstring>

namespace bvr::b2r::loading_layout {
namespace {

using SetViewportFn = void(__fastcall*)(void* movie, void* edx, int x, int y, int w, int h);
using SetPairFn = void(__fastcall*)(void* movie, void* edx, float x, float y);
SetViewportFn g_setViewport = nullptr;
SetPairFn g_setOffset = nullptr;
SetPairFn g_setScale = nullptr;
void* g_callMethod = nullptr;
void* const* g_movies[2] = {};
const uint8_t* g_guiReturn = nullptr;
// Game thread only. Each may be stale once its movie is gone; they are only compared against.
// The menus' movies the GUI code has sized: the menu pages and the one that plays the backdrop video.
// ponytail: a small ring, oldest forgotten first; a set if the menus ever hold more movies at once.
void* g_gui[8] = {};
unsigned g_guiNext = 0;
void* g_boxed = nullptr; // the movie last letterboxed
bool g_guiBoxed = false;
float g_guiBand = 0.0f; // the band's height over the frame's, while the menus are in one

bool gui_movie(void* movie) {
    for (void* m : g_gui)
        if (m == movie) return true;
    return false;
}

void remember_gui(void* movie) {
    if (!gui_movie(movie)) g_gui[g_guiNext++ % 8] = movie;
}

bool ours(void* movie) { return movie && (movie == *g_movies[0] || movie == *g_movies[1] || gui_movie(movie)); }

// Thiscalls, taken as fastcalls whose edx is unused.
void __fastcall set_viewport_detour(void* movie, void* edx, int x, int y, int w, int h) {
    if (static_cast<const uint8_t*>(_ReturnAddress()) == g_guiReturn) remember_gui(movie);
    if (ours(movie)) {
        if (movie == g_boxed) g_boxed = nullptr;
        const bool box = w > 0 && h > 0 && w * 9 < h * 16;
        if (gui_movie(movie)) {
            g_guiBoxed = box;
            g_guiBand = box ? static_cast<float>(w) * 9.0f / 16.0f / static_cast<float>(h) : 0.0f;
        }
        if (box) {
            const int band = w * 9 / 16;
            static bool s_logged = false;
            if (!s_logged) {
                s_logged = true;
                BVR_LOG("[b2r] screen layout: viewport %dx%d -> %dx%d at y %d (16:9, letterboxed)", w, h, w, band,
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
    if (movie == g_boxed && ours(movie)) sx = sy = 1.0f;
    g_setScale(movie, edx, sx, sy);
}

// The engine's own fit for a tall frame shifts the stage by the spare height. In the letterbox there is none.
void __fastcall set_offset_detour(void* movie, void* edx, float x, float y) {
    if (movie == g_boxed && ours(movie)) x = y = 0.0f;
    g_setOffset(movie, edx, x, y);
}

// call_method(movie, name, fmt, ...) is cdecl and variadic: the arguments are patched where they lie on the stack and
// the original runs on them. The menus lay themselves out by SetRes(XRes, YRes); in the band they get its size.
void __cdecl fix_call(void** args) {
    if (!g_guiBoxed || !args[0] || !gui_movie(args[0])) return;
    const char* name = static_cast<const char*>(args[1]);
    const char* fmt = static_cast<const char*>(args[2]);
    if (!name || !fmt || strcmp(name, "SetRes") != 0 || strcmp(fmt, "%f,%f") != 0) return;
    double* res = reinterpret_cast<double*>(args + 3);
    if (res[0] > 0.0) res[1] = res[0] * 9.0 / 16.0;
}
__declspec(naked) void call_method_detour() {
    __asm {
        lea eax, [esp + 4]
        push eax
        call fix_call
        add esp, 4
        jmp dword ptr [g_callMethod]
    }
}

bool hook(void* target, void* detour, void** original) {
    return target && MH_CreateHook(target, detour, original) == MH_OK && MH_EnableHook(target) == MH_OK;
}

} // namespace

float menus_band() { return g_guiBand; }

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
        BVR_LOG("[b2r] screen layout: gameswf viewport not hooked - the layout stays as the engine fits it");
        return;
    }
    BVR_LOG("[b2r] screen layout: loading screens letterboxed to 16:9 on a narrower frame");
    // The menus need SetRes too, or they lay out for the frame and land off centre in the band: both or neither.
    void* callMethod = patterns::resolve_gameswf_call_method(image);
    const uint8_t* guiReturn = patterns::resolve_gui_viewport_return(image);
    if (!callMethod || !guiReturn || !hook(callMethod, reinterpret_cast<void*>(&call_method_detour), &g_callMethod)) {
        BVR_LOG("[b2r] screen layout: the menus stay as the engine fits them");
        return;
    }
    g_guiReturn = guiReturn;
    BVR_LOG("[b2r] screen layout: menus letterboxed too");
}

} // namespace bvr::b2r::loading_layout
