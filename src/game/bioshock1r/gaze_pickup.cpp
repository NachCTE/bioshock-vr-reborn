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

std::atomic<bool> g_on{false};
const void* g_returnsTo = nullptr; // where the game's call comes back to; null = this build has no such call
gaze_focus::State g_state;         // game thread, as everything below
uint64_t g_lastMs = 0;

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
    const uint8_t* back = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr)) + patterns::kUpdateFocusViewReturnRva;
    int32_t rel = 0;
    memcpy(&rel, back - 4, sizeof(rel));
    const bool ok = back[-5] == 0xE8 && back + rel == eventPlayerCalcView;
    if (ok) g_returnsTo = back;
    BVR_LOG("[gaze] the game's look for something to use: %s", ok ? "found" : "NOT where this build should have it, off");
}

void answer_focus_view(const void* returnAddress, const FrameContext& fc, bool gameplay, FVector* loc, FRotator* rot) {
    if (!g_returnsTo || returnAddress != g_returnsTo || !enabled()) return;
    if (!gameplay || !fc.pc || !fc.viewActor || !script::ready() || !script::properties_ready(fc.viewActor)) return;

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
    if (out.source == gaze_focus::Source::Head) return;
    *loc = FVector{in.eye[0], in.eye[1], in.eye[2]};
    *rot = ue_dir_to_rot(out.dir);
}

} // namespace bvr::b1r::gaze_pickup
