// BioShock 1: start straight in a saved game or a level, without the main menu (2026-12-13). For testing.
//
//   -loadsave           the newest saved game
//   -loadsave=<name>    that one: its file name, without .bsb
//   -loadmap=<name>     a level from its start, for example 1-Medical
//
// Add the game's own -nointro to skip the logo movies as well.

#pragma once

namespace bvr::b1r::quick_boot {

// Once per CalcView, game thread. True until the requested level is up: the main menu's scene stays out of the way.
bool on_calcview();

} // namespace bvr::b1r::quick_boot
