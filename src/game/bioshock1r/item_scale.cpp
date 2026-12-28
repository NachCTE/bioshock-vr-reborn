#include "game/bioshock1r/item_scale.h"

#include "core/util/log.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/bones.h"
#include "game/bioshock1r/hands.h"
#include "game/bioshock1r/item_size.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/research_camera.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <unordered_map>
#include <vector>

namespace bvr::b1r::item_scale {
namespace {

// The pickups follow the hands' size as the weapons do; the setting is their size with the hands at this one.
constexpr float kHandsSize = 0.78f;
std::atomic<float> g_scale{0.76f};
// F10 Hands > Pickup size (on by default). Off: the sweep writes nothing, so the game's own sizes stay in its saves.
std::atomic<bool> g_on{true};
std::atomic<bool> g_restore{false}; // turned off: put back the class default on what the sweep wrote
struct Sizes {
    float pickups, heldWeapon, heldCamera;
};
Sizes g_wrote{}; // game thread: the sizes last written; 0 = nothing written this session
constexpr uint64_t kSweepMs = 250;

struct ClassInfo {
    int32_t name;      // the class's FName index: a freed class's address can be reused
    float defaultSize; // 0 = not resized
    item_size::Rule rule;
};
std::unordered_map<void*, ClassInfo> g_classes;
std::vector<void*> g_actors, g_actorClasses;

// One guard for the whole list: a validated read per actor would cost milliseconds at 9000 actors.
int read_classes(void** actors, int num, void** outActors, void** outClasses) {
    int n = 0;
    __try {
        for (int i = 0; i < num; ++i) {
            auto* a = static_cast<uint8_t*>(actors[i]);
            if (!a) continue;
            void* cls = *reinterpret_cast<void**>(a + patterns::kUObjectClassOffset);
            if (!cls) continue;
            outActors[n] = a;
            outClasses[n++] = cls;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

bool read4(const void* base, uint32_t off, void* out) {
    __try {
        memcpy(out, static_cast<const uint8_t*>(base) + off, 4);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

ClassInfo class_info(void* actor, void* cls) {
    int32_t name = 0;
    if (!read4(cls, patterns::kUObjectNameIndexOffset, &name)) return {};
    auto it = g_classes.find(cls);
    if (it != g_classes.end() && it->second.name == name) return it->second;
    float size = 0.0f;
    const wchar_t* text = patterns::object_class_name(actor);
    const item_size::Rule rule = item_size::rule_of(text);
    if (rule.resized) {
        void* defs = script::class_defaults(cls);
        if (!defs || !read4(defs, patterns::kActorDrawScaleOffset, &size) || !(size > 0.01f && size < 20.0f))
            size = 0.0f;
        BVR_LOG("[items] %ls: the game's size %.3f%s", text, size, size > 0.0f ? "" : " (not read, left alone)");
    }
    return g_classes[cls] = {name, size, rule};
}

float target(const ClassInfo& c, const Sizes& s) {
    return item_size::draw_scale(c.rule, c.defaultSize, s.pickups, s.heldWeapon, s.heldCamera);
}

bool same(float a, float b) { return fabsf(a - b) < 0.002f; }

// False when the level's actor list cannot be read yet (no hands: the main menu, a load).
template <typename F>
bool for_each_item(F&& fn) {
    void** actors = nullptr;
    int num = 0;
    void* hands = hands::hands_actor();
    if (!hands || !attach_census::level_actors(hands, &actors, &num)) return false;
    g_actors.resize(num);
    g_actorClasses.resize(num);
    const int n = read_classes(actors, num, g_actors.data(), g_actorClasses.data());
    for (int i = 0; i < n; ++i) {
        const ClassInfo c = class_info(g_actors[i], g_actorClasses[i]);
        float now = 0.0f;
        if (c.defaultSize > 0.0f && read4(g_actors[i], patterns::kActorDrawScaleOffset, &now)) fn(g_actors[i], c, now);
    }
    return true;
}

// Once, after the toggle goes off: the pickups still at the size the sweep wrote go back to their class's size. Others
// are left alone, and so is every level not loaded now (a save made with the toggle on keeps its sizes there).
void restore() {
    int back = 0;
    const bool read = for_each_item([&](void* actor, const ClassInfo& c, float cur) {
        if (same(cur, target(c, g_wrote)) && !same(cur, c.defaultSize))
            back += bones::write_draw_scale(actor, c.defaultSize);
    });
    if (!read) return; // tried again on the next sweep
    g_restore.store(false, std::memory_order_relaxed);
    g_wrote = {};
    BVR_LOG("[items] resizing off: %d pickup(s) back to the game's size", back);
}

} // namespace

void set(float scale) {
    if (scale >= 0.05f && scale <= 5.0f) g_scale.store(scale, std::memory_order_relaxed);
}

float get() { return g_scale.load(std::memory_order_relaxed); }

void set_enabled(bool on) {
    if (g_on.exchange(on, std::memory_order_relaxed) == on) return;
    g_restore.store(!on, std::memory_order_relaxed);
    BVR_LOG("[items] resizing %s", on ? "on" : "off");
}

bool enabled() { return g_on.load(std::memory_order_relaxed); }

void tick() {
    static uint64_t next = 0;
    const uint64_t now = GetTickCount64();
    if (now < next) return;
    next = now + kSweepMs;
    if (!enabled()) {
        if (g_restore.load(std::memory_order_relaxed) && g_wrote.pickups > 0.0f) restore();
        return;
    }
    const Sizes sizes{get() * bones::m4_arm_size() / kHandsSize, bones::held_weapon_size(),
                      research_camera::size() * bones::m4_arm_size()};
    int wrote = 0;
    // The target comes from the CLASS default, never from the actor's own value: a saved game keeps
    // the DrawScale written here, and scaling that again would shrink the item on every load.
    // shortcut: an item a mapper gave its own size gets the class's size instead; keep a per-actor
    // record of the authored value if one of those looks wrong.
    const bool read = for_each_item([&](void* actor, const ClassInfo& c, float cur) {
        const float size = target(c, sizes);
        if (!same(cur, size)) wrote += bones::write_draw_scale(actor, size);
    });
    if (read) g_wrote = sizes;
    if (wrote)
        BVR_LOG("[items] %d item(s) set: pickups to %.2f of the game's size, weapons to the held one's %.2f, "
                "the research camera to %.2f",
                wrote, sizes.pickups, sizes.heldWeapon, sizes.heldCamera);
}

void log_items() {
    int n = 0;
    for_each_item([&](void* actor, const ClassInfo& c, float cur) {
        float loc[3] = {};
        for (int i = 0; i < 3; ++i) read4(actor, patterns::kActorLocOffset + 4 * i, &loc[i]);
        BVR_LOG("[items]   %ls %p at %.0f %.0f %.0f: DrawScale %.3f, class %.3f", patterns::object_class_name(actor),
                actor, loc[0], loc[1], loc[2], cur, c.defaultSize);
        ++n;
    });
    BVR_LOG("[items] %d pickup(s), size %.2f", n, get());
}

} // namespace bvr::b1r::item_scale
