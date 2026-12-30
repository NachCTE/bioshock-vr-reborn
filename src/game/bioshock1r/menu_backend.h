#pragma once
#include "menu_model.h"

struct ID3D11Device;

namespace bvr::b1r::menu {
Backend& live_backend();
// The game's device, from the adapter's initSettingsUi (the Controls tab's controller preview draws with it).
void set_device(ID3D11Device* device);
// Boot, before anything reads a setting: applies the restore chosen in F10 (config_files.h).
void apply_pending_settings();
// Initial loading and all mutations occur on the game/control thread.
void load_preferences();
void reapply_preferences();
void tick();
// Called after the existing weapon profile has applied, never before it.
void profile_changed(const char* key, int hand);
} // namespace bvr::b1r::menu
