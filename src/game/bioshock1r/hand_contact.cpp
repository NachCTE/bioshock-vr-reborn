#include "hand_contact.h"

#include "aim.h"
#include "body.h"
#include "gun_geometry.h"
#include "hands.h"
#include "muzzle.h"
#include "patterns.h"
#include "script_call.h"
#include "surface_stop.h"
#include "temporal.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"

#include <windows.h>
#include <d3d11.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>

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
std::atomic<bool> g_push{true};
std::atomic<bool> g_solidHands{true};   // the hands and the weapon stop at world geometry
std::atomic<bool> g_wholeGun{true};     // the gun's whole box stops at it too, not only the line to its muzzle
// The head in world geometry (a lean into a wall): 0 the view fades out (the comfort veil), 1 the head stops at the
// surface, 2 nothing.
std::atomic<int> g_headMode{0};
// The fade starts with the head this close to a surface (the trace's box) and is complete kFadeDepthUu later -
// before the eye reaches the surface, so the far side of the wall is never seen. Its opacity follows the depth,
// smoothed in time. (2026-12-14: a fixed linear animation with the camera held at the surface was tried for a
// frame-rate drop; the drop was the Debug build, and the owner preferred this one.)
constexpr float kFadeExtentUu = 14.0f;
constexpr float kFadeDepthUu = 10.0f;
constexpr float kVeilCloseRate = 25.0f; // per second toward a more closed veil: about 0.1 s
constexpr float kVeilOpenRate = 10.0f;  // and toward a more open one
float g_veilNow = 0.0f;                 // game thread, 0 clear .. 1 covered
double g_veilS = 0.0;
std::atomic<float> g_strength{1.0f};

constexpr float kMinSpeedUuS = 80.0f;   // slower than this (0.8 m/s at the shipped scale) is a touch, not a hit
constexpr float kMaxSpeedUuS = 1500.0f; // a faster swing is a tracking glitch or a teleport: thrown at this
constexpr float kMaxDtS = 0.1f;         // a longer gap is a hitch or a teleport: start over
constexpr float kKnucklesUu = 8.0f;     // the striking point: this far ahead of the grip pose
constexpr float kHandExtentUu = 4.0f;   // the swept box's half size: the fist's and the barrel's thickness
constexpr float kHeadExtentUu = 6.0f;   // the head's: keeps the near plane off the wall
constexpr float kGunReachUu = 30.0f;    // a gun's muzzle past the knuckles until the drawn one is measured (the pistol's)
constexpr float kWrenchReachUu = 20.0f; // the wrench's head past the knuckles (no muzzle socket to measure; 40 hit
                                        // walls well before the drawn head did, the owner's 2026-12-14 run)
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
uint32_t g_pushes = 0, g_walls = 0, g_traceFails = 0, g_swings = 0;
void* g_lastStruck = nullptr;   // the last actor a swing met, for the log
// The game-thread cost of all of this (on_calcview and clamp_head), for the 5 s line: a frame-rate question gets a
// number instead of a guess (the owner's 2026-12-14 frame-rate report).
double g_costS = 0.0, g_costMaxS = 0.0;
uint32_t g_costN = 0, g_traces = 0;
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

// ULevel::SingleLineCheck called as execTrace calls it (patterns.h): the script's Trace and FastTrace, called by
// name, write nothing back (ENGINE_NOTES 2026-12-14). The actor hit, or null; `hit` its location, `norm` (optional)
// the surface's normal there.
using LineCheckFn = int(__thiscall*)(void* level, void* result, void* source, const float* end, const float* start,
                                     uint32_t flags, const float* extent, int);
