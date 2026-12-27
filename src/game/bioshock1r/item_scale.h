#pragma once
// The size of the world's pickups (money, audio diaries, ammo, food, weapons): their authored meshes
// are oversized for a flat screen (an audio diary is 56 UU long, 56 cm at 100 UU per metre).
// Weapons larger than the one in the player's hand take its length: item_size.h lists them.

namespace bvr::b1r::item_scale {

void set(float scale); // 1.0 = the game's own size
float get();
void set_enabled(bool on); // off: nothing is written, and what was written goes back to the game's size once
bool enabled();
void tick();      // game thread, every CalcView; sweeps the level four times a second
void log_items(); // game thread; logs every pickup's class and DrawScale

} // namespace bvr::b1r::item_scale
