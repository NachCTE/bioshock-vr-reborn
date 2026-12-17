// BioShock 1: the main menu over the live lighthouse level instead of its 16:9 movie (2026-12-13).
//
// The game shows its menu on the empty map Entry, over a looping movie. This opens 0-Lighthouse as soon as that menu
// is up, stops the level's own scripts (the plane-crash intro), puts the menu back on top without the movie, and holds
// the camera at a fixed place by the lighthouse. Leaving the menu loads a level as it always did. ENGINE_NOTES "The main
// menu over the live lighthouse".
//
// Off by default (F10 Display > Main menu, or `vrmenuscene on|off`; menu-settings.ini): while off, the menu is the
// stock one and nothing here acts. The level stays in memory under the menu, and the next load then holds two maps.
//
// Game thread (the CalcView hook), but for active() and enabled().

#pragma once

#include "core/hooks/pattern_scan.h"
#include "game/shared/ue_math.h"

namespace bvr::b1r::menu_scene {

void install(const bvr::pattern_scan::ProcessImage& image);

// The player's setting. On at the main menu loads the scene at once; off leaves a scene already up until the menu is left.
void set_enabled(bool on);
bool enabled();

// Once per CalcView, after screens::on_calcview (it needs the map and the top movie).
void on_calcview(void* pc, void* viewActor);

// The scene is up: the menu rides the HUD panel over the live world.
bool active();
// ...and the menu shows its main list, not one of its pages.
bool main_list();
// The scene has its menu. It comes a moment after the scene itself.
bool menu_up();
// ...and that menu's picture is whole. Its first frames are not.
bool menu_complete();
// The menu is fading out (Continue, New Game: Fadeout.swf on top). The fade covers the whole view, through the comfort
// veil, instead of the flat screen; 0 clear .. 1 black.
bool fading_out();
float fade_level();
// Game thread, after every step of the top movie.
void on_movie_advanced(void* movie);

// The fixed camera in place of the player's, while the scene is up.
void override_camera(FVector* loc, FRotator* rot);

// "vrmenuscene on | off | cam <x> <y> <z> <pitch deg> <yaw deg> | status"; on and off are saved like the F10 toggle
void handle_command(const char* args);

} // namespace bvr::b1r::menu_scene
