// The headset's sound output among the outputs a game can open. Pure logic: tools/tests/audio-endpoint-tests.cpp.
#pragma once

#include <windows.h>
#include <objbase.h>

#include <cwchar>

namespace bvr::vr::audio_endpoint {

// A runtime names an output by its Windows endpoint id, "{0.0.0.00000000}.{guid}". FMOD and DirectSound list the same
// output by the guid alone.
inline bool guid_of(const wchar_t* id, GUID& out) {
    const wchar_t* brace = id ? wcsrchr(id, L'{') : nullptr;
    return brace && SUCCEEDED(CLSIDFromString(brace, &out));
}

// The driver whose guid is `want`, or `fallback` when the list does not have it. `guidOf(i, guid)`: false if unreadable.
template <class GuidOf>
int pick(int count, const GUID& want, int fallback, GuidOf guidOf) {
    for (int i = 0; i < count; ++i) {
        GUID g{};
        if (guidOf(i, g) && IsEqualGUID(g, want)) return i;
    }
    return fallback;
}

}
