#include "game/bioshock1r/menu_pointer.h"

#include "core/gfx/hud_capture.h"
#include "core/ui/overlay.h"
#include "core/util/log.h"
#include "core/util/xr_math.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/aim.h"
#include "game/bioshock1r/console_exec.h"
#include "game/bioshock1r/hands.h"
#include "game/bioshock1r/hud_elements.h"
#include "game/bioshock1r/menu_hands.h"
#include "game/bioshock1r/palette.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/screens.h"
#include "game/bioshock1r/menu_online.h"
#include "game/bioshock1r/menu_scene.h"

#include <windows.h>
#include <MinHook.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace bvr::b1r::menu_pointer {
namespace {

constexpr uint8_t kPress = 128, kRelease = 64; // of 255
constexpr int16_t kStick = 12000;
constexpr uint16_t kDpad = 0x000F;
constexpr float kWakeMove = 0.03f; // of the picture: the beam this far from where the stick took over has the menu again

std::atomic<bool> g_menu{false};   // a menu is up
std::atomic<bool> g_onMenu{false}; // the beam is on a menu: the triggers are the pointer's
std::atomic<int> g_hand{1};        // the hand that points (menu_hand)
std::atomic<bool> g_down{false};   // its trigger, as the menu's mouse button
std::atomic<bool> g_stick{false};  // the stick or the d-pad was used since the last frame

using AdvanceFn = void(__thiscall*)(uint8_t* movie, float dt, int32_t mouse);
AdvanceFn g_advance = nullptr;
uint8_t* g_mouseOff = nullptr;

// While an F10 widget is held, the beam keeps the place it had against the controller. A setting that moves the game's
// hands (world scale, hand size or place) would otherwise move the beam, the beam the value, and so on: it trembled.
void hold_to_controller(bvr::vr::MenuPointerRay& ray) {
    static float s_start[3], s_dir[3]; // in the aim pose's own frame
    static bool s_have = false;
    bvr::vr::HeadPose aim{};
    if (!bvr::vr::get_hand_pose(1, true, aim)) return;
    const float pos[3] = {aim.px, aim.py, aim.pz};
    if (bvr::overlay::widget_held() && s_have) {
        bvr::xrmath::quat_rotate(aim.qx, aim.qy, aim.qz, aim.qw, s_start, ray.start);
        bvr::xrmath::quat_rotate(aim.qx, aim.qy, aim.qz, aim.qw, s_dir, ray.dir);
        for (int i = 0; i < 3; ++i) ray.start[i] += pos[i];
        return;
    }
    const float from[3] = {ray.start[0] - pos[0], ray.start[1] - pos[1], ray.start[2] - pos[2]};
    bvr::xrmath::quat_rotate(-aim.qx, -aim.qy, -aim.qz, aim.qw, from, s_start);
    bvr::xrmath::quat_rotate(-aim.qx, -aim.qy, -aim.qz, aim.qw, ray.dir, s_dir);
    s_have = true;
}

// Game thread, the top movie only. True = the movie is to get the mouse on this frame.
bool point(uint8_t* movie) {
    static bool s_held = false;              // the button is down in the movie, by us
    static bool s_asleep = false;            // the stick has the menu
    static float s_u = 0.0f, s_v = 0.0f;     // where the pointer stood then
    auto field = [movie](uint32_t at) -> int32_t& { return *reinterpret_cast<int32_t*>(movie + at); };

    static bool s_open = false;              // F10 over a menu does not close it
    const bool open = screens::panel_screen_up() || menu_scene::active();
    g_hand.store(menu_hand(g_hand.load(std::memory_order_relaxed), s_open, open), std::memory_order_relaxed);
    s_open = open;
    const bool menu = open && !bvr::overlay::visible();
    g_menu.store(menu, std::memory_order_relaxed);
    if (menu) {
        // With the game's hands in view the beam leaves the hand that points, and the controllers stay away.
        const int hand = g_hand.load(std::memory_order_relaxed);
        bvr::vr::MenuPointerRay ray;
        const bool drawn = palette::hands_drawn() && !hands::rig_hidden();
        const bool point = menu_hands(hud_elements::menu_over_hands(), hud_elements::controllers_in_menus(), drawn, false).point;
        if (point) aim::pointing_ray_xr(hand, ray.start, ray.dir);
        bvr::vr::request_menu_pointer(hand, point ? &ray : nullptr);
    } else if (bvr::overlay::visible()) {
        // F10 is worked like a menu: the beam from the gun's hand, the hand F10 reads its trigger from.
        bvr::vr::MenuPointerRay ray;
        const bool point = palette::hands_drawn() && !hands::rig_hidden();
        if (point) {
            aim::pointing_ray_xr(1, ray.start, ray.dir);
            hold_to_controller(ray);
        }
        g_hand.store(1, std::memory_order_relaxed);
        bvr::vr::request_menu_pointer(1, point ? &ray : nullptr);
    }
    float u = 0.0f, v = 0.0f;
    unsigned w = 0, h = 0;
    const bool hit = menu && bvr::vr::menu_pointer_hit(&u, &v) && bvr::hud::backbuffer_dims(&w, &h);
    g_onMenu.store(hit, std::memory_order_relaxed);
    const bool stick = g_stick.exchange(false, std::memory_order_relaxed);
    const bool down = hit && g_down.load(std::memory_order_relaxed);
    if (!hit) {
        const bool release = s_held;
        if (release) field(patterns::kMovieMouseButtonOffset) &= ~1;
        s_held = false;
        return release;
    }
    if (stick && !down) {
        s_asleep = true;
        s_u = u;
        s_v = v;
    } else if (down || fabsf(u - s_u) > kWakeMove || fabsf(v - s_v) > kWakeMove) {
        s_asleep = false;
    }
    if (s_asleep) return false;
    field(patterns::kMovieMouseXOffset) = static_cast<int32_t>(u * static_cast<float>(w));
    field(patterns::kMovieMouseYOffset) = static_cast<int32_t>(v * static_cast<float>(h));
    int32_t& button = field(patterns::kMovieMouseButtonOffset);
    button = down ? button | 1 : button & ~1;
    if (down != s_held) BVR_LOG("[menuptr] %s at %.3f %.3f on %s", down ? "press" : "release", u, v, screens::top_movie());
    s_held = down;
    return true;
}

// The entry a menu page has highlighted, from 0. -1: none, or not readable.
int highlighted(uint8_t* movie) {
    __try {
        void* iface = *reinterpret_cast<void**>(movie + patterns::kFlashMovieInterfaceOffset);
        if (!iface) return -1;
        using GetVariableFn = const char*(__thiscall*)(void*, const char* path);
        const GetVariableFn get = (*reinterpret_cast<GetVariableFn**>(iface))[patterns::kMovieInterfaceGetVariableSlot];
        if (memcmp(reinterpret_cast<const void*>(get), patterns::kMovieInterfaceGetVariableHead,
                   sizeof patterns::kMovieInterfaceGetVariableHead) != 0)
            return -1;
        const char* text = get(iface, "_root.selectorPos");
        return text && *text >= '0' && *text <= '9' ? atoi(text) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

std::atomic<int> g_page{-1}; // PausePC.swf's page after its last step, -1 for another movie

// PausePC.swf's pages, from 0, that play a piano note as the stick moves the highlight and none as the mouse does. Its
// other pages have no note for the stick, or play one from their buttons.
bool stick_only_note(int page) {
    switch (page) {
    case 5: case 6: case 7: case 8: case 9: case 11: case 16: case 17: case 18: case 26: case 29: case 36:
    case patterns::kMainMenuPage:
        return true;
    default:
        return false;
    }
}

// After the movie's step. The beam moves the highlight as the mouse does, so its note is played here.
void play_hover_note(uint8_t* movie, bool pointed) {
    static int s_page = -1, s_entry = -1;
    const int page = strstr(screens::top_movie(), "PausePC") ? menu_scene::movie_page(movie) : -1;
    g_page.store(page, std::memory_order_relaxed);
    const int entry = stick_only_note(page) ? highlighted(movie) : -1;
    const bool moved = page == s_page && entry != s_entry;
    s_page = page;
    s_entry = entry;
    // The main menu's entries 9 and 10, 2K's promotions, play the note themselves.
    if (pointed && moved && entry >= 0 && !(page == patterns::kMainMenuPage && entry >= 9))
        console_exec::run_engine("PlayFrontEndSound 1");
}

void __fastcall advance_detour(uint8_t* movie, void*, float dt, int32_t mouse) {
    // The hack board's flow runs on its movie's clock, which a pause of the world does not stop.
    if (bvr::vr::focus_lost() && strstr(screens::top_movie(), "Hacking")) dt = 0.0f;
    const bool pointed = point(movie);
    if (pointed) {
        // While the pad is in use the engine passes 0 and the movie library ignores the mouse. Both are lifted for this one
        // step: making the mouse the active device would swap every button prompt for a keyboard key.
        const uint8_t off = *g_mouseOff;
        *g_mouseOff = 0;
        g_advance(movie, dt, 1);
        *g_mouseOff = off;
    } else {
        g_advance(movie, dt, mouse);
    }
    play_hover_note(movie, pointed);
    menu_scene::on_movie_advanced(movie);
    menu_online::on_movie_advanced(movie);
    hud_elements::on_movie_advanced(movie);
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* target = const_cast<uint8_t*>(image.base) + patterns::kMovieAdvanceRva;
    const uint8_t* read = image.base + patterns::kMovieMouseOffReadRva;
    g_mouseOff = const_cast<uint8_t*>(image.base) + patterns::kMovieMouseOffRva;
    if (!bvr::pattern_scan::is_memory_valid(target, sizeof patterns::kMovieAdvanceHead) ||
        memcmp(target, patterns::kMovieAdvanceHead, sizeof patterns::kMovieAdvanceHead) != 0 ||
        !bvr::pattern_scan::is_memory_valid(read, 7) || read[0] != 0x80 || read[1] != 0x3D ||
        memcmp(read + 2, &g_mouseOff, 4) != 0) {
        BVR_LOG("[menuptr] the menus' mouse does not match at RVA 0x%X / 0x%X - no pointer in the menus",
                patterns::kMovieAdvanceRva, patterns::kMovieMouseOffReadRva);
        return;
    }
    MH_STATUS st = MH_CreateHook(target, reinterpret_cast<void*>(&advance_detour), reinterpret_cast<void**>(&g_advance));
    if (st == MH_OK) st = MH_EnableHook(target);
    if (st != MH_OK) BVR_LOG("[menuptr] hooking the top movie's advance failed: %s", MH_StatusToString(st));
}

int page() { return g_page.load(std::memory_order_relaxed); }

bool filter_pad(bvr::input::PadOverride* pad) {
    // A pull that began outside the menu is not a click, and one that began on it does not reach the game after it closes.
    // The other hand's first pull only takes the pointer over: the beam is not on its own spot yet.
    static bool s_pulled[2] = {}, s_ours[2] = {}, s_click[2] = {};
    const bool onMenu = g_onMenu.load(std::memory_order_relaxed);
    if ((pad->buttons & kDpad) || abs(pad->lx) > kStick || abs(pad->ly) > kStick)
        g_stick.store(true, std::memory_order_relaxed);
    bool changed = false;
    // The "VR settings" button under the pause menu (set_menu_button): a pull or A that starts on it opens F10 and goes
    // no further. The game's A is its menu confirm, so it is eaten too, until let go.
    {
        static bool s_wasPressed = false, s_eat = false;
        const uint16_t aBit = bvr::input::pad_button_bit(bvr::input::PadButton::A);
        const bool pressed = pad->lt >= kPress || pad->rt >= kPress || (pad->buttons & aBit);
        if (pressed && !s_wasPressed && bvr::vr::menu_button_hovered()) {
            BVR_LOG("[menuptr] VR settings button pressed - opening F10");
            bvr::overlay::set_visible(true);
            s_eat = true;
        }
        if (!pressed) s_eat = false;
        s_wasPressed = pressed;
        if (s_eat || bvr::vr::menu_button_hovered()) {
            pad->lt = pad->rt = 0;
            pad->buttons = static_cast<uint16_t>(pad->buttons & ~aBit);
            changed = true;
        }
    }
    for (int h = 0; h < 2; ++h) {
        uint8_t& t = h == 1 ? pad->rt : pad->lt; // by role, as the hands' poses are: the gun hand is 1 in either controller
        const bool pulled = t >= (s_pulled[h] ? kRelease : kPress);
        const bool points = g_hand.load(std::memory_order_relaxed) == h;
        if (pulled && !s_pulled[h] && (points ? onMenu : g_menu.load(std::memory_order_relaxed))) {
            s_ours[h] = true;
            s_click[h] = points;
            g_hand.store(h, std::memory_order_relaxed);
        }
        s_pulled[h] = pulled;
        if (g_hand.load(std::memory_order_relaxed) == h)
            g_down.store(s_click[h] && pulled, std::memory_order_relaxed);
        if ((onMenu || s_ours[h]) && t) {
            t = 0;
            changed = true;
        }
        if (!pulled) s_ours[h] = s_click[h] = false;
    }
    return changed;
}

} // namespace bvr::b1r::menu_pointer
