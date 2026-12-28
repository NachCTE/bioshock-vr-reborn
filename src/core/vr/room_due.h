// When the room snapshot takes an eye image (openxr_runtime.cpp room_snapshot_splat), by the time since the last one it
// took. A game whose adapter keeps the hands out of it (set_room_waits_for_depth) hands their mask over with the
// image's depth, and an image without depth is passed over - but not for ever: a room with hands in it is better than
// none. Pure logic: tools/tests/room-due-tests.cpp.
#pragma once

#include <cstdint>

namespace bvr::vr::room_due {

constexpr uint64_t kEveryMs = 100;
constexpr uint64_t kAheadMs = 25;  // the adapter starts on the depth this long before: it needs a whole frame of it
constexpr uint64_t kWaitMs = 1000; // an image without depth is taken after this long

constexpr bool wants_depth(uint64_t sinceMs) { return sinceMs + kAheadMs >= kEveryMs; }

// `hudInImage`: the HUD, a fade or a film is drawn into the image, which then is no picture of the room.
constexpr bool take(uint64_t sinceMs, bool waitsForDepth, bool hasDepth, bool hudInImage = false) {
    return !hudInImage && sinceMs >= kEveryMs && (!waitsForDepth || hasDepth || sinceMs >= kEveryMs + kWaitMs);
}

}
