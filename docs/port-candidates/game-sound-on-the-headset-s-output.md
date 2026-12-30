# Game sound on the headset's own output (2026-12-30)

Kind: a core value only BS1 reads; BS2 and Infinite keep Windows' default output.

**Opt-in line:** `bvr::vr::headset_audio::endpoint(guid)`, applied where the game opens its sound device
(`bioshock1r/audio_output.cpp` for FMOD and Bink)

**Core default:** the runtime is asked for the output in every game; nothing uses the answer until an adapter does

**What it does:** The game's sound and films play on the output the VR runtime names for the headset, and Windows'
default output stays what the player chose. Without an answer the game plays on the default output.

**Why it might not transfer:** BS2 has to be checked for the same `fmodex.dll` calls and for how it opens the films'
DirectSound device. Infinite is a different engine, and its sound device has not been looked at.
