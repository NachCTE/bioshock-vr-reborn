#include "game/bioshock1r/holster.h"

#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/hands.h"
#include "game/bioshock1r/script_call.h"

#include <atomic>
#include <cmath>
#include <cstring>

namespace bvr::b1r::holster {
namespace {

constexpr uint16_t kRB = 0x0200; // the weapon role's grip (dial_input.cpp)

std::atomic<bool> g_enabled{false};
std::atomic<bool> g_holstered{false}; // what the player asked for; the game thread makes the gun match
std::atomic<bool> g_inZone{false};
void* g_gun = nullptr;                // game thread: the gun that was put away
bool g_hidden = false;                // game thread: we set its bHidden

// The weapon hand behind the head on its own side, from the headset's yaw: at least 8 cm behind the eyes, within
// 30 cm above or below them, not past 5 cm toward the other side, and within 45 cm of the head.
// ponytail: the head's yaw, not the body's; a head turned far to one side moves the zone with it.
bool in_zone(bool leftHanded) {
    bvr::vr::HeadPose h{}, g{};
    if (!bvr::vr::peek_head_pose(h) || !bvr::vr::get_hand_pose(1, false, g)) return false;
    // The head's forward (-Z) turned by its orientation, kept level.
    const float qx = h.qx, qy = h.qy, qz = h.qz, qw = h.qw;
    float fx = -(2 * (qx * qz + qw * qy)), fz = -(1 - 2 * (qx * qx + qy * qy));
    const float n = std::sqrt(fx * fx + fz * fz);
    if (n < 1e-3f) return false;
    fx /= n;
    fz /= n;
    const float dx = g.px - h.px, dy = g.py - h.py, dz = g.pz - h.pz;
    const float fwd = dx * fx + dz * fz;
    const float right = dx * -fz + dz * fx;
    const float side = leftHanded ? -right : right;
    return fwd < -0.08f && std::fabs(dy) < 0.30f && side > -0.05f && std::sqrt(dx * dx + dy * dy + dz * dz) < 0.45f;
}

} // namespace

bool pad(bvr::input::PadOverride* p) {
    static bool s_claimed = false, s_wasDown = false, s_drew = false;
    const bool on = g_enabled.load(std::memory_order_relaxed);
    const int phys = p->leftHanded ? 0 : 1;
    const bool zone = on && in_zone(p->leftHanded);
    if (zone && !g_inZone.load(std::memory_order_relaxed)) bvr::vr::pulse_hand(phys, 0.25f, 30); // the zone, lightly
    g_inZone.store(zone, std::memory_order_relaxed);
    const bool down = (p->buttons & kRB) != 0;
    if (down && !s_wasDown && zone) {
        // A squeeze that starts behind the head is the holster's, never the game's (it would open the weapon wheel).
        s_claimed = true;
        s_drew = g_holstered.exchange(false, std::memory_order_relaxed);
        if (s_drew) {
            bvr::vr::pulse_hand(phys, 0.8f, 60);
            BVR_LOG("[holster] drawn from the shoulder");
        }
    } else if (!down && s_wasDown && s_claimed) {
        s_claimed = false;
        // Let go behind the head with the gun out: it goes over the shoulder. The squeeze that drew it does not.
        if (zone && !s_drew && !g_holstered.exchange(true, std::memory_order_relaxed)) {
            bvr::vr::pulse_hand(phys, 0.8f, 60);
            BVR_LOG("[holster] put over the shoulder");
        }
    }
    s_wasDown = down;
    bool changed = false;
    if (s_claimed) {
        p->buttons = static_cast<uint16_t>(p->buttons & ~kRB);
        changed = true;
    }
    if (g_holstered.load(std::memory_order_relaxed) && p->rt) { // no shot from a gun that is away
        p->rt = 0;
        changed = true;
    }
    return changed;
}

void tick(bool gameplay) {
    void* gun = nullptr;
    hands::current_holdable(&gun);
    bool want = g_holstered.load(std::memory_order_relaxed);
    if (want && (!gameplay || !gun || !g_enabled.load(std::memory_order_relaxed) || (g_gun && gun != g_gun))) {
        // The game takes over (a menu, a scene, another weapon from the wheel, nothing in the hand): forget it.
        g_holstered.store(false, std::memory_order_relaxed);
        want = false;
        BVR_LOG("[holster] let go: %s", !gameplay ? "the game has the view" : !gun ? "no weapon in the hand"
                                        : gun != g_gun && g_gun ? "another weapon" : "turned off");
    }
    if (want) {
        g_gun = gun;
        bool hidden = false;
        // Set again whenever the game shows it (an animation notify can).
        if (script::get_bool(gun, L"bHidden", &hidden) && !hidden) script::set_bool(gun, L"bHidden", true);
        g_hidden = true;
    } else {
        if (g_hidden && g_gun && g_gun == gun) script::set_bool(gun, L"bHidden", false);
        g_hidden = false;
        g_gun = nullptr;
    }
}

bool holstered() { return g_holstered.load(std::memory_order_relaxed); }
bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }

void handle_command(const char* args) {
    if (!args) args = "";
    if (strncmp(args, "on", 2) == 0) set_enabled(true);
    else if (strncmp(args, "off", 3) == 0) set_enabled(false);
    BVR_LOG("[holster] %s, %s, weapon hand %s the zone", enabled() ? "on" : "off",
            holstered() ? "the gun is over the shoulder" : "the gun is out",
            g_inZone.load(std::memory_order_relaxed) ? "in" : "not in");
}

} // namespace bvr::b1r::holster
