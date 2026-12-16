// BioShock 1: the BIOSHOCK plate for the main menu's live scene (menu_scene.h), cut at run time out of the first frame
// of the player's own menu movie with the game's own Bink library. The plate exists nowhere else in the game.

#pragma once

#include <cstdint>

namespace bvr::b1r::menu_logo {

// The plate's box in the 1920x1080 movie.
constexpr uint32_t kX = 462, kY = 188, kWidth = 1000, kHeight = 350;

// Game thread, before the scene shows. Decodes once (about 15 ms); false when there is no plate to show.
bool load();

// Render thread. kWidth x kHeight, premultiplied, in the channel order asked for. Null = no plate.
const uint32_t* pixels(bool bgra);

} // namespace bvr::b1r::menu_logo
