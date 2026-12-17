#include "game/bioshock1r/menu_scene.h"

#include "core/gfx/hud_capture.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/console_exec.h"
#include "game/bioshock1r/menu_backend.h"
#include "game/bioshock1r/menu_logo.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/screens.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>
#include <MinHook.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace bvr::b1r::menu_scene {
namespace {

constexpr const wchar_t* kMap = L"0-Lighthouse";
constexpr uint64_t kLoadTimeoutMs = 120000;
constexpr uint64_t kHudWaitMs = 15000; // after the level's start: the HUD came up to 10 s later on SteamVR
constexpr uint64_t kWorldWaitMs = 2000;
constexpr uint64_t kListWaitMs = 2000;
constexpr uint32_t kScreenHideMs = 500; // longer than the level's longest first frame
constexpr int kListFrames = 3; // the menu's first frame is empty, and its second has no CONTINUE yet
constexpr uint64_t kFadeMs = 600; // ponytail: by eye, not the movie's own length; tune if the cut to the board shows

enum class State { Idle, Loading, Active, Failed };
std::atomic<bool> g_enabled{false};      // the player's setting: off, the stock menu and movie
std::atomic<State> g_state{State::Idle}; // the render thread asks active()
std::atomic<bool> g_mainList{false};      // and main_list()
std::atomic<bool> g_menuUp{false};        // and menu_up()
void* g_menuMovie = nullptr;              // the menu's own: another movie can be the top one for a while
int g_page = -1;                          // the menu movie's current frame: which of its pages is drawn
int g_prevPage = -1;                      // and the frame before: the list is learnt from a page drawn twice
int g_listPage = -1;                      // the main list's, once the game has said that the list is up
std::atomic<int> g_listFrames{0};         // drawn with the list on it, since the menu was last put up
uint64_t g_loadMs = 0, g_startedMs = 0, g_sceneMs = 0;
float g_levelSeconds = 0.0f;

FVector g_camLoc{-2570.0f, -470.0f, 250.0f};
FRotator g_camRot{0, -19661, 0};
bool g_camMoved = false; // by the command: the player goes with it
uint64_t g_menuMs = 0;   // when the menu was last put up
void *g_pc = nullptr, *g_level = nullptr; // the scene's own

struct FStr {
    const wchar_t* data;
    int32_t num, max;
};

template <class T>
bool rd(const void* base, int32_t off, T* out) {
    __try {
        memcpy(out, static_cast<const uint8_t*>(base) + off, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T>
bool wr(void* base, int32_t off, const T& v) {
    __try {
        memcpy(static_cast<uint8_t*>(base) + off, &v, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int movie_page(void* movie) {
    __try {
        void* iface = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + patterns::kFlashMovieInterfaceOffset);
        if (!iface) return -1;
        using FrameFn = int32_t(__thiscall*)(void*);
        const FrameFn frame = (*reinterpret_cast<FrameFn**>(iface))[patterns::kMovieInterfaceFrameSlot];
        if (memcmp(reinterpret_cast<const void*>(frame), patterns::kMovieInterfaceFrameHead,
                   sizeof patterns::kMovieInterfaceFrameHead) != 0)
            return -1;
        return frame(iface);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* level_info(void* pc) {
    void* level = nullptr;
    const int32_t off = script::property_offset(pc, L"Level");
    return off >= 0 && rd(pc, off, &level) ? level : nullptr;
}

bool level_seconds(void* pc, float* out) {
    void* level = level_info(pc);
    const int32_t off = level ? script::property_offset(level, L"TimeSeconds") : -1;
    return off >= 0 && rd(level, off, out);
}

// The level starts the player under water, and the water's fog and sound follow the player, not the camera.
bool hold_player(void* pc, void* pawn) {
    script::set_bool(pc, L"bCheatFlying", true);
    script::set_bool(pawn, L"bCollideWorld", false);
    int32_t none[4] = {};
    script::call(pawn, "HavokQuitActor", none);
    int32_t flying[4] = {script::name_index("PlayerFlying")};
    struct { FVector loc; FRotator rot; } to{g_camLoc, g_camRot};
    return flying[0] >= 0 && script::call(pc, "ClientGotoState", flying) && script::call(pc, "ClientSetLocation", &to);
}

// The level counts as paused while any movie but the HUD's is up, which would freeze the sea and the fire under the menu.
using IsPausedFn = int32_t(__thiscall*)(void* level);
IsPausedFn g_isPaused = nullptr;
int32_t __fastcall is_paused_detour(void* level, void*) { return g_state == State::Active ? 0 : g_isPaused(level); }

// The level comes up with its scripts switched off, so its plane-crash intro never starts: the class default is off for
// the load only, and goes back on before anything else can load with it. These are this level's own scripts, off again.
// The plane's luggage floats at the waterline near the camera, where the waves keep covering it: it is hidden.
int stop_scripts(void* pawn) {
    void** actors = nullptr;
    int num = 0, stopped = 0, luggage = 0;
    if (!attach_census::level_actors(pawn, &actors, &num)) return -1;
    for (int i = 0; i < num; ++i) {
        const wchar_t* cls = actors[i] ? patterns::object_class_name(actors[i]) : nullptr;
        if (cls && (!wcscmp(cls, L"Script") || !wcscmp(cls, L"TrainingScript")) &&
            script::set_bool(actors[i], L"enabled", false))
            ++stopped;
        if (cls && !wcsncmp(cls, L"dyn_debris_luggage", 18)) {
            int32_t hidden[4] = {1};
            script::call(actors[i], "SetHidden", hidden);
            ++luggage;
        }
    }
    BVR_LOG("[menuscene] %d pieces of luggage hidden", luggage);
    return stopped;
}

bool stop_hud(void* gui) {
    int32_t hud[4] = {script::name_index("HUD")};
    return hud[0] >= 0 && script::call(gui, "StopMovie", hud);
}

// The game's own ShowSplashScreen with its background movie's name emptied, then the HUD goes: the menu without the movie.
bool show_menu(void* gui) {
    if (!gui) return false;
    int32_t none[4] = {};
    const int32_t off = script::property_offset(gui, L"SplashScreenBackgroundBinkMovie");
    FStr saved{};
    if (off < 0 || !rd(gui, off, &saved)) return false;
    wr(gui, off, FStr{nullptr, 0, 0});
    const bool ok = script::call(gui, "ShowSplashScreen", none);
    wr(gui, off, saved);
    return stop_hud(gui) && ok;
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* target = const_cast<uint8_t*>(image.base) + patterns::kLevelIsPausedRva;
    if (!bvr::pattern_scan::is_memory_valid(target, sizeof patterns::kLevelIsPausedHead) ||
        memcmp(target, patterns::kLevelIsPausedHead, sizeof patterns::kLevelIsPausedHead) != 0) {
        BVR_LOG("[menuscene] the level's pause test does not match at RVA 0x%X - the scene behind the menu stands still",
                patterns::kLevelIsPausedRva);
        return;
    }
    MH_STATUS st = MH_CreateHook(target, reinterpret_cast<void*>(&is_paused_detour), reinterpret_cast<void**>(&g_isPaused));
    if (st == MH_OK) st = MH_EnableHook(target);
    if (st != MH_OK) BVR_LOG("[menuscene] hooking the level's pause test failed: %s", MH_StatusToString(st));
}

void set_enabled(bool on) {
    if (g_enabled.exchange(on) != on)
        BVR_LOG("[menuscene] the lighthouse behind the main menu: %s", on ? "on" : "off");
}

bool enabled() { return g_enabled; }

bool active() { return g_state == State::Active; }
bool main_list() { return active() && g_mainList; }
bool menu_up() { return active() && g_menuUp; }
bool fading_out() { return menu_up() && strstr(screens::top_movie(), "Fadeout"); }
float fade_level() {
    static ULONGLONG s_fadeMs = 0;
    if (!fading_out()) return static_cast<float>(s_fadeMs = 0);
    if (!s_fadeMs) s_fadeMs = GetTickCount64();
    return std::fmin(1.0f, static_cast<float>(GetTickCount64() - s_fadeMs) / static_cast<float>(kFadeMs));
}
bool menu_complete() { return g_listFrames >= kListFrames || GetTickCount64() - g_menuMs > kListWaitMs; }

void on_movie_advanced(void* movie) {
    if (!menu_up()) return;
    if (!g_menuMovie) g_menuMovie = movie;
    if (movie != g_menuMovie) return;
    g_prevPage = g_page;
    g_page = movie_page(movie);
    if (g_page < 0 || g_listPage < 0) return;
    g_mainList = g_page == g_listPage;
    if (g_mainList && g_listFrames < kListFrames) ++g_listFrames;
}

void override_camera(FVector* loc, FRotator* rot) {
    if (g_state != State::Active || !loc || !rot) return;
    *loc = g_camLoc;
    *rot = g_camRot;
}

void on_calcview(void* pc, void* viewActor) {
    if (!pc || !viewActor || !script::ready() || !script::properties_ready(pc)) return;
    const wchar_t* map = screens::map_name();
    const bool entry = !wcscmp(map, L"Entry");
    // hand_contact sets the veil too, every frame, and takes the larger of the two.
    if (const float fade = fade_level()) bvr::vr::set_comfort_veil(fade);
    // With the loading board gone, the level's first frames are on the flat screen, for half a second. The same view then
    // opens around the player: the screen would be a blink before the menu.
    if ((g_state == State::Loading || (g_state == State::Active && !g_menuUp)) && !wcscmp(map, kMap) &&
        strstr(screens::top_movie(), "HUD"))
        bvr::vr::hide_screen(kScreenHideMs);
    switch (g_state) {
    case State::Idle:
        if (!g_enabled || !entry || screens::panel_kind() != screens::PanelKind::Pause) return;
        g_state = State::Loading;
        g_loadMs = GetTickCount64();
        g_startedMs = 0;
        BVR_LOG("[menuscene] the main menu is up - loading %ls behind it", kMap);
        console_exec::run_engine("set Script enabled False");
        console_exec::run_engine("open 0-lighthouse");
        return;
    case State::Loading: {
        if (entry) {
            if (GetTickCount64() - g_loadMs > kLoadTimeoutMs) {
                g_state = State::Failed;
                console_exec::run_engine("set Script enabled True");
                BVR_LOG("[menuscene] the level did not load - the menu keeps its movie");
            }
            return;
        }
        // The game puts its HUD up when it starts the level, over anything shown before that.
        bool started = false;
        void* level = level_info(pc);
        if (!level || !script::get_bool(level, L"bGameStarted", &started) || !started) return;
        // The HUD can come seconds after that, and would then cover the menu until it is put up a second time.
        if (!g_startedMs) g_startedMs = GetTickCount64();
        if (!strstr(screens::top_movie(), "HUD") && GetTickCount64() - g_startedMs < kHudWaitMs) return;
        console_exec::run_engine("set Script enabled True");
        g_state = State::Idle;
        void* gui = screens::gui_controller();
        if (!gui || wcscmp(map, kMap)) return;
        const int scripts = stop_scripts(viewActor);
        const bool held = hold_player(pc, viewActor);
        stop_hud(gui);
        menu_logo::load();
        level_seconds(pc, &g_levelSeconds);
        BVR_LOG("[menuscene] %d level scripts stopped, player held %d", scripts, held);
        g_sceneMs = GetTickCount64();
        g_menuUp = false;
        g_pc = pc;
        g_level = level;
        bvr::hud::set_half_size_not_world(true); // the sea's reflection, looking down
        g_state = State::Active;
        return;
    }
    case State::Active: {
        bool list = false;
        void* gui = screens::gui_controller();
        // The game's flag names the page once. It is not the page: it goes off with any entry pressed, also with Exit, which
        // only asks over the list, and it comes back two frames after the list does.
        // The movie's first frame is page 21, also while the flag is still on from a stock menu that was up before the scene.
        if (gui && script::get_bool(gui, L"bIsInMainMenu", &list) && list && g_listPage < 0 && g_page >= 0 && g_page == g_prevPage)
            g_listPage = g_page;
        if (g_listPage < 0) g_mainList = list || GetTickCount64() - g_menuMs < kListWaitMs;
        float now = 0.0f;
        // A new game, or a save made here, loads this same map again: another player and level. The clock is for the case
        // of both getting their old addresses; alone it misses a save whose clock is ahead of the menu's.
        const bool reloaded =
            pc != g_pc || level_info(pc) != g_level || !level_seconds(pc, &now) || now < g_levelSeconds;
        g_levelSeconds = now;
        if (!reloaded && !wcscmp(map, kMap)) {
            if (g_camMoved) hold_player(pc, viewActor);
            g_camMoved = false;
            // The level is on the loading board's flat screen for its first frames. A menu shown then would be seen there,
            // go, and come back in the world: it waits for the world.
            if (!g_menuUp) {
                if (!gui || (bvr::vr::cinematic_active() && GetTickCount64() - g_sceneMs < kWorldWaitMs)) return;
                const bool menu = show_menu(gui);
                screens::rescan(pc, viewActor);
                g_menuMs = GetTickCount64();
                g_listFrames = 0;
                g_menuMovie = nullptr;
                g_page = g_prevPage = -1;
                g_mainList = true;
                g_menuUp = true;
                BVR_LOG("[menuscene] menu shown %d, %llu ms after the scene", menu, g_menuMs - g_sceneMs);
                return;
            }
            // The level's start can put the HUD up late, seconds after bGameStarted, and the HUD then takes the pad. The
            // wait is for the top movie's name, which is not read on every call.
            if (strstr(screens::top_movie(), "HUD") && GetTickCount64() - g_menuMs > 200) {
                const bool menu = show_menu(gui);
                g_menuMs = GetTickCount64();
                BVR_LOG("[menuscene] the HUD came up over the menu - menu shown %d", menu);
            }
            return;
        }
        g_state = State::Idle;
        bvr::hud::set_half_size_not_world(false);
        bvr::vr::reset_room_snapshot(); // or the crashed plane stands around the intro's screen
        BVR_LOG("[menuscene] the menu is left (map %ls)", map);
        return;
    }
    case State::Failed:
        if (!entry) g_state = State::Idle;
        return;
    }
}

void handle_command(const char* args) {
    float x, y, z, pitch, yaw;
    char word[8] = {};
    if (sscanf_s(args, "%7s", word, static_cast<unsigned>(sizeof word)) == 1 && (!strcmp(word, "on") || !strcmp(word, "off"))) {
        // Through the F10 backend, so the choice is applied on the game thread and saved to menu-settings.ini.
        menu::live_backend().edit(menu::Setting::MenuScene, -1, word[1] == 'n' ? 1.0f : 0.0f, true);
        return; // set_enabled logs the change once the game thread applies it
    }
    if (sscanf_s(args, "cam %f %f %f %f %f", &x, &y, &z, &pitch, &yaw) == 5) {
        g_camLoc = {x, y, z};
        g_camRot = {static_cast<int32_t>(pitch * 65536.0f / 360.0f), static_cast<int32_t>(yaw * 65536.0f / 360.0f), 0};
        g_camMoved = true;
    }
    BVR_LOG("[menuscene] %s, state %d | camera (%.0f %.0f %.0f) pitch %d yaw %d", g_enabled ? "on" : "off",
            static_cast<int>(g_state.load()), g_camLoc.x, g_camLoc.y, g_camLoc.z, g_camRot.pitch, g_camRot.yaw);
}

} // namespace bvr::b1r::menu_scene
