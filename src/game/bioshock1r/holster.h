#pragma once

#include "core/input/xinput_bridge.h"

// The shoulder holster (issue #74, first step): the weapon goes over the shoulder of the hand that holds it. With
// that hand behind the head, a squeeze and release of its grip puts the gun away (hidden, the trigger kept from the
// game); a squeeze there again takes it back. Off by default; F10 > Controls > Holster.
namespace bvr::b1r::holster {

// XInput thread, in the pad override chain before the grabs: claims a weapon-hand squeeze that starts in the zone
// and keeps the weapon trigger from the game while the gun is away. True when it changed the pad.
bool pad(bvr::input::PadOverride* pad);
// Game thread, once per CalcView: hides or shows the gun. `gameplay` false (a menu panel up, a scripted scene, no
// VR drive) shows it again and forgets the holster: the game's own state wins.
void tick(bool gameplay);
bool holstered();
bool enabled();
void set_enabled(bool on);
void handle_command(const char* args); // vrholster on|off|status

} // namespace bvr::b1r::holster
