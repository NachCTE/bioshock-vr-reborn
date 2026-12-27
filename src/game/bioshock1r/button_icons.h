#pragma once
// 2026-12-12: THE GAME'S BUTTON GLYPHS REPLACED BY THE MOD'S CONTROLLER ICONS (button_glyphs.h), everywhere the game
// draws one - menus, the HUD, the reticle's use icon, prompts - because they are all the same exported sprites in
// sharedlibrary.swf (Button_A, Button_LB, Button_Start, ...). Each sprite has a frame per platform; the PC shows the
// WINDOWS frame, whose bitmap is a 64 x 64 (the d-pad arrows 128 x 128) DXT5 image in the movies' own bitmap tag
// (code 512; tools\flash-decode.py). Nothing on disk changes: at start the mod reads the file, finds the WINDOWS
// bitmap of each Button_* sprite (its byte range in the file), and while the GAME reads the file (kernel32 CreateFileW
// / ReadFile, hooked) those ranges are overwritten in the game's buffer with the icon, DXT5-encoded (dxt_encode.h).
//
// Which icon: the Touch control that sends that pad button - Button_Y (jump) shows the B icon when Touch B jumps
// (bvr::input::pad_button_bit). The mapping is taken when the game first reads the file, so an F10 change of a button
// shows from the next launch. Steam Frame buttons skip that map and have their own icons (button_glyphs::frame_icon),
// always in the simple style. F10 Controls > Buttons > "Show your buttons in prompts" (off: the game's own glyphs,
// also from the next launch).
//
// 2026-12-14: F10 "Button icon style" Stylized takes each icon from the owner's painted art instead (RCDATA 310,
// assets/ui/icons/buttons-stylized.png, one 128 x 128 cell per button_glyphs::Icon), decoded with WIC at install.
#include <cstdint>
#include <string>
#include <vector>

namespace bvr::b1r::button_icons {

// Adapter init, after the saved preferences are applied (the mapping is read from them). Parses sharedlibrary.swf
// and hooks the file reads. False (logged) when the file or the hooks are not there: the game keeps its glyphs.
bool install();

// Game thread, every tick: once the controllers are known, notes whether they are Steam Frame ones, for the icons of the
// next launch. The game reads its movies before the XR session exists, so this launch keeps what the last one had; the
// first launch goes by the headset SteamVR ran last.
void remember_controllers();

// What each Touch control does, from the live bindings: the controls screen's labels (issue #79: also the F10
// Controls tab's controller preview). `part` names the control: trigger, stick, a, b, x, y, menu, grip, thumbrest.
struct Label {
    bool right; // the right controller's
    const char* part;
    std::string main, sub;
};
std::vector<Label> labels();

} // namespace bvr::b1r::button_icons
