#include "game/bioshock1r/vrtest_kit.h"

// The whole file is developer-only: a release build compiles it to nothing (vrtest_kit.h).
#ifdef BVR_DEVTOOLS

#include "core/util/log.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/cheats.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/screens.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace bvr::b1r::vrtest {
namespace {

std::atomic<bool> g_kit{false};
std::atomic<int> g_god{-1}; // -1 nothing asked, 0 off, 1 on
std::atomic<int> g_ai{-1};  // -1 nothing asked, 0 frozen, 1 running
std::atomic<bool> g_spawn{false};
bool g_argChecked = false;

bool launch_arg() {
    int argc = 0;
    bool found = false;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i)
        if (!_wcsicmp(argv[i], L"-vrtestkit")) found = true;
    LocalFree(argv);
    return found;
}

// An object-reference script property of `obj`, null when absent or unreadable.
void* object_at(void* obj, const wchar_t* prop) {
    const int32_t off = script::property_offset(obj, prop);
    if (off < 0) return nullptr;
    void* p = nullptr;
    __try {
        p = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        p = nullptr;
    }
    return p;
}

bool is_player(void* pawn) {
    if (!pawn) return false;
    uintptr_t vt = 0;
    __try {
        vt = *reinterpret_cast<uintptr_t*>(pawn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return vt == reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + patterns::kShockPlayerVtableRva;
}

void set_flag(void* obj, const wchar_t* name, bool on, const char* what) {
    const bool ok = obj && script::set_bool(obj, name, on);
    BVR_LOG("[vrtest] %s: %s", what, ok ? (on ? "on" : "off") : "the property was not found - unchanged");
}

// The frozen AI is ShockAI's own switch: DisableAI turns the creature's AI off and pauses its skeleton,
// EnableAI turns it back on (ENGINE_NOTES 2026-12-15). Everything else - the player's hands, weapons,
// plasmids, projectiles - keeps running, which a frozen level (LevelInfo.bPlayersOnly) did not allow.
bool g_frozen = false;
int g_scanCountdown = 0;
constexpr int kFrozenCap = 256;
void* g_frozenAI[kFrozenCap];
int g_frozenNum = 0;

bool is_frozen(void* a) {
    for (int i = 0; i < g_frozenNum; ++i)
        if (g_frozenAI[i] == a) return true;
    return false;
}

// Only classes that have DisableAI (ShockAI and below) take the call; every other actor refuses it.
// shortcut: EnableAI later switches on even a creature a script had switched off itself; fine on VRTest.
void freeze_ai(void* hands) {
    void** actors = nullptr;
    int num = 0;
    if (!attach_census::level_actors(hands, &actors, &num)) return;
    const int before = g_frozenNum;
    for (int i = 0; i < num && g_frozenNum < kFrozenCap; ++i) {
        void* a = actors[i];
        if (!a || is_frozen(a)) continue;
        uint8_t parms[16] = {};
        if (script::call(a, "DisableAI", parms)) g_frozenAI[g_frozenNum++] = a;
    }
    if (g_frozenNum != before) BVR_LOG("[vrtest] AI off on %d more creature(s) (%d in all)", g_frozenNum - before, g_frozenNum);
}

void thaw_ai(void* hands) {
    void** actors = nullptr;
    int num = 0;
    int n = 0;
    // Only creatures still in the level: a destroyed one's memory is not ours to call into.
    if (attach_census::level_actors(hands, &actors, &num))
        for (int i = 0; i < num; ++i) {
            uint8_t parms[16] = {};
            if (actors[i] && is_frozen(actors[i]) && script::call(actors[i], "EnableAI", parms)) ++n;
        }
    BVR_LOG("[vrtest] AI on again on %d creature(s)", n);
    g_frozenNum = 0;
}

// The level's initial creatures, if the map held them back: VRTest's spawning manager has bDontSpawnAIs set,
// and SpawningManager.SpawnInitialAIs spawns nothing while it is (ENGINE_NOTES 2026-12-15). Clearing it and
// calling SpawnInitialAIs brings them in; the call does nothing once they have come.
void spawn_initial(void* pawn) {
    void* manager = object_at(object_at(pawn, L"Level"), L"SpawningManager");
    uint8_t parms[16] = {};
    const bool ok = manager && script::set_bool(manager, L"bDontSpawnAIs", false) &&
                    script::call_object(manager, "SpawnInitialAIs", parms);
    BVR_LOG("[vrtest] spawn: %s", ok ? "the level's initial creatures asked for" : "no spawning manager - unchanged");
}

} // namespace

void handle_command(const char* args) {
    if (!strncmp(args, "kit", 3)) g_kit.store(true);
    else if (!strncmp(args, "god on", 6)) g_god.store(1);
    else if (!strncmp(args, "god off", 7)) g_god.store(0);
    else if (!strncmp(args, "ai on", 5)) g_ai.store(1);
    else if (!strncmp(args, "ai off", 6)) g_ai.store(0);
    else if (!strncmp(args, "spawn", 5)) g_spawn.store(true);
    else {
        BVR_LOG("[vrtest] usage: vrtest kit | vrtest god on|off | vrtest ai on|off | vrtest spawn");
        return;
    }
    BVR_LOG("[vrtest] command: %s (runs on the player once the hands are up)", args);
}

void tick_hands(void* handsActor) {
    if (!g_argChecked) {
        g_argChecked = true;
        if (launch_arg()) {
            g_kit.store(true);
            g_spawn.store(true); // after the kit and the freeze below: the splicer comes in frozen
            BVR_LOG("[vrtest] -vrtestkit: the kit is given once the level is up");
        }
    }
    const bool kit = g_kit.load();
    int god = g_god.load(), ai = g_ai.load();
    if (!kit && god < 0 && ai < 0 && !g_frozen && !g_spawn.load()) return;
    if (!handsActor || !script::ready() || !script::properties_ready(handsActor)) return;
    const wchar_t* map = screens::map_name();
    if (!*map || !_wcsicmp(map, L"Entry")) return; // quick boot's start map: the level is not up yet
    void* pawn = object_at(handsActor, L"PawnOwner");
    if (!is_player(pawn)) return;

    if (kit) {
        g_kit.store(false);
        cheats::give_all_weapons(pawn);
        cheats::request_all_plasmids(); // cheats::tick_hands runs it once the hands are up, on the same pawn
        cheats::set_infinite_eve(true);
        if (god < 0) god = 1;
        if (ai < 0) ai = 0;
        BVR_LOG("[vrtest] kit on %ls: every weapon with full ammunition, every plasmid, infinite EVE", map);
    }
    if (god >= 0) {
        g_god.store(-1);
        set_flag(object_at(pawn, L"Controller"), L"bGodMode", god == 1, "god mode");
    }
    if (ai >= 0) {
        g_ai.store(-1);
        if (ai == 0 && !g_frozen) {
            g_frozen = true;
            g_scanCountdown = 0;
            BVR_LOG("[vrtest] AI frozen: on");
        } else if (ai == 1 && g_frozen) {
            g_frozen = false;
            thaw_ai(handsActor);
            BVR_LOG("[vrtest] AI frozen: off");
        }
    }
    if (g_spawn.exchange(false)) {
        spawn_initial(pawn);
        g_scanCountdown = 0; // frozen where it stands, this frame
    }
    // A spawner can bring a creature in later: look again about twice a second while frozen.
    if (g_frozen && --g_scanCountdown <= 0) {
        g_scanCountdown = 45;
        freeze_ai(handsActor);
    }
}

} // namespace bvr::b1r::vrtest

#endif // BVR_DEVTOOLS
