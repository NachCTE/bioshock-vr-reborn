#include "game/bioshock1r/holster.h"

#include "core/input/swing.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/hands.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/script_call.h"
#include "game/bioshock1r/swap_hold.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace bvr::b1r::holster {
namespace {

constexpr uint16_t kLB = 0x0100, kRB = 0x0200; // the plasmid and weapon roles' grips (dial_input.cpp)
enum Zone { kNone = 0, kShoulder, kHipWeapon, kHipFree }; // the hips by the hand's side: weapon hand's, the other's
const char* const kZoneName[] = {"nowhere", "the shoulder", "the pistol's hip", "the wrench's hip"};

std::atomic<bool> g_enabled{false};
std::atomic<float> g_beltCm{60.0f};
std::atomic<bool> g_holstered{false};
std::atomic<int> g_where{kNone};      // where the gun that is away went
std::atomic<int> g_zone{kNone};       // the zone the weapon hand is in now
std::atomic<int> g_pressed{kNone};    // XInput -> game thread: a claimed squeeze began in this zone
std::atomic<int> g_released{kNone};   // ... and was let go in this one
std::atomic<int> g_phys{1};           // the controller holding the weapon role
std::atomic<int> g_drawHand{-1};      // XInput -> game thread: the other controller reached for the gun on the shoulder
std::atomic<bool> g_live{false};      // game -> XInput thread: in play; in a menu or a scene the grips are the game's
std::atomic<bool> g_picked{false};    // game thread: the wheel picked a weapon
void* g_gun = nullptr;                // game thread: the gun that was put away
void* g_hands = nullptr;              // game thread: the hands that held it (new ones: a load, the old gun is gone)
bool g_hidden = false;                // game thread: we set its bHidden

// The zone the hand in `slot` (the roles': 1 weapon, 0 plasmid) is in, its sides seen from the weapon hand's, on the headset's yaw (right +X, up +Y, forward -Z in XR).
// ponytail: the head's yaw, not the body's; a head turned far to one side moves the zones with it.
Zone zone_of(int slot, bool leftHanded) {
    bvr::vr::HeadPose h{}, g{};
    if (!bvr::vr::peek_head_pose(h) || !bvr::vr::get_hand_pose(slot, false, g)) return kNone;
    const float qx = h.qx, qy = h.qy, qz = h.qz, qw = h.qw;
    float fx = -(2 * (qx * qz + qw * qy)), fz = -(1 - 2 * (qx * qx + qy * qy));
    const float n = std::sqrt(fx * fx + fz * fz);
    if (n < 1e-3f) return kNone;
    fx /= n;
    fz /= n;
    const float dx = g.px - h.px, dy = g.py - h.py, dz = g.pz - h.pz;
    const float fwd = dx * fx + dz * fz;
    const float right = dx * -fz + dz * fx;
    const float side = leftHanded ? -right : right; // toward the weapon hand's side
    // Behind the head on its own side: at least 8 cm behind the eyes, within 30 cm above or below them, not past 5 cm
    // toward the other side, within 45 cm of the head.
    if (fwd < -0.08f && std::fabs(dy) < 0.30f && side > -0.05f && std::sqrt(dx * dx + dy * dy + dz * dz) < 0.45f)
        return kShoulder;
    // The hips: 20 cm to each side at the belt, level with the body, 16 cm round.
    const float belt = -g_beltCm.load(std::memory_order_relaxed) * 0.01f;
    for (int s = -1; s <= 1; s += 2) {
        const float a = side - 0.20f * s, b = dy - belt;
        if (std::sqrt(a * a + b * b + fwd * fwd) < 0.16f) return s > 0 ? kHipWeapon : kHipFree;
    }
    return kNone;
}

// The weapon each hip holds; the shoulder takes any other.
const wchar_t* hip_class(int z) { return z == kHipWeapon ? L"Pistol" : z == kHipFree ? L"Wrench" : nullptr; }
bool fits(int z, const wchar_t* cls) {
    if (!cls) return false;
    if (z == kShoulder) return wcscmp(cls, L"Pistol") && wcscmp(cls, L"Wrench");
    const wchar_t* h = hip_class(z);
    return h && !wcscmp(h, cls);
}

void show(void* gun, bool on) {
    bool hidden = false;
    if (script::get_bool(gun, L"bHidden", &hidden) && hidden == on) script::set_bool(gun, L"bHidden", !on);
}

} // namespace

