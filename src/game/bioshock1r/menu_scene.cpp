#include "game/bioshock1r/menu_scene.h"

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
#include <string>
#include <unordered_set>

namespace bvr::b1r::menu_scene {
namespace {

constexpr const wchar_t* kMap = L"0-Lighthouse";
constexpr uint64_t kLoadTimeoutMs = 120000;
constexpr uint64_t kHudWaitMs = 15000; // after the level's start: the HUD came up to 10 s later on SteamVR
constexpr uint64_t kWorldWaitMs = 2000;
constexpr uint64_t kListWaitMs = 2000;
constexpr uint32_t kScreenHideMs = 500; // longer than the level's longest first frame
constexpr int kListFrames = 3; // the menu's first frame is empty, and its second has no CONTINUE yet
constexpr uint64_t kCullAfterMs = 1500; // what the world drew in this long after the menu came up is the scene's frame
constexpr int kMaxCulled = 8192;
constexpr int kAheadUnits = 3640; // 20 degrees: the view counts as looking at the scene
constexpr float kBehindCos = -0.17f; // only actors more than 100 degrees from the camera's heading are hidden
constexpr int kMinDrawn = 8; // fewer drawn actors than this: the renderer did not stamp them, and nothing is hidden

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

// Only what is in the scene's frame is drawn (2026-12-17). Whatever the world did not draw in the first moments of the menu
// is behind the player or out of the frame, and is hidden until the scene ends: the level is not there to be looked around.
// The actors found that way are saved by name (menu-scene-hidden.txt in the data dir, for this camera), and hidden at once
// from the next scene on, before its first frame. The timed pass still runs and adds what the file did not have.
constexpr const wchar_t* kCullFile = L"menu-scene-hidden.txt";
std::atomic<bool> g_cullWanted{true}; // `vrmenuscene cull on|off`, to compare
std::atomic<bool> g_cullRearm{false}; // the command or a moved camera: show what was hidden, and look again
bool g_cullPending = false;
float g_cullSince = 0.0f;  // the level's clock when the menu came up: drawn since then is in the frame
uint64_t g_cullAtMs = 0;
void* g_culled[kMaxCulled];
int g_numCulled = 0;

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

// The draw types that put something on the screen. Brushes are drawn with the level's own geometry, and an anti-portal
// hides what is behind it: neither is touched.
bool draws(uint8_t type) {
    switch (type) {
    case 1: case 2: case 4: case 5: case 7: case 8: case 10: // sprites, meshes, static meshes, particles
        return true;
    default:
        return false;
    }
}

void arm_cull(float levelSeconds) {
    g_cullSince = levelSeconds;
    g_cullAtMs = GetTickCount64() + kCullAfterMs;
    g_cullPending = g_cullWanted;
}

void unhide_culled() {
    int32_t shown[4] = {0};
    for (int i = 0; i < g_numCulled; ++i) script::call(g_culled[i], "SetHidden", shown);
    if (g_numCulled) BVR_LOG("[menuscene] %d actors out of the frame shown again", g_numCulled);
    g_numCulled = 0;
}

// The actor fields the cull reads, found once per scene through the player.
struct ActorFields {
    int32_t render = -1, draw = -1, owner = -1, loc = -1;
    bool find(void* pawn) {
        render = script::property_offset(pawn, L"LastRenderTime");
        draw = script::property_offset(pawn, L"DrawType");
        owner = script::property_offset(pawn, L"Owner");
        loc = script::property_offset(pawn, L"Location");
        return render >= 0 && draw >= 0 && owner >= 0 && loc >= 0;
    }
};

// A shown actor that draws something, and is not the player, the controller or theirs. `rendered` gets its LastRenderTime.
bool cullable(void* a, void* pawn, void* pc, const ActorFields& f, float* rendered) {
    if (!a || a == pawn || a == pc) return false;
    uint8_t type = 0;
    void* owner = nullptr;
    bool hidden = true;
    if (!rd(a, f.draw, &type) || !draws(type) || !rd(a, f.owner, &owner) || owner == pawn || owner == pc ||
        !script::get_bool(a, L"bHidden", &hidden) || hidden)
        return false;
    return rd(a, f.render, rendered);
}

// Behind the camera, by heading alone. What is ahead is never hidden, drawn or not: the head looks up and aside, and the
// top of the lighthouse is above the frame that the pass sees.
bool behind(void* a, const ActorFields& f) {
    FVector at{};
    if (!rd(a, f.loc, &at)) return false;
    const float yaw = g_camRot.yaw * (6.28318531f / 65536.0f);
    const float dx = at.x - g_camLoc.x, dy = at.y - g_camLoc.y;
    return dx * cosf(yaw) + dy * sinf(yaw) < kBehindCos * sqrtf(dx * dx + dy * dy);
}

// An actor's name with its instance number: the same placed actor has the same one in every load of the map.
bool actor_key(void* a, std::wstring* out) {
    int32_t name[2] = {};
    if (!rd(a, patterns::kUObjectNameIndexOffset, &name)) return false;
    const wchar_t* text = patterns::fname_text(name[0]);
    if (!text) return false;
    wchar_t num[16];
    swprintf_s(num, L"_%d", name[1]);
    *out = std::wstring(text) + num;
    return true;
}

std::wstring cull_path() { return std::wstring(bvr::log::data_dir()) + L"\\" + kCullFile; }

// The file's first line names the camera it was made for: another camera has another frame.
std::string cull_header() {
    char line[96];
    // v2: a file from before the pass waited for the view can hide parts of the scene for good (#350).
    sprintf_s(line, "v2 cam %.0f %.0f %.0f %d %d", g_camLoc.x, g_camLoc.y, g_camLoc.z, g_camRot.pitch, g_camRot.yaw);
    return line;
}

void save_culled() {
    FILE* f = nullptr;
    if (_wfopen_s(&f, cull_path().c_str(), L"w, ccs=UTF-8") || !f) {
        BVR_LOG("[menuscene] cull: %ls could not be written", kCullFile);
        return;
    }
    fwprintf(f, L"%hs\n", cull_header().c_str());
    int saved = 0;
    std::wstring key;
    for (int i = 0; i < g_numCulled; ++i)
        if (actor_key(g_culled[i], &key)) fwprintf(f, L"%ls\n", key.c_str()), ++saved;
    fclose(f);
    BVR_LOG("[menuscene] cull: %d actors saved to %ls", saved, kCullFile);
}

void hide(void* a) {
    int32_t hidden[4] = {1};
    if (g_numCulled < kMaxCulled && script::call(a, "SetHidden", hidden)) g_culled[g_numCulled++] = a;
}

// The saved list, at the scene's start. Names the level does not have are passed over.
void hide_saved(void* pawn, void* pc) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, cull_path().c_str(), L"r, ccs=UTF-8") || !f) return;
    std::unordered_set<std::wstring> names;
    wchar_t line[256];
    bool camera = false;
    for (bool first = true; fgetws(line, 256, f); first = false) {
        line[wcscspn(line, L"\r\n")] = 0;
        if (first) {
            const std::string want = cull_header();
            camera = std::wstring(want.begin(), want.end()) == line;
            if (!camera) break;
        } else if (*line) {
            names.insert(line);
        }
    }
    fclose(f);
    if (!camera) {
        BVR_LOG("[menuscene] cull: %ls is for another camera or an older version - the frame is looked for again", kCullFile);
        return;
    }
    void** actors = nullptr;
    int num = 0;
    ActorFields fields;
    if (!fields.find(pawn) || !attach_census::level_actors(pawn, &actors, &num)) return;
    std::wstring key;
    float rendered = 0.0f;
    for (int i = 0; i < num; ++i)
        if (cullable(actors[i], pawn, pc, fields, &rendered) && behind(actors[i], fields) && actor_key(actors[i], &key) &&
            names.count(key))
            hide(actors[i]);
    BVR_LOG("[menuscene] cull: %d of %zu saved actors hidden at the start", g_numCulled, names.size());
}

