#pragma once
// The VRTest kit (2026-12-15): a developer-only loadout for test runs on the VRTest map.
//
// Compiled only with BVR_DEVTOOLS (Debug builds, and Release configured with -DBIOSHOCKVR_DEVTOOLS=ON:
// tools\build.ps1 -Release -Dev). A release build has none of it, and tools\package.ps1 refuses a DLL
// that does. Without the define these functions are not defined and nothing calls them.
//
// `vrtest kit` (or the launch argument -vrtestkit, once the level is up) gives every weapon with full
// ammunition and every plasmid (cheats.h, the game's own developer functions), infinite EVE, god mode
// (Controller.bGodMode, as the game's CheatManager.God sets it) and freezes every creature (its native
// ShockAI.DisableAI). `vrtest god on|off` and `vrtest ai on|off` toggle the last two; `ai off` freezes,
// `ai on` lets the creatures move again. `vrtest spawn` brings in the level's initial creatures when the map
// held them back (VRTest does); -vrtestkit does it last, so they come in frozen.

namespace bvr::b1r::vrtest {

// Game thread (the command file).
void handle_command(const char* args);

// Game thread, once per frame: the hands actor. Runs the queued requests on the hands' player pawn.
void tick_hands(void* handsActor);

} // namespace bvr::b1r::vrtest
