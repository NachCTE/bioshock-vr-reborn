#pragma once

// The comfort vignette (issue #73): while the player walks or turns with a stick, a head-locked black ring narrows
// the view (core's set_comfort_vignette). Off by default; F10 > Comfort has the toggle and its strength.
namespace bvr::b1r::comfort_vignette {

// Game thread, once per gameplay CalcView. `active` false (a menu panel up, the game owns the view) opens it.
void tick(bool active);
bool enabled();
void set_enabled(bool on);
float strength();            // 0..1, how far the ring closes at full stick
void set_strength(float s);
void handle_command(const char* args); // vrvignette on|off|<strength>|status

} // namespace bvr::b1r::comfort_vignette