// Every actor the world has not drawn since `since` is hidden. The engine stamps an actor's LastRenderTime with the
// level's clock when it draws it, also into the sea's reflection, so this is what the frame shows, by the engine's own
// culling, not by a guess at each actor's size. What it adds to the hidden actors is saved for the next scene.
void cull_unseen(void* pawn, void* pc, float since) {
    void** actors = nullptr;
    int num = 0;
    ActorFields fields;
    if (!fields.find(pawn) || !attach_census::level_actors(pawn, &actors, &num)) {
        BVR_LOG("[menuscene] cull: the actors or their properties were not found - nothing hidden");
        return;
    }
    int drawn = 0, unseen = 0;
    for (int i = 0; i < num; ++i) {
        float rendered = 0.0f;
        if (cullable(actors[i], pawn, pc, fields, &rendered)) (rendered >= since ? drawn : unseen)++;
    }
    if (drawn < kMinDrawn) {
        BVR_LOG("[menuscene] cull: only %d of %d actors drawn since %.2f s - the clock is not stamped, nothing hidden", drawn,
                drawn + unseen, since);
        return;
    }
    const int before = g_numCulled;
    struct ClassCount { const wchar_t* cls; int n; } top[16] = {};
    for (int i = 0; i < num; ++i) {
        float rendered = 0.0f;
        if (!cullable(actors[i], pawn, pc, fields, &rendered) || rendered >= since || !behind(actors[i], fields)) continue;
        const int was = g_numCulled;
        hide(actors[i]);
        if (g_numCulled == was) continue;
        const wchar_t* cls = patterns::object_class_name(actors[i]);
        for (auto& t : top) {
            if (!t.cls || (cls && !wcscmp(t.cls, cls))) {
                if (!t.cls) t.cls = cls ? cls : L"?";
                ++t.n;
                break;
            }
        }
    }
    BVR_LOG("[menuscene] cull: %d actors in the frame kept, %d more out of it hidden (%d in all)", drawn,
            g_numCulled - before, g_numCulled);
    for (const auto& t : top)
        if (t.cls) BVR_LOG("[menuscene]   hidden %4d %ls", t.n, t.cls);
    if (g_numCulled > before) save_culled();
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

void on_calcview(void* pc, void* viewActor, const FRotator* view) {
    if (!pc || !viewActor || !script::ready() || !script::properties_ready(pc)) return;
    const wchar_t* map = screens::map_name();
    const bool entry = !wcscmp(map, L"Entry");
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
        g_numCulled = 0;
        if (g_cullWanted) hide_saved(viewActor, pc);
        stop_hud(gui);
        menu_logo::load();
        level_seconds(pc, &g_levelSeconds);
        BVR_LOG("[menuscene] %d level scripts stopped, player held %d", scripts, held);
        g_sceneMs = GetTickCount64();
        g_menuUp = false;
        g_pc = pc;
        g_level = level;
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
            if (g_camMoved) {
                hold_player(pc, viewActor);
                g_cullRearm = true; // another place has another frame
            }
            g_camMoved = false;
            if (g_cullRearm.exchange(false)) {
                unhide_culled();
                if (g_menuUp) arm_cull(now);
            }
            // Only a view on the scene says what is in its frame: a headset not yet worn, or a head turned away, would
            // have the scene itself hidden, and saved so. The pass's time starts again until the view is back.
            const auto off = [](int32_t a, int32_t b) { return abs(static_cast<int16_t>(a - b)); }; // 65536 a turn
            if (g_cullPending && view &&
                (off(view->yaw, g_camRot.yaw) > kAheadUnits || off(view->pitch, g_camRot.pitch) > kAheadUnits))
                arm_cull(now);
            if (g_menuUp && g_cullPending && GetTickCount64() >= g_cullAtMs) {
                g_cullPending = false;
                cull_unseen(viewActor, pc, g_cullSince);
            }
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
                arm_cull(now);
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
        g_numCulled = 0; // they went with the level
        g_cullPending = false;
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
    char cull[8] = {};
    if (sscanf_s(args, "cull %7s", cull, static_cast<unsigned>(sizeof cull)) == 1) {
        if (!strcmp(cull, "reset")) {
            const bool gone = DeleteFileW(cull_path().c_str()) != 0;
            BVR_LOG("[menuscene] cull: %ls %s", kCullFile, gone ? "deleted" : "was not there");
        }
        if (!strcmp(cull, "on") || !strcmp(cull, "off") || !strcmp(cull, "reset")) {
            g_cullWanted = strcmp(cull, "off") != 0;
            g_cullRearm = true;
        }
    }
    if (sscanf_s(args, "cam %f %f %f %f %f", &x, &y, &z, &pitch, &yaw) == 5) {
        g_camLoc = {x, y, z};
        g_camRot = {static_cast<int32_t>(pitch * 65536.0f / 360.0f), static_cast<int32_t>(yaw * 65536.0f / 360.0f), 0};
        g_camMoved = true;
    }
    BVR_LOG("[menuscene] %s, state %d | camera (%.0f %.0f %.0f) pitch %d yaw %d | cull %s, %d hidden",
            g_enabled ? "on" : "off", static_cast<int>(g_state.load()), g_camLoc.x, g_camLoc.y, g_camLoc.z, g_camRot.pitch,
            g_camRot.yaw, g_cullWanted ? "on" : "off", g_numCulled);
}

} // namespace bvr::b1r::menu_scene
