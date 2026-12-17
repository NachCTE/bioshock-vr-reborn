#include "menu_backend.h"

#include "core/gfx/frame_inspector.h"
#include "core/gfx/hud_capture.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock2r/aim.h"
#include "game/bioshock2r/body.h"
#include "game/bioshock2r/bones.h"
#include "game/bioshock2r/camera.h"
#include "game/bioshock2r/hands.h"
#include "game/bioshock2r/scenedraw.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <windows.h>

namespace bvr::b2r::menu {
namespace {
using S = Setting;
constexpr float kAuthoredUuPerM = 100.0f; // camera.cpp's g_worldScale default

// The menu's own two preferences; everything else lives in the modules.
float g_textSize = 1.0f;
int g_viewLevel = 0;
bool g_prefsLoaded = false;

void prefs_path(wchar_t* out, size_t count) { swprintf_s(out, count, L"%s\\f10.ini", bvr::log::data_dir()); }
void load_prefs() {
    g_prefsLoaded = true;
    wchar_t path[MAX_PATH];
    prefs_path(path, MAX_PATH);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"r") != 0 || !f) return;
    char line[96];
    while (fgets(line, sizeof line, f)) {
        float v = 0;
        if (sscanf_s(line, "textSize=%f", &v) == 1) g_textSize = std::clamp(v, .8f, 1.5f);
        else if (sscanf_s(line, "viewLevel=%f", &v) == 1) g_viewLevel = std::clamp(static_cast<int>(v), 0, 2);
    }
    fclose(f);
}
void save_prefs() {
    wchar_t path[MAX_PATH];
    prefs_path(path, MAX_PATH);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"w") != 0 || !f) return;
    fprintf(f, "textSize=%.2f\nviewLevel=%d\n", g_textSize, g_viewLevel);
    fclose(f);
}

struct Live final : Backend {
    float read(Setting id, int hand) const override {
        const int h = hand < 0 ? 1 : hand;
        float hd = 0, hw = 0, hu = 0;
        switch (id) {
        case S::TextSize: return g_textSize;
        case S::ViewLevel: return static_cast<float>(g_viewLevel);
        case S::Height: return camera::head_up_uu() * 100.0f / camera::world_scale();
        case S::HandForward: return hands::off_fwd_cm(h);
        case S::HandRight: return hands::off_right_cm(h);
        case S::HandUp: return hands::off_up_cm(h);
        case S::HandPitch: return hands::trim_pitch(h);
        case S::HandYaw: return hands::trim_yaw(h);
        case S::HandRoll: return hands::trim_roll(h);
        case S::HandSize: return bones::scale_of(h);
        case S::WeaponSize: return bones::weapon_scale();
        case S::WeaponForward: return bones::weapon_off_fwd_cm();
        case S::WeaponRight: return bones::weapon_off_right_cm();
        case S::WeaponUp: return bones::weapon_off_up_cm();
        case S::ArmsMode: return static_cast<float>(bones::arms_mode());
        case S::ShoulderHeight: return bones::shoulder_cm(2);
        case S::ShoulderWidth: return bones::shoulder_cm(1);
        case S::ShoulderForward: return bones::shoulder_cm(0);
        case S::GameAnimations: return bones::anim_mode() ? 1.f : 0.f;
        case S::WristTravel: return bones::anim_trans();
        case S::ScaleViaHand: return bones::scale_attach() ? 1.f : 0.f;
        case S::FlickerFix: return bones::wfix_enabled() ? 1.f : 0.f;
        case S::Laser: return aim::laser_hand(h) ? 1.f : 0.f;
        case S::AimDot: return aim::dot_hand(h) ? 1.f : 0.f;
        case S::BeamLength: return aim::dot_dist_m();
        case S::GameCrosshair: return camera::crosshair_visible() ? 1.f : 0.f;
        case S::AimPitch: return aim::trim_pitch(h);
        case S::AimYaw: return aim::trim_yaw(h);
        case S::AimForward: return aim::pos_fwd_cm(h);
        case S::AimRight: return aim::pos_right_cm(h);
        case S::AimUp: return aim::pos_up_cm(h);
        case S::BulletsFromHand: return aim::origin_on() ? 1.f : 0.f;
        case S::SnapTurn: return bvr::input::snap_turn() ? 1.f : 0.f;
        case S::SnapAngle: return bvr::input::snap_angle_deg();
        case S::TurnSpeed: return bvr::input::turn_scale();
        case S::StickDeadzone: return bvr::input::stick_deadzone();
        case S::AmmoModifier: return static_cast<float>(bvr::input::ammo_mod());
        case S::WorldScale: return camera::world_scale() / kAuthoredUuPerM;
        case S::Ipd: return camera::ipd_mm();
        case S::BodyFollow: return body::enabled() ? 1.f : 0.f;
        case S::BodyRate: return body::rate_per_sec();
        case S::BodyDeadzone: return body::deadzone_deg();
        case S::InstantMoveDir: return body::move_dir_instant() ? 1.f : 0.f;
        case S::CineDrive: return static_cast<float>(bvr::vr::cine_drive());
        case S::HideBars: return bvr::hud::bars_hidden() ? 1.f : 0.f;
        case S::SubtitlesInFrame: return bvr::hud::cine_subs_in_frame() ? 1.f : 0.f;
        case S::AutoFov: return camera::auto_fov() ? 1.f : 0.f;
        case S::LensMatch: return camera::lens_match() ? 1.f : 0.f;
        case S::HideHelmet: return scenedraw::rig_hidden() ? 1.f : 0.f;
        case S::HudDistance: bvr::vr::get_hud_quad(&hd, &hw, &hu); return hd;
        case S::HudWidth: bvr::vr::get_hud_quad(&hd, &hw, &hu); return hw;
        case S::HudHeight: bvr::vr::get_hud_quad(&hd, &hw, &hu); return hu;
        case S::Resolution: {
            const int m = camera::resolution_mode();
            return static_cast<float>(m < 0 ? camera::resolution_count() : m);
        }
        case S::AutoStart: return camera::auto_vr() ? 1.f : 0.f;
        case S::EffectsInFrame: return bvr::hud::effects_in_frame() ? 1.f : 0.f;
        case S::Count: break;
        }
        return 0;
    }

