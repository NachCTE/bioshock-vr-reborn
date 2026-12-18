#include "game/bioshock1r/comfort_vignette.h"

#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <windows.h>

namespace bvr::b1r::comfort_vignette {
namespace {

std::atomic<bool> g_enabled{false};
std::atomic<float> g_strength{0.6f};
float g_now = 0.0f;    // game thread, 0 open .. 1 as closed as the strength allows
uint64_t g_lastMs = 0;

// How hard a stick is pushed, 0..1, past a small deadzone so a resting thumb does not close the ring.
float push(float x, float y) {
    constexpr float kDead = 0.15f;
    const float m = std::sqrt(x * x + y * y);
    return m <= kDead ? 0.0f : std::fmin(1.0f, (m - kDead) / (1.0f - kDead));
}

} // namespace

void tick(bool active) {
    const uint64_t ms = GetTickCount64();
    const float dt = g_lastMs ? std::fmin(0.1f, (ms - g_lastMs) / 1000.0f) : 0.0f;
    g_lastMs = ms;
    float target = 0.0f;
    if (active && g_enabled.load(std::memory_order_relaxed)) {
        int16_t lx = 0, ly = 0, rx = 0, ry = 0;
        bvr::input::last_composed_sticks(&lx, &ly, &rx, &ry);
        // Walking (the move stick) and smooth turning (the turn stick's X; snap turning hands the game none).
        target = std::fmax(push(lx / 32767.0f, ly / 32767.0f), push(rx / 32767.0f, 0.0f));
    }
    // Closes in about 0.15 s, opens in about 0.4 s: a quick ring when motion starts, no flicker when it stops.
    const float rate = target > g_now ? 20.0f : 8.0f;
    g_now += (target - g_now) * std::fmin(1.0f, dt * rate);
    if (g_now < 0.01f && target == 0.0f) g_now = 0.0f;
    if (g_now > 0.0f) bvr::vr::set_comfort_vignette(g_now * g_strength.load(std::memory_order_relaxed));
}

bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }
float strength() { return g_strength.load(std::memory_order_relaxed); }
void set_strength(float s) { g_strength.store(s < 0 ? 0 : s > 1 ? 1 : s, std::memory_order_relaxed); }

void handle_command(const char* args) {
    if (!args) args = "";
    if (strncmp(args, "on", 2) == 0) set_enabled(true);
    else if (strncmp(args, "off", 3) == 0) set_enabled(false);
    else if (*args && strcmp(args, "status") != 0) set_strength(static_cast<float>(atof(args)));
    BVR_LOG("[vignette] %s, strength %.2f, now %.2f", enabled() ? "on" : "off", strength(), g_now);
}

} // namespace bvr::b1r::comfort_vignette
