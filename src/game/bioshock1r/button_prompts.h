#pragma once
// 2026-12-11: YOUR BUTTONS, IN THE CONTROLS MENU AND IN THE GAME'S PROMPTS.
//
// F10 Controls > Buttons: what each Touch button (A, B, X, Y, the left stick click) does in the game - one of the
// game's pad actions (ENGINE_NOTES "Input bindings": A use, B first aid, X reload / hack / EVE, Y jump, LS crouch,
// RS zoom). It changes the XInput bit the core sends for that button (bvr::input::set_pad_button_bit).
//
// The prompts: the game writes its pad prompts with an image tag per button - `Press <img src=Button_X> to LOAD your
// weapon.` (TrainingMessageManager's Text; SubstituteKeyMappingTags for the rest) - and hands the text to its Flash
// movies through the call wheel_state.cpp already hooks. rewrite() turns each tag into the Touch control that sends
// that pad button: a face button keeps the game's own glyph, with the Touch letter (Touch and Xbox share A/B/X/Y);
// grips, triggers and sticks become a text label. F10 Controls > Buttons > "Show your buttons in prompts".
#include "menu_model.h"

#include <cstdint>

namespace bvr::b1r::button_prompts {

// The Flash call hook (wheel_state.cpp, the game thread): the call's format and its argument dwords, rewritten in place
// when a string argument holds a button tag (the new strings live in this module's buffers until the next call).
// False when nothing changed.
bool rewrite(const char* fmt, uint32_t* args, int count);

float menu_read(menu::Setting id); // NaN = not this module's
bool menu_write(menu::Setting id, float value);

} // namespace bvr::b1r::button_prompts
