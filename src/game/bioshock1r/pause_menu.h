// BioShock 1: our own pause menu, on the F10 panel (issue #80). Off by default (F10 > HUD & Menus > VR pause menu);
// off, the Menu button opens the game's own pause menu as before. The world is paused by menu_pause, as for F10.
#pragma once

namespace bvr::input {
struct PadOverride;
}

namespace bvr::b1r::pause_menu {

bool enabled();
void set_enabled(bool on);

// Once per CalcView, game thread, after menu_pause. `gameplay`: the player has control and no game menu is up.
void tick(void* pc, bool gameplay);

// The pad filter (XInput thread): Menu opens and closes the page; while it is up the game gets no input. True = `pad`
// changed, and the caller leaves it alone from here.
bool filter_pad(bvr::input::PadOverride* pad);

// Present thread. False = the page is not the one up: draw the settings.
bool draw();

} // namespace bvr::b1r::pause_menu