void* trace(void* from, const float start[3], const float end[3], float extent, uint32_t flags, float hit[3],
            float* norm = nullptr) {
    void* level = nullptr;
    void** vt = nullptr;
    LineCheckFn fn = nullptr;
    const auto* image = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    if (!rd(static_cast<uint8_t*>(from) + patterns::kActorXLevelOffset, &level) || !level || !rd(level, &vt) || !vt ||
        !rd(reinterpret_cast<uint8_t*>(vt) + patterns::kLevelSingleLineCheckVtbl, &fn) ||
        reinterpret_cast<const uint8_t*>(fn) != image + patterns::kLevelSingleLineCheckRva) {
        ++g_traceFails;   // not the level this build's table describes: nothing is called
        return nullptr;
    }
    struct {
        void* next;
        void* actor;
        float loc[3], norm[3];
        void* primitive;
        float time;
        int32_t item;
        void* material;
        int32_t slack[16];   // licensee fields past the UE2 ones
    } r{};
    r.time = 1.0f;
    r.item = -1;
    const float ext[3] = {extent, extent, extent};
    __try {
        fn(level, &r, from, end, start, flags, ext, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++g_traceFails;
        return nullptr;
    }
    ++g_traces;
    memcpy(hit, r.loc, sizeof r.loc);
    if (norm) memcpy(norm, r.norm, sizeof r.norm);
    return r.actor;
}

// The same for a box, past the invisible walls (surface_stop.h): what it meets that is drawn, or null.
void* trace_seen(void* from, const float start[3], const float end[3], float extent, uint32_t flags, float hit[3],
                 float norm[3]) {
    void* met = nullptr;
    const auto probe = [&](const float* a, const float* b, float ext) {
        surface_stop::Hit h;
        met = trace(from, a, b, ext, flags, h.at, h.normal);
        h.any = met != nullptr;
        const wchar_t* cls = met ? patterns::object_class_name(met) : nullptr;
        h.visible = !cls || wcscmp(cls, L"BlockingVolume") != 0;
        return h;
    };
    return surface_stop::find(start, end, extent, probe, hit, norm) ? met : nullptr;
}

// True when no world geometry lies between the two points.
bool clear_line(void* from, const float start[3], const float end[3]) {
    float hit[3];
    return !trace(from, start, end, 0.0f, patterns::kTraceWorld, hit);
}

bool is_havok_prop(void* a) {
    if (!script::properties_ready(a)) return false;
    const int32_t off = script::property_offset(a, L"Physics");
    uint8_t phys = 0;
    return off >= 0 && rd(static_cast<uint8_t*>(a) + off, &phys) && phys == kPhysHavok;
}

// The prop takes the hand's speed along the swing (mass-free: Actor.HavokSetLinearVelocity), plus a little
// spin from where it was struck (Actor.HavokImpartImpulse at the hit point does both for heavy props).
void push_prop(void* a, const float vel[3], const float hit[3]) {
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

float ray_hit_uu(void* from, const float start[3], const float dir[3], float maxUu) {
    if (!from) return -1.0f;
    const float end[3] = {start[0] + dir[0] * maxUu, start[1] + dir[1] * maxUu, start[2] + dir[2] * maxUu};
    float hit[3] = {};
    const uint32_t fails = g_traceFails;
    if (!trace(from, start, end, 0.0f, patterns::kTraceActors, hit)) return g_traceFails != fails ? -1.0f : maxUu;
    const float v[3] = {hit[0] - start[0], hit[1] - start[1], hit[2] - start[2]};
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

void* ray_actor(void* from, const float start[3], const float dir[3], float maxUu, float hit[3]) {
    if (!from) return nullptr;
    const float end[3] = {start[0] + dir[0] * maxUu, start[1] + dir[1] * maxUu, start[2] + dir[2] * maxUu};
    return trace(from, start, end, 0.0f, patterns::kTraceActors, hit);
}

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

bool drew_hands() { return g_savedCount != 0; }
bool depth_on() { return g_depth.load(std::memory_order_relaxed); }

// ---- contact -------------------------------------------------------------------------------------
void on_world_change() {
    for (int i = 0; i < 2; ++i) {
        g_hand[i] = Hand{};
        bvr::vr::set_hand_offset(i, nullptr);
    }
}

namespace {
// The weapon's tip along the aim pose, UU from the aim pose's origin (0: no weapon in this hand). A gun's is its
// drawn muzzle as the aim measures it (aim::barrel_offset_cm, so each gun its own length - the Tommy's barrel is
// twice the pistol's); the wrench, with no muzzle socket, a fixed length.
// The gun's measured reach is LATCHED while the hand is free and held while it is against a wall: the measure reads
// the drawn gun, and the drawn gun is where the correction put it, so a live value fed the correction back into
// itself and the gun shook along its barrel at the wall (the owner's 2026-12-14 run).
// The tip stops this much past the measured muzzle (negative: short of it) - the owner saw guns stop about 10 cm
// short of the wall with the muzzle and a 4 uu box. `vrcontact tip <uu>` tunes it live.
std::atomic<float> g_tipTrimUu{4.0f};
constexpr float kTipExtentUu = 1.0f;   // the tip's box: a barrel's end, not a fist
float g_reachUu = 0.0f;
char g_reachKey[64] = {};
float weapon_reach_uu(const FrameContext& ctx, int slot, bool mayMeasure) {
    if (slot != 1) return 0.0f;   // the role slot holding the weapon (left-handed swaps the physical hand)
    char key[64];
    aim::weapon_key_name(key, sizeof key);
    if (key[0] == '-' || !key[0]) return 0.0f;
    if (aim::weapon_key_is("Wrench")) return kKnucklesUu + kWrenchReachUu;
    if (strcmp(key, g_reachKey) != 0) {
        strcpy_s(g_reachKey, key);
        g_reachUu = 0.0f;
    }
    float cm[3];
    if (mayMeasure && aim::barrel_offset_cm(slot, cm) && cm[0] > 0.0f)
        g_reachUu = cm[0] * (ctx.worldScale > 1.0f ? ctx.worldScale : 100.0f) / 100.0f;
    return (g_reachUu > 0.0f ? g_reachUu : kKnucklesUu + kGunReachUu) + g_tipTrimUu.load(std::memory_order_relaxed);
}

void add(float* a, const float* b, float k) {
    for (int i = 0; i < 3; ++i) a[i] += b[i] * k;
}

float dist3(const float* a, const float* b) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// 2026-12-15: the whole gun. Its box (gun_geometry.h kBounds, measured from its mesh) is put on the drawn gun through
// the engine's own bones, and its eight corners are kept in the aim pose's frame (fwd, right, up), so each frame they
// follow the controller. Like the muzzle's reach above they are LATCHED while the hand is free and held against a
// wall: the drawn gun is where the correction put it. Lightly smoothed: the bones are read a frame late. The wrench and
// a gun the table does not know keep the line to the muzzle alone.
struct GunBox {
    char key[64] = {};
    bool valid = false;
    float c[8][3] = {}; // the corners, UU along the aim pose's fwd, right, up from its origin
};
GunBox g_box;

// The box on the drawn gun now, world. False when a bone is missing, the drawn gun does not match the table, or it is not
// in the hand at `hand` (a scene or a hack just ended): latched from there, the box held the hand far off for good.
constexpr float kInHandSlackUu = 15.0f; // the aim pose to the grip, about 15 cm
bool drawn_box(void* weapon, const gun_geometry::Bounds& b, const float hand[3], float out[8][3]) {
    static const gun_geometry::Bounds* s_row = nullptr;
    static int32_t s_frame = -1, s_ref = -1;
    if (s_row != &b) {
        s_row = &b;
        s_frame = script::name_index(b.frame);
        s_ref = strcmp(b.ref, "muzzle") ? script::name_index(b.ref) : -1;
    }
    float o[3], ax[3][3], r[3], rax[3][3], sax[3][3];
    if (s_frame < 0 || !muzzle::bone_coords(weapon, s_frame, o, ax)) return false;
    const bool refOk = s_ref >= 0 ? muzzle::bone_coords(weapon, s_ref, r, rax) : muzzle::locate(weapon, r, sax, rax);
    const float authored[3] = {b.refAt.x, b.refAt.y, b.refAt.z}, zero[3] = {};
    const float scale = refOk ? dist3(o, r) / dist3(authored, zero) : 0.0f;
    if (!(scale > 0.2f && scale < 5.0f)) return false;
    // The check that the table's frame is the engine's: the reference point predicted from the frame lands on the
    // drawn one. A wrong axis convention puts it tens of units away.
    float at[3];
    for (int k = 0; k < 3; ++k) at[k] = o[k] + scale * (authored[0] * ax[0][k] + authored[1] * ax[1][k] + authored[2] * ax[2][k]);
    const float err = dist3(at, r);
    static const gun_geometry::Bounds* s_said = nullptr;
    if (s_said != &b) {
        s_said = &b;
        BVR_LOG("[contact] %ls box: drawn at %.2fx the mesh, frame check %.1f uu off (of %.0f)", b.cls, scale, err,
                dist3(o, r));
    }
    if (err > 0.15f * dist3(o, r)) return false;
    gun_geometry::box_corners(b, o, ax, scale, out);
    return gun_geometry::box_in_hand(b, scale, out, hand, kInHandSlackUu);
}

// The held gun's corners in world this frame, into `out`; how many (0: none).
int gun_box(int slot, bool mayMeasure, const float aimOrg[3], const FRotator& aimRot,
            float out[8][3]) {
    if (slot != 1 || !g_wholeGun.load(std::memory_order_relaxed)) return 0;
    char key[64];
    aim::weapon_key_name(key, sizeof key);
    if (strcmp(key, g_box.key) != 0) {
        strcpy_s(g_box.key, key);
        g_box.valid = false;
    }
    float f[3], r[3], u[3];
    ue_rot_basis(aimRot, f, r, u);
    void* weapon = nullptr;
    const gun_geometry::Bounds* b = nullptr;
    float w[8][3];
    if (mayMeasure && hands::current_holdable(&weapon) && weapon &&
        (b = gun_geometry::find_bounds(patterns::object_class_name(weapon))) != nullptr && drawn_box(weapon, *b, aimOrg, w)) {
        const float a = g_box.valid ? 0.3f : 1.0f;
        for (int i = 0; i < 8; ++i) {
            const float d[3] = {w[i][0] - aimOrg[0], w[i][1] - aimOrg[1], w[i][2] - aimOrg[2]};
            const float l[3] = {d[0] * f[0] + d[1] * f[1] + d[2] * f[2], d[0] * r[0] + d[1] * r[1] + d[2] * r[2],
                                d[0] * u[0] + d[1] * u[1] + d[2] * u[2]};
            for (int k = 0; k < 3; ++k) g_box.c[i][k] += a * (l[k] - g_box.c[i][k]);
        }
        g_box.valid = true;
    }
    if (!g_box.valid) return 0;
    for (int i = 0; i < 8; ++i)
        for (int k = 0; k < 3; ++k)
            out[i][k] = aimOrg[k] + g_box.c[i][0] * f[k] + g_box.c[i][1] * r[k] + g_box.c[i][2] * u[k];
    return 8;
}

// The game-space correction `c` as an XR-space offset: xr_pose_to_game is a scaled rotation plus a translation, so
// its linear part is read from three probe steps and inverted by its transpose over the scale squared.
void game_to_xr_delta(const FrameContext& ctx, const float c[3], float out[3]) {
    const float q[4] = {0, 0, 0, 1};
    const float o[3] = {0, 0, 0};
    const GamePose g0 = xr_pose_to_game(ctx, o, q);
    float col[3][3];
    for (int k = 0; k < 3; ++k) {
        float e[3] = {0, 0, 0};
        e[k] = 1.0f;
        const GamePose gk = xr_pose_to_game(ctx, e, q);
        col[k][0] = gk.loc.x - g0.loc.x;
        col[k][1] = gk.loc.y - g0.loc.y;
        col[k][2] = gk.loc.z - g0.loc.z;
    }
    const float s2 = col[0][0] * col[0][0] + col[0][1] * col[0][1] + col[0][2] * col[0][2];
    for (int k = 0; k < 3; ++k) out[k] = s2 > 0 ? (col[k][0] * c[0] + col[k][1] * c[1] + col[k][2] * c[2]) / s2 : 0;
}

// The hand as a rigid chain - head to wrist, wrist to knuckles, knuckles to the weapon's tip - each link traced
// against the world from the end the previous link left in the clear. Where a link meets geometry the whole hand
// is moved back by what that point went in, so the fist and the weapon stop at the surface. Then the gun's box
// corners (gun_box), each traced from the knuckles, the same way. The correction, game UU.
bool solve_hand(void* pawn, const float head[3], const float wrist[3], const float fwd[3], const float aimOrg[3],
                const float aimFwd[3], float reach, const float (*box)[3], int boxN, float corr[3]) {
    float pts[3][3];
    memcpy(pts[0], wrist, sizeof pts[0]);
    memcpy(pts[1], wrist, sizeof pts[1]);
    add(pts[1], fwd, kKnucklesUu);
    memcpy(pts[2], aimOrg, sizeof pts[2]);
    add(pts[2], aimFwd, reach);
    const int n = reach > 0 ? 3 : 2;
    corr[0] = corr[1] = corr[2] = 0;
    float from[3];
    memcpy(from, head, sizeof from);
    bool hitAny = false;
    for (int i = 0; i < n; ++i) {
        float p[3];
        for (int k = 0; k < 3; ++k) p[k] = pts[i][k] + corr[k];
        float hit[3], norm[3];
        if (trace_seen(pawn, from, p, i == 2 ? kTipExtentUu : kHandExtentUu, patterns::kTraceWorld, hit, norm)) {
            for (int k = 0; k < 3; ++k) corr[k] += hit[k] - p[k];
            memcpy(from, hit, sizeof from);
            hitAny = true;
        } else {
            memcpy(from, p, sizeof from);
        }
    }
    for (int j = 0; j < boxN; ++j) {
        float kn[3], p[3], hit[3];
        for (int k = 0; k < 3; ++k) {
            kn[k] = pts[1][k] + corr[k];
            p[k] = box[j][k] + corr[k];
        }
        // Out of the surface along its normal, by how far the corner went in: the trace runs from the knuckles, so
        // moving back along it pushed the gun backwards whatever face hit (the owner's 2026-12-15 run, a side or the
        // stock against a wall). A normal that is not one keeps that old way.
        float n[3];
        if (trace_seen(pawn, kn, p, kTipExtentUu, patterns::kTraceWorld, hit, n)) {
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            const float depth = len > 0.9f && len < 1.1f
                                    ? ((hit[0] - p[0]) * n[0] + (hit[1] - p[1]) * n[1] + (hit[2] - p[2]) * n[2]) / len
                                    : -1.0f;
            for (int k = 0; k < 3; ++k) corr[k] += depth >= 0.0f ? n[k] / len * depth : hit[k] - p[k];
            hitAny = true;
        }
    }
    return hitAny;
}
} // namespace

static bool clamp_head_body(void* pawn, const float base[3], float head[3]);
static void on_calcview_body(const FrameContext& ctx);

static void note_cost(double t0) {
    const double c = now_s() - t0;
    g_costS += c;
    if (c > g_costMaxS) g_costMaxS = c;
}

bool clamp_head(void* pawn, const float base[3], float head[3]) {
    const double t0 = now_s();
    const bool r = clamp_head_body(pawn, base, head);
    note_cost(t0);
    return r;
}

void on_calcview(const FrameContext& ctx) {
    const double t0 = now_s();
    on_calcview_body(ctx);
    note_cost(t0);
    ++g_costN;
}

static bool clamp_head_body(void* pawn, const float base[3], float head[3]) {
    const int mode = g_headMode.load(std::memory_order_relaxed);
    float target = 0.0f;
    bool moved = false;
    float hit[3], norm[3];
    void* met = nullptr;
    if (mode != 2 && pawn &&
        (met = trace_seen(pawn, base, head, mode == 1 ? kHeadExtentUu : kFadeExtentUu, patterns::kTraceWorld, hit, norm)) != nullptr) {
        if (mode == 1) {
            memcpy(head, hit, sizeof hit);
            moved = true;
        } else {
            const float d[3] = {head[0] - hit[0], head[1] - hit[1], head[2] - hit[2]};
            target = std::fmin(1.0f, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / kFadeDepthUu);
        }
    }
    // Progressive both ways: the depth sets where the veil goes, time how fast it gets there.
    const double t = now_s();
    const float dt = static_cast<float>(std::fmin(0.1, t - g_veilS));
    g_veilS = t;
    const float rate = target > g_veilNow ? kVeilCloseRate : kVeilOpenRate;
    g_veilNow += (target - g_veilNow) * std::fmin(1.0f, dt * rate);
    if (g_veilNow < 0.005f && target == 0.0f) g_veilNow = 0.0f;
    // Each fade's start and end, to line up against pacetrace.log's frame rate (the owner's 2026-12-14 report of a
    // frame-rate drop leaving a fade).
    static double s_inS = -1.0;
    static float s_peak = 0.0f;
    if (g_veilNow > 0.0f && s_inS < 0.0) {
        s_inS = t;
        s_peak = 0.0f;
        const wchar_t* cls = met ? patterns::object_class_name(met) : nullptr;
        BVR_LOG("[contact] fade in at %S", cls ? cls : L"nothing");
    }
    if (g_veilNow > s_peak) s_peak = g_veilNow;
    if (g_veilNow == 0.0f && s_inS >= 0.0) {
        BVR_LOG("[contact] fade out after %.2f s (deepest %.0f%%)", t - s_inS, s_peak * 100.0f);
        s_inS = -1.0;
    }
    bvr::vr::set_comfort_veil(g_veilNow);
    return moved;
}

static void on_calcview_body(const FrameContext& ctx) {
    if (g_depth.load(std::memory_order_relaxed)) temporal::arm_draw_tap();
    const double t = now_s();
    const double dt = t - g_lastS;
    g_lastS = t;
    void* pawn = ctx.viewActor;
    const bool solid = g_solidHands.load(std::memory_order_relaxed);
    const bool push = g_push.load(std::memory_order_relaxed) && script::ready();
    if ((!solid && !push) || !ctx.vrDriving || !pawn || !body::is_gameplay_view(pawn)) {
        on_world_change();
        return;
    }
    const float head[3] = {ctx.camX, ctx.camY, ctx.camZ};
    const bool probe = g_probe.exchange(false);
    if (probe) {
        FRotator r{ctx.camPitch, ctx.camYaw, 0};
        float f[3];
        ue_rot_to_dir(r, f);
        const float end[3] = {head[0] + f[0] * 2000.0f, head[1] + f[1] * 2000.0f, head[2] + f[2] * 2000.0f};
        float hit[3] = {};
        void* a = trace(pawn, head, end, 0.0f, patterns::kTraceActors, hit);
        const wchar_t* cls = a ? patterns::object_class_name(a) : nullptr;
        BVR_LOG("[contact] probe from %.1f %.1f %.1f: hit %S (%s) at %.1f %.1f %.1f",
                head[0], head[1], head[2], cls ? cls : L"nothing", a && is_havok_prop(a) ? "a Havok prop" : "not a prop",
                hit[0], hit[1], hit[2]);
    }
    const bool swingOk = dt > 0.0 && dt <= kMaxDtS;
    const bool lefty = bvr::input::left_handed();
    for (int i = 0; i < 2; ++i) {
        Hand& h = g_hand[i];
        bvr::vr::HeadPose hp{}, ap{};
        if (!bvr::vr::get_hand_pose_raw(i, false, hp)) {
            h = Hand{};
            bvr::vr::set_hand_offset(i, nullptr);
            continue;
        }
        const float pos[3] = {hp.px, hp.py, hp.pz};
        const float quat[4] = {hp.qx, hp.qy, hp.qz, hp.qw};
        const GamePose gp = xr_pose_to_game(ctx, pos, quat);
        float fwd[3], aimFwd[3], aimOrg[3] = {gp.loc.x, gp.loc.y, gp.loc.z};
        FRotator aimRot = gp.rot;
        ue_rot_to_dir(gp.rot, fwd);
        memcpy(aimFwd, fwd, sizeof aimFwd);
        if (bvr::vr::get_hand_pose_raw(i, true, ap)) {
            const float apos[3] = {ap.px, ap.py, ap.pz};
            const float aq[4] = {ap.qx, ap.qy, ap.qz, ap.qw};
            const GamePose ag = xr_pose_to_game(ctx, apos, aq);
            ue_rot_to_dir(ag.rot, aimFwd);
            aimRot = ag.rot;
            aimOrg[0] = ag.loc.x;
            aimOrg[1] = ag.loc.y;
            aimOrg[2] = ag.loc.z;
        }
        const float wrist[3] = {gp.loc.x, gp.loc.y, gp.loc.z};
        const int phys = lefty ? 1 - i : i;

        float corr[3] = {0, 0, 0};
        float box[8][3];
        const int boxN = solid ? gun_box(i, !h.inWall, aimOrg, aimRot, box) : 0;
        const bool inWall = solid && solve_hand(pawn, head, wrist, fwd, aimOrg, aimFwd, weapon_reach_uu(ctx, i, !h.inWall),
                                                box, boxN, corr);
        float d[3];
        game_to_xr_delta(ctx, corr, d);
        bvr::vr::set_hand_offset(i, inWall ? d : nullptr);
        if (inWall && !h.inWall) {
            bvr::vr::pulse_hand(phys, 0.3f, 20);
            ++g_walls;
        }
        h.inWall = inWall;
        if (probe)
            BVR_LOG("[contact] probe: %s hand at %.1f %.1f %.1f, held back %.1f %.1f %.1f uu (reach %.0f)",
                    i ? "right" : "left", wrist[0], wrist[1], wrist[2], corr[0], corr[1], corr[2], weapon_reach_uu(ctx, i, false));

        // The striking point, where the hand is drawn: knuckles after the correction.
        float cur[3];
        for (int k = 0; k < 3; ++k) cur[k] = wrist[k] + fwd[k] * kKnucklesUu + corr[k];
        if (push && swingOk && h.valid) {
            const float dv[3] = {cur[0] - h.loc[0], cur[1] - h.loc[1], cur[2] - h.loc[2]};
            const float len = std::sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
            const float speed = len / static_cast<float>(dt);
            if (speed >= kMinSpeedUuS) {
                float hit[3] = {}, norm[3];
                void* a = trace_seen(pawn, h.loc, cur, kHandExtentUu, patterns::kTraceActors, hit, norm);
                ++g_swings;
                if (a) g_lastStruck = a;
                if (a && a != pawn && is_havok_prop(a) && (a != h.lastActor || t - h.lastPushS > kRepushS)) {
                    const float k = std::fmin(speed, kMaxSpeedUuS) / len;
                    const float vel[3] = {dv[0] * k, dv[1] * k, dv[2] * k};
                    push_prop(a, vel, hit);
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
        const wchar_t* struck = g_lastStruck ? patterns::object_class_name(g_lastStruck) : nullptr;
        if (g_pushes || g_walls || g_traceFails || g_widened || g_costN)
            BVR_LOG("[contact] 5 s: %u swings (last met %S), %u pushes, %u wall touches, %u failed traces, %u hands draws "
                    "given true depth; game thread %.0f us a frame (max %.0f), %.1f traces a frame",
                    g_swings, struck ? struck : L"nothing", g_pushes, g_walls, g_traceFails, g_widened,
                    g_costN ? g_costS * 1e6 / g_costN : 0.0, g_costMaxS * 1e6, g_costN ? double(g_traces) / g_costN : 0.0);
        g_costS = g_costMaxS = 0.0;
        g_costN = g_traces = 0;
        g_pushes = g_walls = g_traceFails = g_swings = 0;
        g_lastStruck = nullptr;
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
    else if (strncmp(args, "solid on", 8) == 0) set_solid_hands(true);
    else if (strncmp(args, "solid off", 9) == 0) set_solid_hands(false);
    else if (strncmp(args, "gun box", 7) == 0) set_whole_gun(true);
    else if (strncmp(args, "gun line", 8) == 0) set_whole_gun(false);
    else if (strncmp(args, "tip ", 4) == 0) {
        g_tipTrimUu.store(static_cast<float>(atof(args + 4)));
        BVR_LOG("[contact] weapon tip %+.1f uu past the muzzle", g_tipTrimUu.load());
    } else if (strncmp(args, "head fade", 9) == 0) set_head_mode(0);
    else if (strncmp(args, "head stop", 9) == 0) set_head_mode(1);
    else if (strncmp(args, "head off", 8) == 0) set_head_mode(2);
    else BVR_LOG("[contact] usage: vrcontact probe | depth|push|solid on|off | head fade|stop|off | tip <uu> | gun box|line");
}

void set_depth(bool on) {
    if (g_depth.exchange(on) != on) BVR_LOG("[contact] hands behind walls %s", on ? "on" : "off");
}
void set_push(bool on) {
    if (g_push.exchange(on) != on) BVR_LOG("[contact] pushing props with the hands %s", on ? "on" : "off");
}
bool push_on() { return g_push.load(std::memory_order_relaxed); }
void set_solid_hands(bool on) {
    if (g_solidHands.exchange(on) != on) BVR_LOG("[contact] hands stop at walls %s", on ? "on" : "off");
}
bool solid_hands() { return g_solidHands.load(std::memory_order_relaxed); }
void set_whole_gun(bool on) {
    if (g_wholeGun.exchange(on) != on) BVR_LOG("[contact] the whole gun stops at walls %s", on ? "on" : "off");
}
bool whole_gun() { return g_wholeGun.load(std::memory_order_relaxed); }
void set_head_mode(int mode) {
    static const char* const kName[] = {"the view fades", "the head stops", "nothing happens"};
    mode = mode < 0 ? 0 : mode > 2 ? 2 : mode;
    if (g_headMode.exchange(mode) != mode) BVR_LOG("[contact] head in walls: %s", kName[mode]);
}
int head_mode() { return g_headMode.load(std::memory_order_relaxed); }
void set_tip_trim(float uu) { g_tipTrimUu.store(uu < -20.0f ? -20.0f : uu > 40.0f ? 40.0f : uu); }
float tip_trim() { return g_tipTrimUu.load(std::memory_order_relaxed); }
void set_push_strength(float s) { g_strength.store(s < 0.0f ? 0.0f : s > 4.0f ? 4.0f : s); }
float push_strength() { return g_strength.load(std::memory_order_relaxed); }

} // namespace bvr::b1r::hand_contact
