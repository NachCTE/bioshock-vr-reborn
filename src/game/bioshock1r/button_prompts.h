#pragma once
// 2026-12-11: YOUR BUTTONS IN THE CONTROLS MENU. F10 Controls > Buttons: what each Touch button (A, B, X, Y, the left
// stick click) does in the game - one of the game's pad actions (ENGINE_NOTES "Input bindings": A use, B first aid,
// X reload / hack / EVE, Y jump, LS crouch, RS zoom). It changes the XInput bit the core sends for that button
// (bvr::input::set_pad_button_bit). The game's button glyphs then show the Touch control that does each action
// (button_icons.h), the toggle below.
//
// 2026-12-12: the first cut rewrote the prompts' <img src=Button_X> text tags instead; most glyphs are not text (menus,
// the reticle, the HUD draw the sprites themselves), and with the glyph art replaced a tag rewrite would swap twice.
#include "menu_model.h"

#include <cstdint>

namespace bvr::b1r::button_prompts {

// F10 "Show your buttons": the mod's controller icons replace the game's glyphs (button_icons.h).
bool show_icons();
// F10 "Button icon style": true = the stylized art (assets/ui/icons), false = the icons drawn in code.
bool stylized_icons();

float menu_read(menu::Setting id); // NaN = not this module's
bool menu_write(menu::Setting id, float value);

} // namespace bvr::b1r::button_prompts
