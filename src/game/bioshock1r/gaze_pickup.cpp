#include "game/bioshock1r/gaze_pickup.h"

#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/frame_context.h"
#include "game/bioshock1r/gaze_focus.h"
#include "game/bioshock1r/hand_contact.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <atomic>
#include <cstring>

namespace bvr::b1r::gaze_pickup {
namespace {

constexpr float kReachUu = 256.0f; // as far as the game's own line goes
constexpr uint64_t kReportMs = 10000;
// The game's own help reaches 0.4 (ActionTargetRadius), about 20 degrees around the middle of the view: right for a head,
// but the eyes rest on what they mean, and would get a thing well beside it. About 8 degrees.
constexpr float kEyesTargetRadius = 0.15f;

std::atomic<bool> g_on{false};
const void* g_returnsTo = nullptr; // where the game's call comes back to; null = this build has no such call
gaze_focus::State g_state;         // game thread, as everything below
uint64_t g_lastMs = 0;
bool g_eyesChose = false; // the last look went along the eyes, that way
float g_eyesDir[3] = {};

const void* g_targetsReturnsTo = nullptr; // the same for the game's choice of targets; null = the line alone decides
bool g_eyesTargets = false;               // the ActionTarget standing now was chosen along the eyes
struct {
    bool on = false;
    void* viewActor = nullptr;
    FVector loc{};
    FRotator rot{};
} g_ask; // while our own call to UpdateTargets runs

// What the log says about the eyes, every ten seconds of play.
struct Report {
    uint64_t sinceMs = 0;
    int looks = 0, tracked = 0, held = 0, things = 0;
    int offs = 0;
    float offSum = 0.0f, offMax = 0.0f;
} g_report;

bool set_at(const void* obj, const wchar_t* field) {
    const int32_t off = script::property_offset(const_cast<void*>(obj), field);
    if (off < 0) return false;
    __try {
        return *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(obj) + off) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool run_update_targets(void* input) {
    using Exec = void(__thiscall*)(void* self, void* frame, void* result);
    const auto exec = reinterpret_cast<Exec>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) +
                                             patterns::kUpdateTargetsExecRva);
    uint32_t frame[16] = {}; // only its Code is touched, and only counted up
    __try {
        exec(input, frame, nullptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's ActionTarget as this view has it. AimTarget (the bullets' help, the enemy's health bar) stays the head's.
bool choose_action_target(const FrameContext& fc, const FVector& loc, const FRotator& rot) {
    if (!g_targetsReturnsTo) return false;
    const int32_t inputAt = script::property_offset(fc.pc, L"PlayerInput");
    if (inputAt < 0) return false;
    uint8_t* const pc = static_cast<uint8_t*>(fc.pc);
    uint8_t* input = nullptr;
    const void* kind = nullptr; // its vtable: an input object of another class has no room for what is written below
    uint32_t targets[7] = {}, last[2] = {};
    __try {
        input = *reinterpret_cast<uint8_t**>(pc + inputAt);
        if (!input) return false;
        kind = *reinterpret_cast<void**>(input);
        memcpy(targets, pc + patterns::kControllerAimTargetOffset, sizeof(targets));
        memcpy(last, input + patterns::kInputLastTargetsOffset, sizeof(last));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    static bool s_checked = false;
    static const void* s_kind = nullptr;
    static int32_t s_radiusAt = -1;
    if (!s_checked) {
        s_checked = true;
        s_radiusAt = script::property_offset(input, L"ActionTargetRadius");
        const bool ok = s_radiusAt >= 0 &&
                        script::property_offset(pc, L"AimTarget") == patterns::kControllerAimTargetOffset &&
                        script::property_offset(pc, L"ActionTarget") == patterns::kControllerActionTargetOffset;
        if (!ok) g_targetsReturnsTo = nullptr;
        BVR_LOG("[gaze] the game's help with aiming at things follows the eyes: %s", ok ? "yes" : "NO, not as expected");
        if (!ok) return false;
        s_kind = kind;
    }
    if (kind != s_kind) return false;
    g_ask.viewActor = fc.viewActor;
    g_ask.loc = loc;
    g_ask.rot = rot;
    float radius = 0.0f;
    __try {
        radius = *reinterpret_cast<float*>(input + s_radiusAt);
        *reinterpret_cast<float*>(input + s_radiusAt) = kEyesTargetRadius;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    g_ask.on = true;
    const bool ran = run_update_targets(input);
    g_ask.on = false;
    __try {
        *reinterpret_cast<float*>(input + s_radiusAt) = radius;
        targets[1] = *reinterpret_cast<uint32_t*>(pc + patterns::kControllerActionTargetOffset);
        memcpy(pc + patterns::kControllerAimTargetOffset, targets, sizeof(targets));
        memcpy(input + patterns::kInputLastTargetsOffset, last, sizeof(last));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!ran) {
        g_targetsReturnsTo = nullptr;
        BVR_LOG("[gaze] the game's choice of targets failed, not asked again");
    }
    return true;
}

// The head chooses again. The game picks its targets only while the look stick moves, so the eyes' last one would stand
// and win over the head's line: it goes.
void back_to_head(void* pc) {
    if (!g_eyesTargets || !pc) return;
    g_eyesTargets = false;
    __try {
        *reinterpret_cast<void**>(static_cast<uint8_t*>(pc) + patterns::kControllerActionTargetOffset) = nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void report(uint64_t now, const gaze_focus::Output& out, bool tracked) {
    Report& r = g_report;
    if (!r.sinceMs) r.sinceMs = now;
    ++r.looks;
    r.tracked += tracked;
    r.held += out.source == gaze_focus::Source::Held;
    if (out.offDeg >= 0.0f) {
        ++r.offs;
        r.offSum += out.offDeg;
        if (out.offDeg > r.offMax) r.offMax = out.offDeg;
    }
    if (now - r.sinceMs < kReportMs) return;
    BVR_LOG("[gaze] %d looks for something to use: eyes tracked in %d, %d thing(s) found by eye, kept for %d looks with "
            "the eyes %.1f deg from the spot on average (%.1f at most)",
            r.looks, r.tracked, r.things, r.held, r.offs ? r.offSum / static_cast<float>(r.offs) : 0.0f, r.offMax);
    r = Report{};
}

} // namespace

void set_enabled(bool on) {
    if (g_on.exchange(on) != on) BVR_LOG("[gaze] look at things to use them: %s", on ? "on" : "off");
    bvr::vr::set_gaze_wanted(on);
}
bool enabled() { return g_on.load(std::memory_order_relaxed); }

void init(const void* eventPlayerCalcView) {
    if (!patterns::rva_trusted()) return;
    const uint8_t* const base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto asks_for_view = [&](uint32_t returnRva) -> const void* {
        const uint8_t* back = base + returnRva;
        int32_t rel = 0;
        memcpy(&rel, back - 4, sizeof(rel));
        return back[-5] == 0xE8 && back + rel == eventPlayerCalcView ? back : nullptr;
    };
    g_returnsTo = asks_for_view(patterns::kUpdateFocusViewReturnRva);
    g_targetsReturnsTo = asks_for_view(patterns::kUpdateTargetsViewReturnRva);
    BVR_LOG("[gaze] the game's look for something to use: %s", g_returnsTo ? "found" : "NOT where this build should have it, off");
    BVR_LOG("[gaze] the game's choice of targets: %s", g_targetsReturnsTo ? "found" : "NOT where this build should have it");
}

bool answer_targets_view(const void* returnAddress, void** viewActor, FVector* loc, FRotator* rot) {
    if (!g_ask.on || returnAddress != g_targetsReturnsTo) return false;
    if (viewActor) *viewActor = g_ask.viewActor;
    if (loc) *loc = g_ask.loc;
    if (rot) *rot = g_ask.rot;
    return true;
}

bool eyes_chose(float dir[3]) {
    if (g_eyesChose) memcpy(dir, g_eyesDir, sizeof g_eyesDir);
    return g_eyesChose;
}

void answer_focus_view(const void* returnAddress, const FrameContext& fc, bool gameplay, FVector* loc, FRotator* rot) {
    if (!g_returnsTo || returnAddress != g_returnsTo) return;
    g_eyesChose = false;
    if (!enabled() || !gameplay || !fc.pc || !fc.viewActor || !script::ready() ||
        !script::properties_ready(fc.viewActor)) {
        back_to_head(fc.pc);
        return;
    }

    const uint64_t now = GetTickCount64();
    if (now - g_lastMs > 1000) g_state = {}; // a menu, a load, the option just turned on: nothing is held over
    g_lastMs = now;

    gaze_focus::Input in;
    in.nowMs = now;
    in.eye[0] = fc.camX;
    in.eye[1] = fc.camY;
    in.eye[2] = fc.camZ;
    bvr::vr::HeadPose eyes{};
    in.gazeValid = bvr::vr::get_gaze_pose(eyes);
    if (in.gazeValid) {
        const float p[3] = {eyes.px, eyes.py, eyes.pz}, q[4] = {eyes.qx, eyes.qy, eyes.qz, eyes.qw};
        ue_rot_to_dir(xr_pose_to_game(fc, p, q).rot, in.gaze);
    }
    // The game clears these only after it has asked for the view, so they still tell what the last line found.
    in.found = set_at(fc.pc, L"CurrentUseFocus") || set_at(fc.pc, L"CurrentHackFocus");

    const bool wasHolding = g_state.holding;
    const gaze_focus::Output out = gaze_focus::step(g_state, in, [&](const float* start, const float* dir) {
        return hand_contact::ray_hit_uu(fc.viewActor, start, dir, kReachUu);
    });
    if (g_state.holding && !wasHolding) ++g_report.things;
    static bool s_told = false;
    if (!s_told && g_state.holding) {
        s_told = true;
        BVR_LOG("[gaze] first thing chosen by eye, %.0f units away",
                sqrtf((g_state.spot[0] - in.eye[0]) * (g_state.spot[0] - in.eye[0]) +
                      (g_state.spot[1] - in.eye[1]) * (g_state.spot[1] - in.eye[1]) +
                      (g_state.spot[2] - in.eye[2]) * (g_state.spot[2] - in.eye[2])));
    }
    report(now, out, in.gazeValid);
    if (out.source == gaze_focus::Source::Head) {
        back_to_head(fc.pc);
        return;
    }
    *loc = FVector{in.eye[0], in.eye[1], in.eye[2]};
    *rot = ue_dir_to_rot(out.dir);
    g_eyesChose = true;
    memcpy(g_eyesDir, out.dir, sizeof g_eyesDir);
    if (choose_action_target(fc, *loc, *rot)) g_eyesTargets = true;
}

} // namespace bvr::b1r::gaze_pickup
