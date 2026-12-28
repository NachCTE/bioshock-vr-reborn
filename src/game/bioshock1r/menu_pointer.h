// BioShock 1: the game's own menus by controller: a beam to the menu's picture is its mouse, the trigger its button.
//
// The engine hands the top Flash movie the mouse on every frame, from three fields of the movie. The pointer fills those
// and leaves the engine's choice between pad and mouse alone, so the menus keep their pad prompts and the stick still
// works. ENGINE_NOTES "The menus' mouse".
#pragma once
#include "core/hooks/pattern_scan.h"
#include "core/input/xinput_bridge.h"

namespace bvr::b1r::menu_pointer {

void install(const bvr::pattern_scan::ProcessImage& image);

// The pad filter: while the beam is on a menu the triggers click it and do not reach the game. True = `pad` changed.
bool filter_pad(bvr::input::PadOverride* pad);

// The page PausePC.swf showed after its last step, from 0. -1: another movie is up, or the page cannot be read.
int page();

} // namespace bvr::b1r::menu_pointer
