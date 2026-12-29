#pragma once
// Whose view orders the texture streaming. The game works the order out at the end of every scene build, and Stereo
// builds the scene twice a frame. One pass a frame is enough, as in the flat game, but always the same eye would leave
// the textures that only the other one sees blurred. So the eyes take turns, a frame each.
//
// Pure: `first` and `second` say whether that build of the frame runs the pass.

namespace bvr::b1r {

class TextureOrderTurn {
public:
    bool first() {
        // A frame may turn out to have no second build (a load, a scripted scene), so the first gives its pass away
        // once at most, until a second build comes again.
        const bool give = secondsTurn_;
        secondsTurn_ = false;
        secondRuns_ = give;
        return !give;
    }
    bool second() {
        const bool run = secondRuns_;
        secondRuns_ = false;
        if (!run) secondsTurn_ = true;
        return run;
    }

private:
    bool secondsTurn_ = false; // the next frame's pass belongs to its second build
    bool secondRuns_ = false;  // this frame's first build left the pass to the second
};

} // namespace bvr::b1r