bool pad(bvr::input::PadOverride* p) {
    // By PHYSICAL controller: a draw with the other hand swaps the roles under a held grip.
    static bool s_claimed[2] = {}, s_wasDown[2] = {};
    static int s_zone[2] = {};
    const bool on = g_enabled.load(std::memory_order_relaxed) && g_live.load(std::memory_order_relaxed);
    const int weapon = p->leftHanded ? 0 : 1;
    g_phys.store(weapon, std::memory_order_relaxed);
    const bool away = g_holstered.load(std::memory_order_relaxed);
    bool changed = false;
    for (int phys = 0; phys < 2; ++phys) {
        const bool isWeapon = phys == weapon;
        const uint16_t bump = isWeapon ? kRB : kLB;
        int zone = on ? zone_of(isWeapon ? 1 : 0, p->leftHanded) : kNone;
        // The other hand has one holster: the shoulder, while the gun is there.
        if (!isWeapon && !(away && zone == kShoulder && g_where.load(std::memory_order_relaxed) == kShoulder)) zone = kNone;
        if (zone && zone != s_zone[phys]) bvr::vr::pulse_hand(phys, 0.25f, 30); // lightly
        s_zone[phys] = zone;
        if (isWeapon) g_zone.store(zone, std::memory_order_relaxed);
        const bool down = (p->buttons & bump) != 0;
        if (down && !s_wasDown[phys] && zone) {
            s_claimed[phys] = true;
            if (isWeapon) g_pressed.store(zone, std::memory_order_relaxed);
            else g_drawHand.store(phys, std::memory_order_relaxed);
        } else if (!down && s_wasDown[phys] && s_claimed[phys]) {
            s_claimed[phys] = false;
            if (isWeapon) g_released.store(zone ? zone : -1, std::memory_order_relaxed); // -1: outside every zone
        }
        s_wasDown[phys] = down;
        if (s_claimed[phys] && down) {
            p->buttons = static_cast<uint16_t>(p->buttons & ~bump);
            changed = true;
        }
    }
    if (away && p->rt) { // no shot from a gun that is away
        p->rt = 0;
        changed = true;
    }
    return changed;
}

void wheel_picked() { g_picked.store(true, std::memory_order_relaxed); }

