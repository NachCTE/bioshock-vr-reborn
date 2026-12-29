#include "research_camera.h"
#include "aim.h"
#include "camera_lens.h"
#include "camera_render.h"
#include "hud_elements.h"
#include "palette.h"
#include "hands.h"
#include "patterns.h"
#include "script_call.h"
#include "temporal.h"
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
// Without the camera's model there is nothing to aim with: the game's lens and the head's view then, as when off.
bool active() { return g_enabled.load(std::memory_order_relaxed) && !camera_render::failed(); }
std::atomic<float> g_coneDeg{50.0f};
// Where the camera sits in the hand: the body in R_grip's frame (uu, then degrees about its x, y, z), drawn by
// camera_render; the screen in the hand's aim pose (meters, XR axes: x right, y up, z back) and its side.
// The mesh is centred on its bounds (34 x 28.5 x 37.5 uu: X across, its lens along Y, Z up). The body's turn was
// tuned by the user in the headset (F10 > Hands > Research camera, 2026-12-16): held up like a real camera. Its place
// goes with the size: the palm on the body's side, the index finger over the shutter's corner.
float g_bodyUu[3] = {3.8f, -9.1f, 0.0f};
float g_bodyDeg[3] = {82.0f, 0.0f, 90.0f};
// The screen and the photo's cone turned against the aim pose (degrees about its x, y, z: pitch, yaw, roll), since a
// camera held up does not point where a gun would. Yaw and roll mirror in the left hand.
float g_aimDeg[3] = {-86.0f, 111.0f, -108.0f}; // the user's headset tuning, 2026-12-16
// The screen on the camera's back, drawn by camera_render in the model's units (before its size): across, up, out
// from the back face, and its side. Off: no screen, and the game's own shutter on the HUD.
std::atomic<bool> g_screenOn{true};
std::atomic<bool> g_screenSquare{false}; // the screen round (the default) or square
float g_screenAt[3] = {0.0f, 2.0f, 0.3f};
float g_screenSide = 22.0f;
// The shutter on the screen: the game's HUD shutter call is dropped, the screen flashes, and the photo the HUD
// movie would have asked for when its shutter closed (TakePhoto, about 120 ms in) is asked for here.
std::atomic<uint64_t> g_shutterMs{0};
std::atomic<bool> g_takePending{false};
constexpr uint64_t kShutterCloseMs = 120, kFlashMs = 300;
float g_meshScale = 0.55f;

// The camera this frame (game thread).
CameraLens g_lens;
bool g_ownLensCall = false;
bool g_held = false;
FVector g_lensLoc{};
FRotator g_lensRot{};
void* g_pc = nullptr;
bool g_lensValid = false;

bool g_dofSkipped = false;

// CalculatePhoto (patterns.h kCalculatePhotoRva).
using CalculatePhotoFn = void(__fastcall*)(void* self, void* edx, void* player, void* score, void* subject);
CalculatePhotoFn g_original = nullptr;
std::atomic<bool> g_inPhoto{false};
std::atomic<uint32_t> g_photos{0};

bool call_hud(void* pc, const char* fn) {
    const int32_t n = script::name_index(fn);
    if (!pc || n < 0) return false;
    struct {
        int32_t name[2];
        int32_t pad[4];
    } p{{n, 0}, {}};
    return script::call(pc, "CallHUDFunction", &p);
}

void screen_off() {
    bvr::vr::set_hand_screen(bvr::vr::HandScreen{});
}

void set_dof_skip(bool skip) {
    if (skip == g_dofSkipped) return;
    g_dofSkipped = skip;
    bvr::hud::set_depth_of_field(skip ? bvr::hud::DepthOfField::Skip : bvr::hud::DepthOfField::View);
}

void quat_mul(const float a[4], const float b[4], float out[4]) { // a then b in a's frame
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}
// g_aimDeg as a quaternion in the aim pose's axes: yaw (y), then pitch (x), then roll (z).
void aim_turn(bool left, float out[4]) {
    const float s = left ? -1.0f : 1.0f, k = 3.14159265f / 360.0f;
    const float p = g_aimDeg[0] * k, y = s * g_aimDeg[1] * k, r = s * g_aimDeg[2] * k;
    const float qy[4] = {0, sinf(y), 0, cosf(y)}, qx[4] = {sinf(p), 0, 0, cosf(p)}, qz[4] = {0, 0, sinf(r), cosf(r)};
    float t[4];
    quat_mul(qy, qx, t);
    quat_mul(t, qz, out);
}

// The near plane while the camera is in the hand: at the game's 10 cm it cuts the camera away just as the eye comes to
// its screen.
constexpr float kNearInHandUu = 3.0f;
float* g_nearClip = nullptr; // the game's, null when it is not where this build has it
void near_plane(bool inHand) {
    const float want = inHand ? kNearInHandUu : patterns::kNearClipUu;
    if (!g_nearClip || *g_nearClip == want) return;
    *g_nearClip = want;
    temporal::set_near_plane(want);
}

