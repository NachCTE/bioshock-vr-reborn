#pragma once
// BS1: the menu's version line also names the VR mod's version (issue #134).
// The game fills that line with one call by name, SetVersionText, into the Pause movie
// (FlashGUIController.GetVersionInformation: the localized "Version" plus the native
// GetVersionNumber). wheel_state's hook on the movie call routine owns the only detour
// there, so it asks this file for the text to pass instead.
// ENGINE_NOTES docs/bioshock1/engine/hud-and-flash.md "The version line in the menu".

namespace bvr::b1r::menu_version {

// The text to pass in place of `text` (the call's first argument), or nullptr to keep the
// call as it is. Game thread only; the result lives until the next call.
const wchar_t* rewrite(const char* method, const char* fmt, const wchar_t* text);

} // namespace bvr::b1r::menu_version