void tick(bool gameplay) {
    static bool s_drew = false; // the squeeze under way took a weapon out: its release puts nothing away
    void* gun = nullptr;
    hands::current_holdable(&gun);
    const bool on = g_enabled.load(std::memory_order_relaxed);
    const int phys = g_phys.load(std::memory_order_relaxed);
    bool away = g_holstered.load(std::memory_order_relaxed);
    g_live.store(gameplay, std::memory_order_relaxed);
    const bool picked = g_picked.exchange(false, std::memory_order_relaxed); // the same weapon again, too
    if (away && (!gameplay || !gun || !on || picked || (g_gun && gun != g_gun))) {
        // The game takes over (a menu, a scene, another weapon, nothing in the hand): forget it, and show the gun
        // again while it is safe to touch (still in play: a scene or a level change may have taken it).
        BVR_LOG("[holster] let go: %s", !gameplay ? "the game has the view" : !gun ? "no weapon in the hand"
                                        : !on ? "turned off" : picked ? "picked on the wheel" : "another weapon");
        if (g_hidden && g_gun && (gun == g_gun || (gameplay && hands::hands_actor() == g_hands))) show(g_gun, true);
        g_holstered.store(false, std::memory_order_relaxed);
        g_hidden = false;
        g_gun = nullptr;
        away = false;
    }
    const int pressed = g_pressed.exchange(kNone, std::memory_order_relaxed);
    const int released = g_released.exchange(kNone, std::memory_order_relaxed);
    if (gameplay && on && pressed) {
        s_drew = false;
        if (away && pressed == g_where.load(std::memory_order_relaxed)) {
            g_holstered.store(false, std::memory_order_relaxed);
            away = false;
            s_drew = true;
            bvr::vr::pulse_hand(phys, 0.8f, 60);
            BVR_LOG("[holster] taken out of %s", kZoneName[pressed]);
        } else if (const wchar_t* want = hip_class(pressed)) {
            const wchar_t* cls = gun ? patterns::object_class_name(gun) : nullptr;
            if (!cls || wcscmp(cls, want)) {
                char args[64];
                snprintf(args, sizeof args, "class=%ls", want);
                const bool sent = swap_hold::send("SelectWeapon", args);
                s_drew = true;
                if (sent) bvr::vr::pulse_hand(phys, 0.8f, 60);
                BVR_LOG("[holster] %ls drawn from %s: %s", want, kZoneName[pressed], sent ? "picked" : "NO movie yet");
            }
        }
    }
    const int drawHand = g_drawHand.exchange(-1, std::memory_order_relaxed);
    if (gameplay && on && drawHand >= 0 && away) {
        g_holstered.store(false, std::memory_order_relaxed);
        away = false;
        bvr::input::set_left_handed(drawHand == 0); // the gun goes to the hand that drew it
        // The wrench swing watches the weapon hand's slot, which just changed controllers: shut its gate.
        bvr::input::swing::publish_gate(false);
        bvr::vr::pulse_hand(drawHand, 0.8f, 60);
        BVR_LOG("[holster] taken off the shoulder by the %s hand", drawHand ? "right" : "left");
    }
    if (gameplay && on && released) {
        const wchar_t* cls = gun ? patterns::object_class_name(gun) : nullptr;
        if (released > 0 && !s_drew && !away && gun && fits(released, cls)) {
            g_holstered.store(true, std::memory_order_relaxed);
            g_where.store(released, std::memory_order_relaxed);
            away = true;
            bvr::vr::pulse_hand(phys, 0.8f, 60);
            BVR_LOG("[holster] %ls put away to %s", cls, kZoneName[released]);
        } else if (released > 0 && !s_drew && !away && gun) {
            BVR_LOG("[holster] %ls does not go to %s", cls ? cls : L"?", kZoneName[released]);
        }
        s_drew = false;
    }
    if (away) {
        g_gun = gun;
        g_hands = hands::hands_actor();
        show(gun, false); // again whenever the game shows it (an animation notify can)
        g_hidden = true;
    } else if (g_hidden) {
        if (g_gun == gun) show(gun, true);
        g_hidden = false;
        g_gun = nullptr;
    }
}

bool holstered() { return g_holstered.load(std::memory_order_relaxed); }
bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }
float belt_cm() { return g_beltCm.load(std::memory_order_relaxed); }
void set_belt_cm(float cm) { g_beltCm.store(cm < 30 ? 30 : cm > 90 ? 90 : cm, std::memory_order_relaxed); }

void handle_command(const char* args) {
    if (!args) args = "";
    if (strncmp(args, "on", 2) == 0) set_enabled(true);
    else if (strncmp(args, "off", 3) == 0) set_enabled(false);
    else if (strncmp(args, "belt ", 5) == 0) set_belt_cm(static_cast<float>(atof(args + 5)));
    BVR_LOG("[holster] %s, belt %.0f cm below the eyes, the gun %s, the weapon hand at %s", enabled() ? "on" : "off",
            belt_cm(), holstered() ? kZoneName[g_where.load(std::memory_order_relaxed)] : "in the hand",
            kZoneName[g_zone.load(std::memory_order_relaxed)]);
}

} // namespace bvr::b1r::holster