void put_away() {
    camera_render::set_camera({});
    screen_off();
    set_dof_skip(false);
    g_lensValid = false;
}

void __fastcall detour(void* self, void* edx, void* player, void* score, void* subject) {
    float* fov = g_pc && g_lensValid ? reinterpret_cast<float*>(static_cast<uint8_t*>(g_pc) + patterns::kPcWorldFovOffset)
                                     : nullptr;
    float saved = 0.0f;
    const bool ours = fov && active() && g_held && rd(fov, &saved);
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

} // namespace

void init(const bvr::pattern_scan::ProcessImage& image) {
    float* nearClip = reinterpret_cast<float*>(const_cast<uint8_t*>(image.base) + patterns::kNearClipRva);
    if (bvr::pattern_scan::is_memory_valid(nearClip, sizeof(float)) && *nearClip == patterns::kNearClipUu) g_nearClip = nearClip;
    else BVR_LOG("[cam] no near plane at RVA 0x%X - the camera is cut away 10 cm from the eye", patterns::kNearClipRva);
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
    near_plane(g_held && active());
    if (const char* fn = g_lens.settle(g_held && active(), g_held)) {
        g_ownLensCall = true;
        call_hud(ctx.pc, fn);
        g_ownLensCall = false;
    }
    if (!g_held || !active()) {
        if (g_lensValid || g_dofSkipped) put_away();
        return;
    }
    // The pose slots are roles (1 the weapon hand, whichever controller holds it); the drawn hand is physical.
    const int hand = 1;
    const bool left = bvr::input::left_handed();
    bvr::vr::HeadPose hp{};
    if (!bvr::vr::get_hand_pose(hand, true, hp)) {
        screen_off();
        g_lensValid = false;
        return;
    }
    float turn[4];
    aim_turn(left, turn);
    const float pos[3] = {hp.px, hp.py, hp.pz}, raw[4] = {hp.qx, hp.qy, hp.qz, hp.qw};
    float quat[4];
    quat_mul(raw, turn, quat);
    const GamePose gp = xr_pose_to_game(ctx, pos, quat);
    const bool first = !g_lensValid;
    g_lensLoc = gp.loc;
    g_lensRot = gp.rot;
    g_lensValid = true;
    if (first) BVR_LOG("[cam] the research camera is in the %s hand", left ? "left" : "right");
    set_dof_skip(true);
    const uint64_t now = GetTickCount64(), shot = g_shutterMs.load(std::memory_order_relaxed);
    if (g_takePending.load(std::memory_order_relaxed) && now - shot >= kShutterCloseMs) {
        g_takePending.store(false, std::memory_order_relaxed);
        uint8_t none[16] = {};
        const bool ok = script::call(ctx.pc, "TakePhoto", none);
        BVR_LOG("[cam] the shutter closed on the screen: TakePhoto %s", ok ? "asked" : "NOT FOUND");
    }

    camera_render::Camera cam;
    cam.on = true;
    cam.left = left;
    memcpy(cam.offsetUu, g_bodyUu, sizeof cam.offsetUu);
    memcpy(cam.turnDeg, g_bodyDeg, sizeof cam.turnDeg);
    cam.scale = g_meshScale;
    const float head[3] = {ctx.camX, ctx.camY, ctx.camZ};
    cam.eyeValid = palette::world_to_hands(head, cam.eye);
    cam.eye2Valid = palette::world_to_second_hands(head, cam.eye2);
    palette::hold_camera_grip();
    cam.screenOn = g_screenOn.load(std::memory_order_relaxed);
    cam.screenSquare = g_screenSquare.load(std::memory_order_relaxed);
    memcpy(cam.screenAt, g_screenAt, sizeof cam.screenAt);
    cam.screenHalf = g_screenSide * 0.5f;
    cam.tanHalfCone = tanf(g_coneDeg.load(std::memory_order_relaxed) * 0.5f * 3.14159265f / 180.0f);
    cam.flash = shot && now - shot < kFlashMs ? 1.0f - static_cast<float>(now - shot) / kFlashMs : 0.0f;
    camera_render::set_camera(cam);
}

bool photo_view(FVector* loc, FRotator* rot) {
    if (!g_inPhoto.load(std::memory_order_relaxed) || !g_lensValid) return false;
    if (loc) *loc = g_lensLoc;
    if (rot) *rot = g_lensRot;
    return true;
}

