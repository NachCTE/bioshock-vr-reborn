#pragma once

#include "core/input/xinput_bridge.h"

// The holsters (issue #74). The weapon hand's grip, squeezed in a holster zone, is the holster's and never the
// game's (it would open the weapon wheel):
// - over the shoulder of the weapon hand, behind the head: any weapon but the wrench and the pistol. A squeeze let go
//   there puts it away (hidden, the trigger kept from the game); a squeeze there again takes it back.
// - the hips at the belt (its height below the eyes is an F10 slider): the wrench on the plasmid hand's side, the
//   pistol on the weapon hand's (left-handed play swaps them with the hands). A squeeze let go there with that
//   weapon puts it away the same way; a squeeze there otherwise takes it out, through the wheel's own pick.
// The other hand can take the gun off the shoulder too: it then holds it (the roles swap, as for the grab).
// Off by default; F10 > Controls > Holster.
namespace bvr::b1r::holster {

// XInput thread, in the pad override chain before the grabs: claims a weapon-hand squeeze that starts in a zone and
// keeps the weapon trigger from the game while the gun is away. True when it changed the pad.
bool pad(bvr::input::PadOverride* pad);
// Game thread, once per CalcView: acts on the squeezes, hides or shows the gun. `gameplay` false (a menu panel up, a
// scripted scene, no VR drive) shows it again and forgets the holster: the game's own state wins.
void tick(bool gameplay);
// The game thread: the weapon wheel picked a weapon, which takes it out even if it is the one put away.
void wheel_picked();
bool holstered();
bool enabled();
void set_enabled(bool on);
float belt_cm();              // the belt below the eyes
void set_belt_cm(float cm);
void handle_command(const char* args); // vrholster on|off|belt <cm>|status

} // namespace bvr::b1r::holster