    void edit(Setting id, int hand, float v, bool commit) override {
        const int h = hand < 0 ? 1 : hand;
        const bool on = v != 0;
        float hd = 0, hw = 0, hu = 0;
        bvr::vr::get_hud_quad(&hd, &hw, &hu);
        switch (id) {
        case S::TextSize: g_textSize = std::clamp(v, .8f, 1.5f); if (commit) save_prefs(); return;
        case S::ViewLevel: g_viewLevel = std::clamp(static_cast<int>(v), 0, 2); save_prefs(); return;
        case S::Height: camera::set_head_up_uu(v * camera::world_scale() / 100.0f); break;
        case S::HandForward: hands::set_offset(h, v, hands::off_right_cm(h), hands::off_up_cm(h)); break;
        case S::HandRight: hands::set_offset(h, hands::off_fwd_cm(h), v, hands::off_up_cm(h)); break;
        case S::HandUp: hands::set_offset(h, hands::off_fwd_cm(h), hands::off_right_cm(h), v); break;
        case S::HandPitch: hands::set_trim(h, v, hands::trim_yaw(h), hands::trim_roll(h)); break;
        case S::HandYaw: hands::set_trim(h, hands::trim_pitch(h), v, hands::trim_roll(h)); break;
        case S::HandRoll: hands::set_trim(h, hands::trim_pitch(h), hands::trim_yaw(h), v); break;
        case S::HandSize: bones::set_scale(h, v); break;
        case S::WeaponSize: bones::set_weapon_scale(v); break;
        case S::WeaponForward:
            bones::set_weapon_offset(v, bones::weapon_off_right_cm(), bones::weapon_off_up_cm()); break;
        case S::WeaponRight:
            bones::set_weapon_offset(bones::weapon_off_fwd_cm(), v, bones::weapon_off_up_cm()); break;
        case S::WeaponUp:
            bones::set_weapon_offset(bones::weapon_off_fwd_cm(), bones::weapon_off_right_cm(), v); break;
        case S::ArmsMode: bones::set_arms_mode(static_cast<int>(v)); break;
        case S::ShoulderHeight: bones::set_shoulder_cm(2, v); break;
        case S::ShoulderWidth: bones::set_shoulder_cm(1, v); break;
        case S::ShoulderForward: bones::set_shoulder_cm(0, v); break;
        case S::GameAnimations: bones::set_anim_mode(on); break;
        case S::WristTravel: bones::set_anim_trans(v); break;
        case S::ScaleViaHand: bones::set_scale_attach(on); break;
        case S::FlickerFix: bones::wfix_set(on); return; // an A/B switch, not saved (as before)
        case S::Laser: aim::set_laser_hand(h, on); break;
        case S::AimDot: aim::set_dot_hand(h, on); break;
        case S::BeamLength: aim::set_dot_dist_m(v); break;
        case S::GameCrosshair: camera::set_crosshair_visible(on); break;
        case S::AimPitch: aim::set_trim(h, v, aim::trim_yaw(h)); break;
        case S::AimYaw: aim::set_trim(h, aim::trim_pitch(h), v); break;
        case S::AimForward: aim::set_pos(h, v, aim::pos_right_cm(h), aim::pos_up_cm(h)); break;
        case S::AimRight: aim::set_pos(h, aim::pos_fwd_cm(h), v, aim::pos_up_cm(h)); break;
        case S::AimUp: aim::set_pos(h, aim::pos_fwd_cm(h), aim::pos_right_cm(h), v); break;
        case S::BulletsFromHand: aim::set_origin(on); break;
        case S::SnapTurn: bvr::input::set_snap_turn(on); break;
        case S::SnapAngle: bvr::input::set_snap_angle_deg(v); break;
        case S::TurnSpeed: bvr::input::set_turn_scale(v); break;
        case S::StickDeadzone: bvr::input::set_stick_deadzone(v); break;
        case S::AmmoModifier: bvr::input::set_ammo_mod(static_cast<bvr::input::AmmoMod>(static_cast<int>(v))); break;
        case S::WorldScale: camera::set_world_scale(v * kAuthoredUuPerM); break;
        case S::Ipd: camera::set_ipd_mm(v); break;
        case S::BodyFollow: body::handle_command(on ? "on" : "off"); break;
        case S::BodyRate: body::set_tuning(v, body::deadzone_deg()); break;
        case S::BodyDeadzone: body::set_tuning(body::rate_per_sec(), v); break;
        case S::InstantMoveDir: body::set_move_dir_instant(on); break;
        case S::CineDrive: bvr::vr::set_cine_drive(static_cast<bvr::vr::CineDrive>(static_cast<int>(v))); break;
        case S::HideBars: bvr::hud::set_bars_hidden(on); break;
        case S::SubtitlesInFrame: bvr::hud::set_cine_subs_in_frame(on); break;
        case S::AutoFov: camera::set_auto_fov(on); break;
        case S::LensMatch: camera::set_lens_match(on); break;
        case S::HideHelmet: scenedraw::set_rig_hidden(on); break;
        case S::HudDistance: bvr::vr::set_hud_quad(v, hw, hu); break;
        case S::HudWidth: bvr::vr::set_hud_quad(hd, v, hu); break;
        case S::HudHeight: bvr::vr::set_hud_quad(hd, hw, v); break;
        case S::Resolution: camera::set_resolution_mode(static_cast<int>(v)); return; // Shared.ini keeps it
        case S::AutoStart: camera::set_auto_vr(on); break;
        case S::EffectsInFrame: bvr::hud::set_effects_in_frame(on); break;
        case S::Count: return;
        }
        // One save per release or click, never per slider frame. The rig hide is
        // not in vrpreset.ini (it ships on), so it lasts the session, as before.
        if (commit) {
            camera::save_preset();
            BVR_LOG("[b2r] F10: %s%s = %.3f", spec(id).key, hand == 0 ? " (left)" : hand == 1 ? " (right)" : "", v);
        }
    }

    Context context() const override {
        Context c;
        c.cameraHook = camera::hook_live();
        c.tracking = camera::vr_driving();
        char key[48];
        aim::weapon_key_ui(key, sizeof key);
        c.profile = key;
        return c;
    }

    void action(Action a) override {
        if (a == Action::Recenter) camera::recenter();
    }

    void diagnostics() override {
        // The old developer panel, whole: every probe and A/B it had stays reachable.
        ImGui::Text("%.1f fps (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
        bvr::vr::draw_debug_ui();
        ImGui::Separator();
        bvr::input::draw_debug_ui();
        ImGui::Separator();
        camera::draw_debug_ui();
        body::draw_debug_ui();
        scenedraw::draw_debug_ui();
        ImGui::Separator();
        bvr::frame_inspector::draw_debug_ui();
    }

    const char* resolution_label(int i) const override {
        return i >= 0 && i < camera::resolution_count() ? camera::resolution_label(i) : nullptr;
    }
};
} // namespace

Backend& live_backend() {
    static Live live;
    if (!g_prefsLoaded) load_prefs();
    return live;
}
} // namespace bvr::b2r::menu
