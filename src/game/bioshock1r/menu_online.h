#pragma once
// BS1: the main menu without 2K's online services (the Legacy Edition's "DNA": news, boot messages, account link).
// The title page makes the game connect to 2K. With F10 Display > Main menu > Turn off 2K services on, that
// connection fails at once, and the game goes on as it does without one: no "connecting" box, no news panel, no
// messages before the menu. The movie shows the account status by itself, so that clip is hidden.
// ENGINE_NOTES docs/bioshock1/engine/hud-and-flash.md "The main menu's 2K services".

#include "core/hooks/pattern_scan.h"

namespace bvr::b1r::menu_online {

bool install(const bvr::pattern_scan::ProcessImage& image);
// Any thread. The game's first try to connect decides for the whole run, so a change shows at the next start.
void set_off(bool on);
bool off();
// Game thread, after every step of the top movie.
void on_movie_advanced(void* movie);

} // namespace bvr::b1r::menu_online
