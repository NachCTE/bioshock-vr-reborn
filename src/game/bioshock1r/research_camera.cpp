#include "research_camera.h"
#include "aim.h"
#include "bones.h"
#include "hands.h"
#include "patterns.h"
#include "script_call.h"
#include "core/gfx/hud_capture.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"

#include <windows.h>
#include <MinHook.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace bvr::b1r::research_camera {
namespace {

template <class T>
bool rd(const void* p, T* out) {
    __try {
        memcpy(out, p, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T>
bool wr(void* p, const T& v) {
    __try {
        memcpy(p, &v, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<bool> g_enabled{true};
std::atomic<float> g_coneDeg{50.0f};
// Where the camera sits on the hand's aim pose. The body: cm along the aim pose (forward, right, up) and degrees
// turned against it; the screen: meters in the aim pose's XR axes (x right, y up, z back) and its side.
// The pickup mesh stands on its base (z 0..37 uu) with its lenses toward -Y (UModel bounds, 2026-12-15): half size,
// turned so the lenses point along the aim, lowered into the hand; the screen on its back.
float g_bodyCm[3] = {-2.0f, 0.0f, -8.0f};
float g_bodyDeg[3] = {0.0f, 90.0f, 0.0f};
float g_screenM[3] = {-0.015f, -0.015f, 0.075f};
float g_screenSizeM = 0.10f;
float g_meshScale = 0.5f;
wchar_t g_meshName[128] = L"";       // `vrcam mesh`: a mesh by name instead of the pickup's

// The camera this frame (game thread).
bool g_held = false;
FVector g_lensLoc{};
FRotator g_lensRot{};
void* g_pc = nullptr;
bool g_lensValid = false;

// The prop in the hand.
struct Prop {
    void* actor = nullptr;
    void* cls = nullptr;
    int32_t name = -1;
    void* level = nullptr;
    void* hands = nullptr;
} g_prop;
uint64_t g_nextPropTryMs = 0;
bool g_dofSkipped = false;

// CalculatePhoto (patterns.h kCalculatePhotoRva).
using CalculatePhotoFn = void(__fastcall*)(void* self, void* edx, void* player, void* score, void* subject);
CalculatePhotoFn g_original = nullptr;
std::atomic<bool> g_inPhoto{false};
std::atomic<uint32_t> g_photos{0};

void* class_of(void* obj) {
    void* c = nullptr;
    return obj && rd(static_cast<uint8_t*>(obj) + patterns::kUObjectClassOffset, &c) ? c : nullptr;
}
const wchar_t* name_of(void* obj) {
    int32_t idx = -1;
    return obj && rd(static_cast<uint8_t*>(obj) + patterns::kUObjectNameIndexOffset, &idx) ? patterns::fname_text(idx)
                                                                                             : nullptr;
}
void* level_of(void* a) {
    const int32_t off = a ? script::property_offset(a, L"Level") : -1;
    void* l = nullptr;
    return off >= 0 && rd(static_cast<uint8_t*>(a) + off, &l) ? l : nullptr;
}
void* ptr_prop(void* obj, const wchar_t* name) {
    const int32_t off = obj ? script::property_offset(obj, name) : -1;
    void* v = nullptr;
    return off >= 0 && rd(static_cast<uint8_t*>(obj) + off, &v) ? v : nullptr;
}

struct FStr {
    const wchar_t* data;
    int32_t num, max;
};
void* load_class(void* any, const wchar_t* path) {
    struct {
        FStr name;
        void* cls;
        uint32_t mayFail;
        void* ret;
        int32_t pad[4];
    } p{{path, static_cast<int32_t>(wcslen(path)) + 1, static_cast<int32_t>(wcslen(path)) + 1},
        class_of(class_of(any)), 1, nullptr, {}};
    return p.cls && script::call(any, "DynamicLoadObject", &p) ? p.ret : nullptr;
}

bool call_hud(void* pc, const char* fn) {
    const int32_t n = script::name_index(fn);
    if (!pc || n < 0) return false;
    struct {
        int32_t name[2];
        int32_t pad[4];
    } p{{n, 0}, {}};
    return script::call(pc, "CallHUDFunction", &p);
}

// The world pickup's mesh, WP_Camera.Pickup (Camera_Shader), a top-level package of its own while a map that holds it
// is loaded. The cooked game keeps it only in the maps that place a camera pickup (UModel, 2026-12-15: 2-Fisheries,
// 3-Arcadia, 6-Resi, 6-Slums); elsewhere there is no camera in the hand, only its screen. Loading it out of
// 2-Fisheries.bsm is refused by the engine (ENGINE_NOTES "The research camera in the hand").
constexpr wchar_t kMeshPath[] = L"WP_Camera.Pickup";

void* camera_mesh() { return script::find_object(g_meshName[0] ? g_meshName : kMeshPath); }

bool prop_alive(void* weapon) {
    if (!g_prop.actor || !weapon) return false;
    void* cls = nullptr;
    int32_t name = -1;
    if (!rd(static_cast<uint8_t*>(g_prop.actor) + patterns::kUObjectClassOffset, &cls) || cls != g_prop.cls ||
        !rd(static_cast<uint8_t*>(g_prop.actor) + patterns::kUObjectNameIndexOffset, &name) || name != g_prop.name)
        return false;
    return g_prop.level && level_of(g_prop.actor) == g_prop.level && level_of(weapon) == g_prop.level;
}

void prop_destroy() {
    if (!g_prop.actor) return;
    void* a = g_prop.actor;
    if (g_prop.hands) {
        struct {
            void* actor;
            uint32_t ret;
            int32_t pad[4];
        } dp{a, 0, {}};
        script::call(g_prop.hands, "DetachFromBone", &dp);
    }
    struct {
        float s;
        int32_t pad[3];
    } ds{0.001f, {}};
    script::call(a, "SetDrawScale", &ds);
    const int32_t lifeOff = script::property_offset(a, L"LifeSpan");
    if (lifeOff >= 0) wr(static_cast<uint8_t*>(a) + lifeOff, 0.1f);
    struct {
        uint32_t ret;
        int32_t pad[3];
    } d{};
    script::call(a, "Destroy", &d);
    BVR_LOG("[cam] the camera in the hand is put away (%p)", a);
    g_prop = Prop{};
}

// The hands' own scripted attachment (Hands.ApplyScriptedHandAttachment), taken off Hands.ScriptedAttachment so the
// hands never replace or destroy it: drawn with the hands, so it follows them under alternate frame warp.
bool prop_make(void* weapon, void* hands) {
    void* mesh = camera_mesh();
    if (!mesh) {
        static void* s_loggedLevel = nullptr; // once per level
        if (level_of(weapon) != s_loggedLevel) {
            s_loggedLevel = level_of(weapon);
            BVR_LOG("[cam] %S is not in this level: the screen without the camera", g_meshName[0] ? g_meshName : kMeshPath);
        }
        return false;
    }
    void* cls = load_class(weapon, L"ShockGame.PhysicalReactiveActor");
    const int32_t bone = script::name_index("Bip01_R_Hand");
    if (!cls || !hands) return false;
    struct {
        void* cls;
        int32_t bone[2];
        int32_t pad[5];
    } ap{cls, {bone < 0 ? 0 : bone, 0}, {}};
    if (!script::call(hands, "ApplyScriptedHandAttachment", &ap)) return false;
    const int32_t off = script::property_offset(hands, L"ScriptedAttachment");
    void* a = nullptr;
    if (off < 0 || !rd(static_cast<uint8_t*>(hands) + off, &a) || !a) return false;
    wr(static_cast<uint8_t*>(hands) + off, static_cast<void*>(nullptr));
    struct {
        uint8_t phys;
        uint8_t pad[15];
    } sp{0, {}};
    script::call(a, "SetPhysics", &sp);
    struct {
        uint32_t colActors, blockActors, blockPlayers;
        int32_t pad[3];
    } sc{0, 0, 0, {}};
    script::call(a, "SetCollision", &sc);
    struct {
        void* mesh;
        int32_t pad[3];
    } sm{mesh, {}};
    const bool meshOk = script::call(a, "SetStaticMesh", &sm);
    struct {
        float s;
        int32_t pad[3];
    } ds{g_meshScale, {}};
    script::call(a, "SetDrawScale", &ds);
    g_prop.actor = a;
    g_prop.cls = class_of(a);
    rd(static_cast<uint8_t*>(a) + patterns::kUObjectNameIndexOffset, &g_prop.name);
    g_prop.level = level_of(a);
    g_prop.hands = hands;
    BVR_LOG("[cam] the camera in the hand: %p, mesh %S %s", a, name_of(mesh) ? name_of(mesh) : L"?",
            meshOk ? "set" : "NOT set");
    if (!meshOk) {
        prop_destroy();
        return false;
    }
    return true;
}

// Placed at `loc`/`q` through its relative transform on the right wrist bone (the engine's attachment model).
void prop_place(const float loc[3], const float q[4]) {
    float rel[3], rq[4];
    if (!bones::attach_relative(g_prop.actor, patterns::kBoneRWrist, loc, q, rel, rq)) return;
    const FRotator rr = ue_quat_to_rot(rq);
    const int32_t r3[3] = {rr.pitch, rr.yaw, rr.roll};
    const int32_t lo = script::property_offset(g_prop.actor, L"RelativeLocation");
    const int32_t ro = script::property_offset(g_prop.actor, L"RelativeRotation");
    if (lo >= 0) wr(static_cast<uint8_t*>(g_prop.actor) + lo, rel);
    if (ro >= 0) wr(static_cast<uint8_t*>(g_prop.actor) + ro, r3);
    const int32_t lifeOff = script::property_offset(g_prop.actor, L"LifeSpan");
    // Held, it lives one more second each frame: one a saved game brought back, or one left behind, goes on its own.
    if (lifeOff >= 0) wr(static_cast<uint8_t*>(g_prop.actor) + lifeOff, 1.0f);
}

void screen_off() {
    bvr::vr::set_hand_screen(bvr::vr::HandScreen{});
}

void set_dof_skip(bool skip) {
    if (skip == g_dofSkipped) return;
    g_dofSkipped = skip;
    bvr::hud::set_depth_of_field(skip ? bvr::hud::DepthOfField::Skip : bvr::hud::DepthOfField::Panel);
}

void put_away() {
    prop_destroy();
    screen_off();
    set_dof_skip(false);
    g_lensValid = false;
}

void __fastcall detour(void* self, void* edx, void* player, void* score, void* subject) {
    float* fov = g_pc && g_lensValid ? reinterpret_cast<float*>(static_cast<uint8_t*>(g_pc) + patterns::kPcWorldFovOffset)
                                     : nullptr;
    float saved = 0.0f;
    const bool ours = fov && g_enabled.load(std::memory_order_relaxed) && g_held && rd(fov, &saved);
    if (ours) {
        wr(fov, g_coneDeg.load(std::memory_order_relaxed));
        g_inPhoto.store(true, std::memory_order_relaxed);
    }
    g_original(self, edx, player, score, subject);
    if (ours) {
        g_inPhoto.store(false, std::memory_order_relaxed);
        wr(fov, saved);
        // The game asks every frame (the subject it tracks on the HUD), and once more for the photo itself. What it
        // found is logged when it changes: FPhotoScore is seven ints (Centering, Size, Pose, DeadPenalty,
        // RepeatPenalty, NumSubjects, TotalScore) then the EPhotoRejectReason byte at +0x1C (ShockPlayer.uc).
        int32_t sc[7] = {};
        uint8_t reject = 0xFF;
        void* subj = nullptr;
        if (score && rd(score, &sc) && rd(static_cast<uint8_t*>(score) + 0x1C, &reject) && subject) rd(subject, &subj);
        static uint8_t s_reject = 0xFE;
        static void* s_subj = nullptr;
        if (reject != s_reject || subj != s_subj) {
            s_reject = reject;
            s_subj = subj;
            static const char* const kWhy[] = {"a subject", "off screen", "hacked", "no subject", "low score", "done"};
            BVR_LOG("[cam] in the cone: %s (%S), centering %d, size %d, subjects %d, score %d",
                    reject < 6 ? kWhy[reject] : "?", subj && patterns::object_class_name(subj)
                                                         ? patterns::object_class_name(subj) : L"-",
                    sc[0], sc[1], sc[5], sc[6]);
        }
        const uint32_t n = g_photos.fetch_add(1, std::memory_order_relaxed) + 1;
        if (n == 1)
            BVR_LOG("[cam] the photo's view is the camera in the hand (call %u): at %.0f %.0f %.0f, turned %d %d, a %.0f deg cone", n,
                g_lensLoc.x, g_lensLoc.y, g_lensLoc.z, g_lensRot.pitch, g_lensRot.yaw,
                g_coneDeg.load(std::memory_order_relaxed));
    }
}

void probe() {
    void* h = nullptr;
    hands::current_holdable(&h);
    BVR_LOG("[cam] probe: holdable %p (%S), hands %p, held %d, prop %p", h,
            h && patterns::object_class_name(h) ? patterns::object_class_name(h) : L"-", hands::hands_actor(),
            g_held, g_prop.actor);
    if (h) {
        void* sm = ptr_prop(h, L"StaticMesh");
        void* m = ptr_prop(h, L"Mesh");
        uint8_t dt = 0xFF;
        const int32_t dto = script::property_offset(h, L"DrawType");
        if (dto >= 0) rd(static_cast<uint8_t*>(h) + dto, &dt);
        bool hidden = false;
        script::get_bool(h, L"bHidden", &hidden);
        BVR_LOG("[cam] probe: the camera actor: DrawType %u, StaticMesh %S, Mesh %S, bHidden %d", dt,
                sm && name_of(sm) ? name_of(sm) : L"none", m && name_of(m) ? name_of(m) : L"none", hidden);
    }
    void* mesh = camera_mesh();
    BVR_LOG("[cam] probe: the camera mesh %p (%S)", mesh, mesh && name_of(mesh) ? name_of(mesh) : L"-");
}

} // namespace

void init(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* target = const_cast<uint8_t*>(image.base) + patterns::kCalculatePhotoRva;
    if (!bvr::pattern_scan::is_memory_valid(target, sizeof patterns::kCalculatePhotoHead) ||
        memcmp(target, patterns::kCalculatePhotoHead, sizeof patterns::kCalculatePhotoHead) != 0) {
        BVR_LOG("[cam] CalculatePhoto (RVA 0x%X) does not match - the photo stays the head's view",
                patterns::kCalculatePhotoRva);
        return;
    }
    if (MH_CreateHook(target, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original)) != MH_OK ||
        MH_EnableHook(target) != MH_OK) {
        BVR_LOG("[cam] CalculatePhoto hook failed - the photo stays the head's view");
        return;
    }
    BVR_LOG("[cam] CalculatePhoto hooked (RVA 0x%X)", patterns::kCalculatePhotoRva);
}

void on_calcview(const FrameContext& ctx) {
    g_pc = ctx.pc;
    void* h = nullptr;
    const wchar_t* cls = hands::current_holdable(&h) && h ? patterns::object_class_name(h) : nullptr;
    g_held = cls && !_wcsicmp(cls, L"ResearchCamera") && aim::gameplay_view() && ctx.vrDriving;
    if (!g_held || !g_enabled.load(std::memory_order_relaxed)) {
        if (g_prop.actor || g_lensValid || g_dofSkipped) put_away();
        return;
    }
    const int hand = bvr::input::left_handed() ? 0 : 1;
    bvr::vr::HeadPose hp{};
    if (!bvr::vr::get_hand_pose(hand, true, hp)) {
        screen_off();
        g_lensValid = false;
        return;
    }
    const float pos[3] = {hp.px, hp.py, hp.pz}, quat[4] = {hp.qx, hp.qy, hp.qz, hp.qw};
    const GamePose gp = xr_pose_to_game(ctx, pos, quat);
    const bool first = !g_lensValid;
    g_lensLoc = gp.loc;
    g_lensRot = gp.rot;
    g_lensValid = true;
    if (first) {
        // Already up when the camera came out (or the mode was turned on with it in hand): the lens goes now.
        call_hud(ctx.pc, "HideCameraOverlay");
        BVR_LOG("[cam] the research camera is in the %s hand", hand ? "right" : "left");
    }
    set_dof_skip(true);

    // The prop: made once per hold (retried at most every 2 s), placed every frame.
    void* hands = hands::hands_actor();
    if (g_prop.actor && !prop_alive(h)) g_prop = Prop{};
    const uint64_t now = GetTickCount64();
    if (!g_prop.actor && hands && now >= g_nextPropTryMs) {
        g_nextPropTryMs = now + 5000;
        prop_make(h, hands);
    }
    if (g_prop.actor) {
        const float k = ctx.worldScale / 100.0f; // UU per cm
        float f[3], r[3], u[3];
        ue_rot_basis(gp.rot, f, r, u);
        float loc[3];
        for (int i = 0; i < 3; ++i)
            loc[i] = (&gp.loc.x)[i] + (f[i] * g_bodyCm[0] + r[i] * g_bodyCm[1] + u[i] * g_bodyCm[2]) * k;
        constexpr float kDegToUnits = 65536.0f / 360.0f;
        float q[4], t[4], out[4];
        ue_rot_to_quat(gp.rot, q);
        ue_rot_to_quat(FRotator{static_cast<int32_t>(g_bodyDeg[0] * kDegToUnits),
                                static_cast<int32_t>(g_bodyDeg[1] * kDegToUnits),
                                static_cast<int32_t>(g_bodyDeg[2] * kDegToUnits)},
                       t);
        quat_mul(q, t, out);
        prop_place(loc, out);
    }

    bvr::vr::HandScreen s;
    s.on = true;
    s.hand = hand;
    memcpy(s.offset, g_screenM, sizeof s.offset);
    s.sizeM = g_screenSizeM;
    s.halfFovDeg = g_coneDeg.load(std::memory_order_relaxed) * 0.5f;
    bvr::vr::set_hand_screen(s);
}

bool photo_view(FVector* loc, FRotator* rot) {
    if (!g_inPhoto.load(std::memory_order_relaxed) || !g_lensValid) return false;
    if (loc) *loc = g_lensLoc;
    if (rot) *rot = g_lensRot;
    return true;
}

bool drop_hud_call(const char* method) {
    return g_held && g_enabled.load(std::memory_order_relaxed) && method && !strcmp(method, "ShowCameraOverlay");
}

void set_enabled(bool on) {
    if (g_enabled.exchange(on) == on) return;
    BVR_LOG("[cam] the camera in the hand %s", on ? "ON" : "OFF (the game's lens over the view)");
    // Off with the camera in hand: on_calcview puts it away, and the game's lens comes back.
    if (!on && g_held && g_pc) call_hud(g_pc, "ShowCameraOverlay");
}
bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void set_cone_deg(float fullAngle) { g_coneDeg.store(fullAngle < 10.0f ? 10.0f : fullAngle > 90.0f ? 90.0f : fullAngle); }
float cone_deg() { return g_coneDeg.load(std::memory_order_relaxed); }

void handle_command(const char* args) {
    float a = 0, b = 0, c = 0;
    if (!strncmp(args, "on", 2)) set_enabled(true);
    else if (!strncmp(args, "off", 3)) set_enabled(false);
    else if (!strncmp(args, "probe", 5)) probe();
    else if (sscanf_s(args, "body %f %f %f", &a, &b, &c) == 3) { g_bodyCm[0] = a; g_bodyCm[1] = b; g_bodyCm[2] = c; }
    else if (sscanf_s(args, "turn %f %f %f", &a, &b, &c) == 3) { g_bodyDeg[0] = a; g_bodyDeg[1] = b; g_bodyDeg[2] = c; }
    else if (sscanf_s(args, "screen %f %f %f", &a, &b, &c) == 3) { g_screenM[0] = a; g_screenM[1] = b; g_screenM[2] = c; }
    else if (sscanf_s(args, "size %f", &a) == 1) g_screenSizeM = a;
    else if (sscanf_s(args, "scale %f", &a) == 1) {
        g_meshScale = a;
        if (g_prop.actor) prop_destroy(); // remade at the new size
    }
    else if (sscanf_s(args, "fov %f", &a) == 1) set_cone_deg(a);
    else if (!strncmp(args, "mesh ", 5)) {
        swprintf_s(g_meshName, L"%S", args + 5);
        for (size_t i = wcslen(g_meshName); i && g_meshName[i - 1] <= L' '; --i) g_meshName[i - 1] = 0;
        if (g_prop.actor) prop_destroy();
    } else if (strncmp(args, "status", 6) != 0) {
        BVR_LOG("[cam] usage: vrcam on|off|status|probe|body f r u|turn p y r|screen x y z|size m|scale k|fov deg|mesh name");
        return;
    }
    BVR_LOG("[cam] %s, held %d, prop %p, body %.1f %.1f %.1f cm turned %.0f %.0f %.0f, screen %.3f %.3f %.3f m "
            "%.3f m, cone %.0f deg, views %u",
            g_enabled.load() ? "on" : "off", g_held, g_prop.actor, g_bodyCm[0], g_bodyCm[1], g_bodyCm[2], g_bodyDeg[0],
            g_bodyDeg[1], g_bodyDeg[2], g_screenM[0], g_screenM[1], g_screenM[2], g_screenSizeM, g_coneDeg.load(),
            g_photos.load());
}

} // namespace bvr::b1r::research_camera
