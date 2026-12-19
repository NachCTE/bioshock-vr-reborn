#include "menu_version.h"
#include "bvr_version.h" // generated: BVR_VERSION
#include "core/util/log.h"

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cstring>

namespace bvr::b1r::menu_version {

const wchar_t* rewrite(const char* method, const char* fmt, const wchar_t* text) {
    if (!method || strcmp(method, "SetVersionText") != 0 || !text) return nullptr;
    // The UnrealScript call passes one wide string; anything else is a build this was not read on.
    if (!fmt || strcmp(fmt, "%ls") != 0) {
        BVR_LOG("[menuver] SetVersionText with format \"%s\" - left as the game sent it", fmt ? fmt : "(null)");
        return nullptr;
    }
    // The game's text ends in a line break ("Version 1.0.29852\n"). Ours goes on the same line, before that break: the
    // headset view shows only the end of each line there, so a line of its own would lose its version number.
    static wchar_t s_text[256];
    _snwprintf_s(s_text, _TRUNCATE, L"%ls", text);
    size_t n = wcslen(s_text);
    while (n && (s_text[n - 1] == L'\n' || s_text[n - 1] == L'\r' || s_text[n - 1] == L' ')) s_text[--n] = 0;
    _snwprintf_s(s_text + n, _countof(s_text) - n, _TRUNCATE, L"   VR mod %hs\n", BVR_VERSION);
    BVR_LOG("[menuver] the menu's version line ends in VR mod %s", BVR_VERSION);
    return s_text;
}

} // namespace bvr::b1r::menu_version
