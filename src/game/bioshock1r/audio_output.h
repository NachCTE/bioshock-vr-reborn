#pragma once

namespace bvr::b1r::audio_output {

// The game's sound and its films go to the headset's own output once the runtime has named it
// (core/vr/headset_audio.h). Without one, or without the hooks, they play on Windows' default output as before.
void install();

}
