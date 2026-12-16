#include "game/bioshock1r/menu_logo.h"

#include "core/util/log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace bvr::b1r::menu_logo {
namespace {

std::vector<uint32_t> g_pixels; // empty = no plate
bool g_bgra = true;

// The plate's outline in the movie, clockwise and convex.
constexpr float kOutline[][2] = {{464, 221}, {660, 204}, {930, 191},  {1130, 193}, {1290, 204},
                                 {1459, 223}, {1459, 463}, {960, 535}, {464, 461}};

// How much of the pixel is on the plate: the distance inside the nearest edge, soft over one pixel.
float coverage(float x, float y) {
    float inside = 1.0f;
    constexpr size_t n = std::size(kOutline);
    for (size_t i = 0; i < n; ++i) {
        const float *a = kOutline[i], *b = kOutline[(i + 1) % n];
        const float ex = b[0] - a[0], ey = b[1] - a[1];
        inside = std::min(inside, (ex * (y - a[1]) - ey * (x - a[0])) / std::sqrt(ex * ex + ey * ey) + 0.5f);
    }
    return std::max(inside, 0.0f);
}

template <class Fn>
bool bind(HMODULE bink, const char* name, Fn* fn) {
    *fn = reinterpret_cast<Fn>(GetProcAddress(bink, name));
    return *fn != nullptr;
}

// The first frame, as B8G8R8X8.
bool decode(const char* path, std::vector<uint32_t>* frame) {
    void*(__stdcall * open)(const char*, uint32_t);
    int32_t(__stdcall * soundOnOff)(void*, int32_t);
    int32_t(__stdcall * doFrame)(void*);
    int32_t(__stdcall * copy)(void*, void*, int32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    void(__stdcall * close)(void*);
    HMODULE bink = GetModuleHandleW(L"bink2w32.dll");
    if (!bink || !bind(bink, "_BinkOpen@8", &open) || !bind(bink, "_BinkSetSoundOnOff@8", &soundOnOff) ||
        !bind(bink, "_BinkDoFrame@4", &doFrame) || !bind(bink, "_BinkCopyToBuffer@28", &copy) ||
        !bind(bink, "_BinkClose@4", &close))
        return false;
    void* movie = open(path, 0);
    if (!movie) return false;
    soundOnOff(movie, 0);
    const uint32_t* size = static_cast<const uint32_t*>(movie); // the handle starts with the width and the height
    const bool ok = size[0] == 1920 && size[1] == 1080;
    if (ok) {
        frame->resize(1920 * 1080);
        doFrame(movie);
        copy(movie, frame->data(), 1920 * 4, 1080, 0, 0, 3 /* BINKSURFACE32BGRx */);
    }
    close(movie);
    return ok;
}

} // namespace

bool load() {
    static bool s_tried = false;
    if (s_tried) return !g_pixels.empty();
    s_tried = true;
    char exe[MAX_PATH] = "";
    const DWORD len = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    char* name = len && len < MAX_PATH ? strrchr(exe, '\\') : nullptr;
    if (!name) return false;
    // shortcut: a menu movie from a mod with the plate elsewhere gives a wrong picture; trace its outline then.
    const std::string path =
        std::string(exe, name) + "\\..\\..\\ContentBaked\\pc\\BinkMovies\\GathererTeddyBear.bik";
    std::vector<uint32_t> frame;
    if (!decode(path.c_str(), &frame)) {
        BVR_LOG("[menulogo] the menu movie did not decode - the menu has no BIOSHOCK plate");
        return false;
    }
    g_pixels.resize(kWidth * kHeight);
    for (uint32_t y = 0; y < kHeight; ++y)
        for (uint32_t x = 0; x < kWidth; ++x) {
            const uint32_t c = frame[(kY + y) * 1920 + kX + x];
            const float a = coverage(static_cast<float>(kX + x) + 0.5f, static_cast<float>(kY + y) + 0.5f);
            uint32_t out = static_cast<uint32_t>(a * 255.0f + 0.5f) << 24;
            for (int shift = 0; shift < 24; shift += 8)
                out |= static_cast<uint32_t>(static_cast<float>((c >> shift) & 0xFF) * a + 0.5f) << shift;
            g_pixels[y * kWidth + x] = out;
        }
    BVR_LOG("[menulogo] the BIOSHOCK plate is cut from the menu movie");
    return true;
}

const uint32_t* pixels(bool bgra) {
    if (g_pixels.empty()) return nullptr;
    if (bgra != g_bgra) {
        for (uint32_t& p : g_pixels) p = (p & 0xFF00FF00u) | ((p >> 16) & 0xFFu) | ((p & 0xFFu) << 16);
        g_bgra = bgra;
    }
    return g_pixels.data();
}

} // namespace bvr::b1r::menu_logo
