#include "hand_contact.h"

#include "body.h"
#include "patterns.h"
#include "script_call.h"
#include "temporal.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"

#include <windows.h>
#include <d3d11.h>

#include <atomic>
#include <cmath>
#include <cstring>

namespace bvr::b1r::hand_contact {
namespace {

// ---- depth (render thread) ---------------------------------------------------------------------
// The viewmodel's slice: MinDepth 0, MaxDepth 0.010 (measured 2026-10-10; gun_flip.cpp keys on the same).
constexpr float kViewmodelMaxDepth = 0.0101f;

std::atomic<bool> g_depth{true};
D3D11_VIEWPORT g_saved[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
UINT g_savedCount = 0;   // non-zero: the game's viewports to put back after this draw
uint32_t g_widened = 0;  // draws widened, for the log

// ---- contact (game thread) ---------------------------------------------------------------------
std::atomic<bool> g_push{false};   // off until the traces answer (ENGINE_NOTES 2026-12-14)
std::atomic<float> g_strength{1.0f};

constexpr float kMinSpeedUuS = 80.0f;   // slower than this (0.8 m/s at the shipped scale) is a touch, not a hit
constexpr float kMaxDtS = 0.1f;         // a longer gap is a hitch or a teleport: start over
constexpr float kKnucklesUu = 8.0f;     // the striking point: this far ahead of the grip pose
constexpr float kHandExtentUu = 4.0f;   // the swept box's half size
constexpr float kRepushS = 0.25f;       // the same prop is not pushed again sooner
constexpr uint8_t kPhysHavok = 1;       // Actor.uc EPhysics PHYS_Havok

struct Hand {
    bool valid = false;
    float loc[3] = {};
    bool inWall = false;
    void* lastActor = nullptr;
    double lastPushS = 0.0;
};
Hand g_hand[2];
double g_lastS = 0.0;
uint32_t g_pushes = 0, g_walls = 0, g_traceFails = 0;
double g_logS = 0.0;
std::atomic<bool> g_probe{false};

double now_s() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / static_cast<double>(f.QuadPart);
}

template <class T>
bool rd(const void* p, T* out) {
    __try {
        memcpy(out, p, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Actor.Trace(out HitLocation, out HitNormal, TraceEnd, optional TraceStart, optional bTraceActors,
// optional Extent, optional out Material, optional bCheckSkeletalBoneModels, optional out SkeletalRegionHit)
// -> Actor. Every optional given, so the native never falls back to its own location.
void* trace(void* from, const float start[3], const float end[3], float extent, float hit[3]) {
    struct {
        float hitLoc[3], hitNorm[3], end[3], start[3];
        uint32_t traceActors;
        float extent[3];
        void* material;
        uint32_t checkBones;
        uint8_t region, pad[3];
        void* ret;
        int32_t slack[8];
    } p{};
    memcpy(p.end, end, sizeof p.end);
    memcpy(p.start, start, sizeof p.start);
    p.traceActors = 1;
    p.extent[0] = p.extent[1] = p.extent[2] = extent;
    if (!script::call(from, "Trace", &p)) {
        ++g_traceFails;
        return nullptr;
    }
    memcpy(hit, p.hitLoc, sizeof p.hitLoc);
    return p.ret;
}

// Actor.FastTrace(TraceEnd, optional TraceStart) -> bool: true when no world geometry is in the way.
bool clear_line(void* from, const float start[3], const float end[3]) {
    struct {
        float end[3], start[3];
        uint32_t ret;
        int32_t slack[4];
    } p{};
    memcpy(p.end, end, sizeof p.end);
    memcpy(p.start, start, sizeof p.start);
    p.ret = 1;
    return !script::call(from, "FastTrace", &p) || p.ret != 0;
}

bool is_havok_prop(void* a) {
    if (!script::properties_ready(a)) return false;
    const int32_t off = script::property_offset(a, L"Physics");
    uint8_t phys = 0;
    return off >= 0 && rd(static_cast<uint8_t*>(a) + off, &phys) && phys == kPhysHavok;
}

// The prop takes the hand's speed along the swing (mass-free: Actor.HavokSetLinearVelocity), plus a little
// spin from where it was struck (Actor.HavokImpartImpulse at the hit point does both for heavy props).
void push(void* a, const float vel[3], const float hit[3]) {
    struct {
        uint32_t activate;
        int32_t slack[4];
    } act{1, {}};
    script::call(a, "HavokActivate", &act);
    struct {
        int32_t bone[2];
        float ret[3];
        int32_t slack[4];
    } get{};
    float cur[3] = {};
    if (script::call(a, "HavokGetLinearVelocity", &get)) memcpy(cur, get.ret, sizeof cur);
    const float k = g_strength.load(std::memory_order_relaxed);
    struct {
        float v[3];
        int32_t bone[2];
        int32_t slack[4];
    } set{};
    for (int i = 0; i < 3; ++i) set.v[i] = cur[i] + vel[i] * k;
    script::call(a, "HavokSetLinearVelocity", &set);
    struct {
        float impulse[3], pos[3];
        int32_t bone[2];
        int32_t slack[4];
    } imp{};
    for (int i = 0; i < 3; ++i) {
        imp.impulse[i] = vel[i] * k * 0.5f;
        imp.pos[i] = hit[i];
    }
    script::call(a, "HavokImpartImpulse", &imp);
}

} // namespace

// ---- depth ---------------------------------------------------------------------------------------
void before_draw(ID3D11DeviceContext* ctx) {
    g_savedCount = 0;
    if (!g_depth.load(std::memory_order_relaxed) || !ctx) return;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    UINT n = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ctx->RSGetViewports(&n, vp);
    if (!n || vp[0].MinDepth != 0.0f || !(vp[0].MaxDepth > 0.0f) || vp[0].MaxDepth > kViewmodelMaxDepth) return;
    memcpy(g_saved, vp, n * sizeof(D3D11_VIEWPORT));
    g_savedCount = n;
    for (UINT i = 0; i < n; ++i) vp[i].MaxDepth = 1.0f;
    ctx->RSSetViewports(n, vp);
    ++g_widened;
}

void after_draw(ID3D11DeviceContext* ctx) {
    if (!g_savedCount || !ctx) return;
    ctx->RSSetViewports(g_savedCount, g_saved);   // the game's own state, as its cache believes it is
    g_savedCount = 0;
}

bool depth_on() { return g_depth.load(std::memory_order_relaxed); }

// ---- contact -------------------------------------------------------------------------------------
void on_world_change() {
    for (Hand& h : g_hand) h = Hand{};
}

void on_calcview(const FrameContext& ctx) {
    if (g_depth.load(std::memory_order_relaxed)) temporal::arm_draw_tap();
    const double t = now_s();
    const double dt = t - g_lastS;
    g_lastS = t;
    void* pawn = ctx.viewActor;
    if (!g_push.load(std::memory_order_relaxed) || !ctx.vrDriving || !pawn || !script::ready() ||
        !body::is_gameplay_view(pawn) || dt <= 0.0 || dt > kMaxDtS) {
        on_world_change();
        return;
    }
    const float head[3] = {ctx.camX, ctx.camY, ctx.camZ};
    if (g_probe.exchange(false)) {
        FRotator r{ctx.camPitch, ctx.camYaw, 0};
        float f[3];
        ue_rot_to_dir(r, f);
        const float end[3] = {head[0] + f[0] * 2000.0f, head[1] + f[1] * 2000.0f, head[2] + f[2] * 2000.0f};
        float hit[3] = {};
        void* a = trace(pawn, head, end, 0.0f, hit);
        const wchar_t* cls = a ? patterns::object_class_name(a) : nullptr;
        BVR_LOG("[contact] probe from %.1f %.1f %.1f: hit %S (%s) at %.1f %.1f %.1f, %.0f uu away; FastTrace to the end %s",
                head[0], head[1], head[2], cls ? cls : L"nothing", a && is_havok_prop(a) ? "a Havok prop" : "not a prop",
                hit[0], hit[1], hit[2],
                std::sqrt((hit[0] - head[0]) * (hit[0] - head[0]) + (hit[1] - head[1]) * (hit[1] - head[1]) +
                          (hit[2] - head[2]) * (hit[2] - head[2])),
                clear_line(pawn, head, end) ? "clear" : "BLOCKED");
        // The raw parameter block of a trace straight down, for the layout.
        float blk[32] = {};
        float* e = blk + 6;
        float* st = blk + 9;
        e[0] = head[0]; e[1] = head[1]; e[2] = head[2] - 2000.0f;
        st[0] = head[0]; st[1] = head[1]; st[2] = head[2];
        reinterpret_cast<uint32_t*>(blk)[12] = 1;
        const bool ok = script::call(pawn, "Trace", blk);
        char line[512];
        int at = 0;
        for (int i = 0; i < 24; ++i)
            at += _snprintf_s(line + at, sizeof line - at, _TRUNCATE, " %08X", reinterpret_cast<uint32_t*>(blk)[i]);
        BVR_LOG("[contact] probe down (call %s):%s", ok ? "ok" : "FAILED", line);
    }
    const bool lefty = bvr::input::left_handed();
    for (int i = 0; i < 2; ++i) {
        Hand& h = g_hand[i];
        bvr::vr::HeadPose hp{};
        if (!bvr::vr::get_hand_pose(i, false, hp)) {
            h = Hand{};
            continue;
        }
        const float pos[3] = {hp.px, hp.py, hp.pz};
        const float quat[4] = {hp.qx, hp.qy, hp.qz, hp.qw};
        const GamePose gp = xr_pose_to_game(ctx, pos, quat);
        float fwd[3];
        ue_rot_to_dir(gp.rot, fwd);
        const float cur[3] = {gp.loc.x + fwd[0] * kKnucklesUu, gp.loc.y + fwd[1] * kKnucklesUu,
                              gp.loc.z + fwd[2] * kKnucklesUu};
        const int phys = lefty ? 1 - i : i;

        // Into a wall: one short buzz as the hand goes in.
        const bool inWall = !clear_line(pawn, head, cur);
        if (inWall && !h.inWall) {
            bvr::vr::pulse_hand(phys, 0.3f, 20);
            ++g_walls;
        }
        h.inWall = inWall;

        if (h.valid && !inWall) {
            const float d[3] = {cur[0] - h.loc[0], cur[1] - h.loc[1], cur[2] - h.loc[2]};
            const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            const float speed = len / static_cast<float>(dt);
            if (speed >= kMinSpeedUuS) {
                float hit[3] = {};
                void* a = trace(pawn, h.loc, cur, kHandExtentUu, hit);
                if (a && a != pawn && is_havok_prop(a) && (a != h.lastActor || t - h.lastPushS > kRepushS)) {
                    const float vel[3] = {d[0] / static_cast<float>(dt), d[1] / static_cast<float>(dt),
                                          d[2] / static_cast<float>(dt)};
                    push(a, vel, hit);
                    bvr::vr::pulse_hand(phys, std::fmin(1.0f, 0.3f + speed / 600.0f), 35);
                    h.lastActor = a;
                    h.lastPushS = t;
                    ++g_pushes;
                    const wchar_t* cls = patterns::object_class_name(a);
                    BVR_LOG("[contact] %s hand pushed %S at %.0f uu/s (hit %.1f %.1f %.1f)", i ? "right" : "left",
                            cls ? cls : L"?", speed, hit[0], hit[1], hit[2]);
                }
            }
        }
        memcpy(h.loc, cur, sizeof h.loc);
        h.valid = true;
    }
    if (t - g_logS > 5.0) {
        g_logS = t;
        if (g_pushes || g_walls || g_traceFails || g_widened)
            BVR_LOG("[contact] 5 s: %u pushes, %u wall touches, %u failed traces, %u hands draws given true depth",
                    g_pushes, g_walls, g_traceFails, g_widened);
        g_pushes = g_walls = g_traceFails = 0;
        g_widened = 0;
    }
}

void handle_command(const char* args) {
    if (!args) return;
    if (strncmp(args, "probe", 5) == 0) g_probe.store(true);
    else if (strncmp(args, "depth on", 8) == 0) set_depth(true);
    else if (strncmp(args, "depth off", 9) == 0) set_depth(false);
    else if (strncmp(args, "push on", 7) == 0) set_push(true);
    else if (strncmp(args, "push off", 8) == 0) set_push(false);
    else BVR_LOG("[contact] usage: vrcontact probe | depth on|off | push on|off");
}

void set_depth(bool on) {
    if (g_depth.exchange(on) != on) BVR_LOG("[contact] hands behind walls %s", on ? "on" : "off");
}
void set_push(bool on) {
    if (g_push.exchange(on) != on) BVR_LOG("[contact] pushing props with the hands %s", on ? "on" : "off");
}
bool push_on() { return g_push.load(std::memory_order_relaxed); }
void set_push_strength(float s) { g_strength.store(s < 0.0f ? 0.0f : s > 4.0f ? 4.0f : s); }
float push_strength() { return g_strength.load(std::memory_order_relaxed); }

} // namespace bvr::b1r::hand_contact
