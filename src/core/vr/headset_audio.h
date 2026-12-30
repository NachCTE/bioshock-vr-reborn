// The Windows sound output that belongs to the headset, as the VR runtime names it. An adapter opens the game's sound
// on it; Windows' own default output stays what the player chose.
#pragma once

#include <guiddef.h>

#include <string>

namespace bvr::vr::headset_audio {

// SteamVR's OpenXR does not name the output, its OpenVR does. Connects to a running SteamVR and leaves it again, so
// call it before the OpenXR instance exists: both live in the same vrclient.dll. Empty when SteamVR does not answer.
std::wstring ask_steamvr();

// The runtime's answer, an endpoint id. The first one that parses is kept for the whole run.
void offer(const wchar_t* endpointId, const char* source);

// Any thread. False until the runtime has named an output.
bool endpoint(GUID& out);

}
