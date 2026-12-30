// When the reentry watchdog may turn stereo back on after it took a slow load for a deadlock and turned it off.
#pragma once

namespace bvr::b1r {

// One step for each watchdog sample (100 ms). A wedged pipeline moves nothing at all, so frames that keep coming
// are the whole proof. They may come slower than the samples do (about 7 a second while the headset is off), and
// the game thread is inside a hooked call in nearly every sample then, because Present waits for the headset in it.
struct StereoRearm {
    static constexpr int kMovedTicks = 5;  // samples that saw a new build or a new present
    static constexpr int kStillTicks = 12; // the stall that turns stereo off (1.2 s) starts the count again

    int moved = 0, still = 0;

    void reset() { moved = still = 0; }

    bool step(bool moving) {
        if (!moving) {
            if (++still >= kStillTicks) reset();
            return false;
        }
        still = 0;
        if (++moved < kMovedTicks) return false;
        reset();
        return true;
    }
};

} // namespace bvr::b1r
