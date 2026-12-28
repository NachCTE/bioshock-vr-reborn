#pragma once
// Which presents of a stereo pair go without an XR frame.
//
// Both eyes of a pair share one frame, and the left one opens it. While the session is not focused a present waits for
// that frame only briefly. When the left one gave up, the right one took the frame alone, and at 30 frames a second that
// came out the same for every pair: the left eye kept one old picture for seconds.
// Tested by tools/tests/pair-drop-tests.cpp.

namespace bvr::vr {

class PairDrop {
public:
    // Asked before a present waits for a frame. True = it goes without one, because the other eye of its pair did.
    bool skip() {
        skipped_ = next_;
        next_ = false;
        return skipped_;
    }
    // A present went without a frame. eye: -1 left, +1 right, 0 not a stereo one.
    // One skipped here asks for no other, so presents that are all left ones still get their frames.
    void no_frame(int eye) {
        next_ = eye < 0 && !skipped_;
        skipped_ = false;
    }

private:
    bool next_ = false, skipped_ = false;
};

} // namespace bvr::vr
