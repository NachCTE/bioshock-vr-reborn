#pragma once
#include "menu_model.h"

namespace bvr::b2r::menu {
// Binds the catalogue to BS2's live modules. Values persist through the existing
// vrpreset.ini save (camera::save_preset); the menu's own text size and options
// level go to f10.ini in the BS2 data dir.
Backend& live_backend();
} // namespace bvr::b2r::menu
