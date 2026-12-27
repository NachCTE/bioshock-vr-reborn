#pragma once
// How far the left eye's swapchain is ahead of the right one in their ring of images.
//
// Each release moves an eye one image on. A stereo frame releases both, but a flat frame (a menu, a load) goes through
// the left one alone, so the two rings drift apart and stay apart until the swapchains are rebuilt.
#include <cstdint>

namespace bvr::vr {

struct EyeStep {
    uint32_t lead = 0; // left's image index minus right's, modulo the ring

    void released(int eye, uint32_t images) {
        if (images) lead = (lead + (eye == 0 ? 1 : images - 1)) % images;
    }
    // Asked when the left eye of a frame is released and the right one is about to be written:
    // does the right ring need an extra turn first? `apart` holds the rings that far apart on purpose (a test).
    bool right_needs_turn(uint32_t images, uint32_t apart = 0) const {
        return images > 1 && lead % images != (1 + apart) % images;
    }
};

} // namespace bvr::vr
