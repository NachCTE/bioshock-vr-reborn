#pragma once
#include <cstdint>

namespace bvr::vr {

// Counts the runtime's moves of the LOCAL space (XrEventDataReferenceSpaceChangePending). Poses located on the two sides
// of a move do not compare: Virtual Desktop starts a session with LOCAL on the floor and puts it on the head half a
// second later (issue #190). The event says from which display time on the poses are in the moved space.
class LocalMoves {
public:
    void pending(int64_t changeTime) {
        changeTime_ = changeTime;
        pending_ = true;
    }

    // The number of the space a pose located for this display time is in, from 1.
    uint32_t locate(int64_t displayTime) {
        if (pending_ && displayTime >= changeTime_) {
            pending_ = false;
            ++space_;
        }
        return space_;
    }

private:
    int64_t changeTime_ = 0;
    uint32_t space_ = 1;
    bool pending_ = false;
};

} // namespace bvr::vr
