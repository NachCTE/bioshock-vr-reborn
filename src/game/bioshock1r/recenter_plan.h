#pragma once
#include <cstdint>

namespace bvr::b1r::camera {

struct RecenterPlan {
    bool take = false;   // the head's place and yaw become the reference
    bool height = false; // its height too; otherwise the reference keeps the one it has
};

// When the camera takes the head as its reference, and whether with the height. Standing play keeps the height, so that a
// recenter in a crouch does not raise the camera. A kept height means nothing once the runtime has moved LOCAL, nor does
// the rest of the reference, so that takes all of it.
class RecenterPlanner {
public:
    // `space` is HeadPose::space; 0 = not a live pose, which never counts as a move.
    RecenterPlan plan(uint32_t space, bool requested, bool have, bool standing, bool heightPending) {
        const bool moved = have && space && space_ && space != space_;
        if (space) space_ = space;
        RecenterPlan p;
        p.take = requested || !have || moved;
        p.height = p.take && (!have || moved || !standing || heightPending);
        return p;
    }

private:
    uint32_t space_ = 0;
};

} // namespace bvr::b1r::camera
