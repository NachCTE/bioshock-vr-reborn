// The switch between the view and the flat screen waits for a few presents. A present of that wait belongs to the other
// side of it already: a full-screen board while the view is still up, or the world while the screen is. It is not
// captured, so what was shown stays. This is the decision, one call per present, with no engine or OpenXR reads.
// Tested by tools/tests/keep-picture-tests.cpp.
#pragma once

#include <cstdint>

namespace bvr::vr {

class KeepPicture {
public:
    // Over when both are: hud::screen_only's three intervals, the switch's own three and the one that leaves the screen
    // take seven presents, however slow a load makes them. Bounded both ways: a load can leave CalcView stale on the first
    // frames after a screen, and a scripted camera can leave it so for good, which the screen then has to show.
    static constexpr uint64_t kMaxMs = 1000;
    static constexpr int kMinPresents = 8;

    // The first eye swapchain released an image. Before that there is nothing to keep, and a layer on a swapchain that
    // never released one fails xrEndFrame and takes the session down.
    void captured() { hasPicture_ = true; }
    // The swapchains are gone, and the pictures with them.
    void lost() { hasPicture_ = false; }

    // screenUp: the flat screen is shown now. board: this present is a full-screen board. paused: the game is in a pause
    // screen, which draws over the world and is shown at once. True = keep the last picture.
    bool update(bool screenUp, bool board, bool paused, uint64_t nowMs) {
        if (!screenUp || board) boardUp_ = screenUp;
        const bool want = hasPicture_ && (screenUp ? !board && !paused && boardUp_ : board);
        if (!want) keeping_ = false;
        else if (!keeping_) { keeping_ = true; sinceMs_ = nowMs; presents_ = 0; }
        const bool keep = want && (presents_ < kMinPresents || nowMs - sinceMs_ < kMaxMs);
        if (keep && presents_ < kMinPresents) ++presents_;
        if (!board && !keep) boardUp_ = false; // the screen shows something else from here on
        return keep;
    }

private:
    bool hasPicture_ = false;
    bool boardUp_ = false; // the flat screen's last picture is a full-screen board
    bool keeping_ = false;
    uint64_t sinceMs_ = 0;
    int presents_ = 0;
};

} // namespace bvr::vr
