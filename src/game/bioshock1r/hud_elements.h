#pragma once
// BS1 HUD elements (the BS1 HUD overhaul, 2026-10-15): the Dishonored VR mod's
// per-element HUD on BioShock's own pieces. The gameswf HUD is still captured
// whole into one target (core/gfx/hud_capture); this module names the pieces
// of that capture by rectangle and gives each its own anchor - the window (the
// head-locked panel, the default and the old picture), hidden, the world, or
// either hand. The split runs on the HUD swapchain image (core's
// set_hud_elements_provider): no per-draw work, no extra capture targets.
//
// The pieces and where the game puts them come from the HUD movie itself
// (HUDPC.swf's ActionScript and placements, sharedlibrary.swf's art):
// docs/bioshock1/ENGINE_NOTES.md "The HUD's pieces".

#include "menu_model.h"

namespace bvr::b1r::hud_elements {

// The HUD and the menus are drawn for a 4:3 screen and stretched over a frame narrower than that.
inline constexpr float kUiAspect = 4.0f / 3.0f;

void init();                   // registers the provider, reads hud-elements.ini
float menu_read(menu::Setting id, int hand = 0);   // NaN = not this module's setting
bool menu_write(menu::Setting id, int hand, float value);
void draw_panel();             // F10 HUD & Menus tab: rectangles, dump, park (render thread)

// Game-thread state the pieces follow.
void set_plasmid_in_hand(bool plasmid);   // aim.cpp, on every held-item change
// The Menus rows: does this screens::PanelKind ride the HUD instead of the flat
// screen? camera.cpp asks before publishing a UI pause, then says which one rides.
bool screen_rides(int panelKind);
void set_riding_screen(int panelKind);    // 0 = none
void set_photo_card(bool up);
bool photo_card_up(); // the grading card stands in the world: the hands are not drawn, they would cover it
void note_hud_call(const char* method);   // wheel_state's HUD movie call routine: the boss fight's needle meter (#203)
void note_hud_hands(bool plasmid);        // the same routine: SetActiveHands, which of the two the slot shows
void keep_ammo_with_gun(void* gameHands); // bones.cpp, every tick after the second hands
// camera.cpp, every CalcView: the needle meter is hidden while a wheel is up. Its vials reach into the wheel's
// rectangles, and went to the hand with it. `pc` tells a new world, which starts without the meter.
void keep_needles_off_wheel(void* pc, bool wheelOpen);
void on_movie_advanced(void* movie);       // menu_pointer.cpp, after the top movie's step: what the HUD shows now
void set_full_view(bool on);               // the menu's fade: the whole capture over the whole view (#71)
void set_view_fade(bool on);               // a fade during play: it alone over the whole view, without the HUD
bool world_screen_up();                   // a menu or the grading card is a screen in the world now             // 2026-12-16: the research photo's grading card, shown in the world
bool menu_over_hands();                   // a menu rides the HUD now, over the live world and the game's hands
bool controllers_in_menus();              // F10 HUD & Menus > Menus > Hands or controllers: the controllers, not the hands
bool hide_backdrop();                     // F10 HUD & Menus > Menus > Hide the blurred backdrop

} // namespace bvr::b1r::hud_elements