bool drop_hud_call(const char* method) {
    if (!method || g_ownLensCall) return false;
    // The grading card is drawn into the HUD movie from DisplayPhotoInfo until ShowAll puts the HUD back (the HUD
    // movie's calls, 2026-12-16): in the world while it is up.
    if (!strcmp(method, "DisplayPhotoInfo")) hud_elements::set_photo_card(true);
    else if (!strcmp(method, "ShowAll") || !strcmp(method, "InitializeMovie")) hud_elements::set_photo_card(false);
    const bool hand = g_held && active();
    if (g_lens.on_call(method, hand)) return true;
    if (strcmp(method, "ActivateShutter") != 0) return false;
    camera_render::take_photo(hand);
    if (hand && g_screenOn.load(std::memory_order_relaxed)) {
        g_shutterMs.store(GetTickCount64(), std::memory_order_relaxed);
        g_takePending.store(true, std::memory_order_relaxed);
        return true;
    }
    return false;
}

void set_enabled(bool on) {
    if (g_enabled.exchange(on) == on) return;
    // Off with the camera in hand: on_calcview puts it away, and the game's lens comes back.
    BVR_LOG("[cam] the camera in the hand %s", on ? "ON" : "OFF (the game's lens over the view)");
}
bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
bool in_hand() { return g_held; }
float size() { return g_meshScale; }
void set_cone_deg(float fullAngle) { g_coneDeg.store(fullAngle < 10.0f ? 10.0f : fullAngle > 90.0f ? 90.0f : fullAngle); }
float cone_deg() { return g_coneDeg.load(std::memory_order_relaxed); }

float tuning(int i) {
    if (i >= 0 && i < 3) return g_bodyUu[i];
    if (i >= 3 && i < 6) return g_bodyDeg[i - 3];
    if (i == 6) return g_meshScale;
    if (i >= 7 && i < 10) return g_screenAt[i - 7];
    if (i == 10) return g_screenSide;
    if (i == 14) return g_screenOn.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    if (i == 16) return g_screenSquare.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    if (i >= 11 && i < 14) return g_aimDeg[i - 11];
    return 0.0f;
}
void set_tuning(int i, float v) { // ponytail: plain floats across threads, as the vrcam command already writes them
    if (i >= 0 && i < 3) g_bodyUu[i] = v;
    else if (i >= 3 && i < 6) g_bodyDeg[i - 3] = v;
    else if (i == 6) g_meshScale = v;
    else if (i >= 7 && i < 10) g_screenAt[i - 7] = v;
    else if (i == 10) g_screenSide = v;
    else if (i == 14) g_screenOn.store(v != 0.0f, std::memory_order_relaxed);
    else if (i == 16) g_screenSquare.store(v != 0.0f, std::memory_order_relaxed);
    else if (i >= 11 && i < 14) g_aimDeg[i - 11] = v;
}

void handle_command(const char* args) {
    float a = 0, b = 0, c = 0;
    if (!strncmp(args, "on", 2)) set_enabled(true);
    else if (!strncmp(args, "off", 3)) set_enabled(false);
    else if (sscanf_s(args, "body %f %f %f", &a, &b, &c) == 3) { g_bodyUu[0] = a; g_bodyUu[1] = b; g_bodyUu[2] = c; }
    else if (sscanf_s(args, "turn %f %f %f", &a, &b, &c) == 3) { g_bodyDeg[0] = a; g_bodyDeg[1] = b; g_bodyDeg[2] = c; }
    else if (sscanf_s(args, "screen %f %f %f", &a, &b, &c) == 3) { g_screenAt[0] = a; g_screenAt[1] = b; g_screenAt[2] = c; }
    else if (sscanf_s(args, "size %f", &a) == 1) g_screenSide = a;
    else if (!strncmp(args, "noscreen", 8)) g_screenOn.store(false);
    else if (!strncmp(args, "withscreen", 10)) g_screenOn.store(true);
    else if (sscanf_s(args, "scale %f", &a) == 1) g_meshScale = a;
    else if (sscanf_s(args, "aim %f %f %f", &a, &b, &c) == 3) { g_aimDeg[0] = a; g_aimDeg[1] = b; g_aimDeg[2] = c; }
    else if (sscanf_s(args, "fov %f", &a) == 1) set_cone_deg(a);
    else if (strncmp(args, "status", 6) != 0) {
        BVR_LOG("[cam] usage: vrcam on|off|status|body x y z|turn x y z|screen x y z|size s|noscreen|withscreen|scale k|fov deg|aim p y r");
        return;
    }
    BVR_LOG("[cam] %s, held %d, body %.1f %.1f %.1f uu turned %.0f %.0f %.0f x%.2f, screen %s at %.1f %.1f %.1f "
            "side %.1f, aim %.0f %.0f %.0f, cone %.0f deg, views %u",
            g_enabled.load() ? "on" : "off", g_held, g_bodyUu[0], g_bodyUu[1], g_bodyUu[2], g_bodyDeg[0],
            g_bodyDeg[1], g_bodyDeg[2], g_meshScale, g_screenOn.load() ? "on" : "off", g_screenAt[0], g_screenAt[1],
            g_screenAt[2], g_screenSide, g_aimDeg[0], g_aimDeg[1], g_aimDeg[2], g_coneDeg.load(), g_photos.load());
}

} // namespace bvr::b1r::research_camera
