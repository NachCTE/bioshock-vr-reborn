#include "focus_spot.h"
#include "gaze_pickup.h"
#include "hand_contact.h"
#include "script_call.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>

namespace bvr::b1r::focus_spot {
namespace {

constexpr uint64_t kFadeMs = 400;     // the prompt fades after the focus is gone: it stays where it was
constexpr float kReachUu = 256.0f;    // the game's own use distance
constexpr float kAwayCos = 0.866f;     // 30 degrees: the prompt itself reaches 20 from its spot, and is there to be read
constexpr float kSmallUu = 50.0f;      // about a metre
constexpr float kFarthestUu = 600.0f; // well past that reach: farther is not a place this could have read

struct Spot { float p[3]; };
std::atomic<uint32_t> g_seq{0};
Spot g_spot{};
std::atomic<uint64_t> g_untilMs{0};

FVector g_loc{};      // game thread: where the prompt goes
FVector g_off{};      // from the thing's own place to there (place)
float g_half[2] = {};  // half of what is drawn, x and y; 0 for a large thing
bool g_small = false;
uint64_t g_seenMs = 0;
void* g_thing = nullptr;

template <typename T> bool read(const void* obj, const wchar_t* field, T* out) {
    const int32_t off = obj ? script::property_offset(const_cast<void*>(obj), field) : -1;
    if (off < 0) return false;
    __try {
        *out = *reinterpret_cast<const T*>(static_cast<const uint8_t*>(obj) + off);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Where on the thing the prompt goes, as an offset from its own place. A small thing: the middle of what is drawn, as a
// pickup's own place is the middle of a cylinder it lies at the bottom of. A large one: the spot the look meets, as a
// machine's own place is at its foot; that spot stays until the look goes well away from it over the same thing.
void place(const FrameContext& fc, void* thing, bool fresh, const FVector& loc) {
    if (fresh) {
        g_off = {};
        g_half[0] = g_half[1] = 0.0f;
        struct {
            float mn[3], mx[3];
            uint8_t valid;
            uint8_t pad[39];
        } box{}; // Actor.GetRenderBoundingBox's return value (FBox), at the parms block's start
        g_small = script::call(thing, "GetRenderBoundingBox", &box) && box.valid && box.mx[0] - box.mn[0] < kSmallUu &&
                  box.mx[1] - box.mn[1] < kSmallUu && box.mx[2] - box.mn[2] < kSmallUu;
        if (g_small) {
            g_off = {(box.mn[0] + box.mx[0]) * 0.5f - loc.x, (box.mn[1] + box.mx[1]) * 0.5f - loc.y,
                     (box.mn[2] + box.mx[2]) * 0.5f - loc.z};
            g_half[0] = (box.mx[0] - box.mn[0]) * 0.5f;
            g_half[1] = (box.mx[1] - box.mn[1]) * 0.5f;
        }
    }
    if (g_small) return;
    const float eye[3] = {fc.camX, fc.camY, fc.camZ};
    float dir[3], hit[3];
    if (!gaze_pickup::eyes_chose(dir)) ue_rot_to_dir(FRotator{fc.camPitch, fc.camYaw, 0}, dir);
    if (!fresh) {
        const float to[3] = {loc.x + g_off.x - eye[0], loc.y + g_off.y - eye[1], loc.z + g_off.z - eye[2]};
        const float d = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (to[0] * dir[0] + to[1] * dir[1] + to[2] * dir[2] > d * kAwayCos) return;
    }
    if (hand_contact::ray_actor(fc.viewActor, eye, dir, kReachUu, hit) == thing)
        g_off = {hit[0] - loc.x, hit[1] - loc.y, hit[2] - loc.z};
}

} // namespace

void tick(const FrameContext& fc, bool gameplay) {
    const uint64_t now = GetTickCount64();
    void* thing = nullptr;
    if (gameplay && fc.pc && fc.viewActor && script::ready() && script::properties_ready(fc.viewActor)) {
        // An open container keeps its list up while the look is elsewhere: the list stays by the container.
        void *inventory = nullptr, *container = nullptr;
        if (read(fc.viewActor, L"InventoryManager", &inventory) && read(inventory, L"CurrentContainer", &container))
            read(container, L"Owner", &thing);
        if (!thing && (!read(fc.pc, L"CurrentUseFocus", &thing) || !thing)) read(fc.pc, L"CurrentHackFocus", &thing);
        FVector loc{};
        if (thing && read(thing, L"Location", &loc)) {
            const float dx = loc.x - fc.camX, dy = loc.y - fc.camY, dz = loc.z - fc.camZ;
            if (dx * dx + dy * dy + dz * dz < kFarthestUu * kFarthestUu) {
                place(fc, thing, thing != g_thing, loc);
                g_loc = FVector{loc.x + g_off.x, loc.y + g_off.y, loc.z + g_off.z};
                g_seenMs = now;
            }
        }
    }
    g_thing = thing;
    if (!g_seenMs || now - g_seenMs > kFadeMs) return;
    Spot s;
    // Its right edge as the head sees it, every frame: the player moves, the thing does not.
    float fwd[3];
    ue_rot_to_dir(FRotator{0, fc.camYaw, 0}, fwd);
    const float side = fabsf(fwd[1]) * g_half[0] + fabsf(fwd[0]) * g_half[1];
    game_point_to_xr(fc, seen_point(fc, FVector{g_loc.x - fwd[1] * side, g_loc.y + fwd[0] * side, g_loc.z}), s.p);
    g_seq.fetch_add(1, std::memory_order_acq_rel);
    g_spot = s;
    g_seq.fetch_add(1, std::memory_order_release);
    g_untilMs.store(now + 100, std::memory_order_relaxed);
}

bool get(float xrLocal[3]) {
    if (GetTickCount64() > g_untilMs.load(std::memory_order_relaxed)) return false;
    for (int tries = 0; tries < 4; ++tries) {
        const uint32_t a = g_seq.load(std::memory_order_acquire);
        const Spot s = g_spot;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (!(a & 1) && g_seq.load(std::memory_order_relaxed) == a) {
            memcpy(xrLocal, s.p, sizeof s.p);
            return true;
        }
    }
    return false;
}

} // namespace bvr::b1r::focus_spot
