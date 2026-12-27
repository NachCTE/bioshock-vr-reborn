// eye-step-tests.cpp - host tests for src/core/vr/eye_step.h, which keeps the two eyes' swapchains on the same image.
// Run `.\tools\host-test.ps1 eye-step`.
//
// What has to hold:
//   drift    - flat frames alone do put the rings apart (the control: without the extra turn they stay apart)
//   catch up - after any number of flat frames the rings meet again within images - 1 stereo frames, and stay
//   quiet    - rings already in step never get an extra turn
//   apart    - the test offset holds the rings exactly that far apart, and clearing it brings them back
#include "core/vr/eye_step.h"

#include <cstdint>
#include <cstdio>

static int g_checks = 0, g_fails = 0;
static void same(uint32_t got, uint32_t want, const char* what, uint32_t images, uint32_t flat) {
    ++g_checks;
    if (got != want) {
        ++g_fails;
        printf("  FAIL %s: got %u, want %u (%u images, %u flat frames)\n", what, got, want, images, flat);
    }
}

struct Rings { // two real rings, counted apart from the class under test
    uint32_t images, index[2] = {0, 0}, extra = 0;
    bvr::vr::EyeStep step;
    void release(int eye) { index[eye] = (index[eye] + 1) % images; step.released(eye, images); }
    void flat() { release(0); }
    void stereo(bool fix, uint32_t apart = 0) {
        release(0);
        if (fix && step.right_needs_turn(images, apart)) { release(1); ++extra; } // one a frame, as the runtime does
        release(1);
    }
    uint32_t gap() const { return (index[0] + images - index[1]) % images; }
};

int main() {
    for (uint32_t images = 1; images <= 4; ++images)
        for (uint32_t flat = 0; flat < 9; ++flat) {
            Rings off{images}, on{images};
            for (uint32_t i = 0; i < flat; ++i) { off.flat(); on.flat(); }
            for (int i = 0; i < 50; ++i) off.stereo(false);
            same(off.gap(), flat % images, "drift without the extra turn", images, flat);

            for (uint32_t i = 0; i + 1 < images; ++i) on.stereo(true);
            same(on.gap(), 0, "in step again", images, flat);
            same(on.extra, flat % images, "extra turns", images, flat);
            for (int i = 0; i < 50; ++i) on.stereo(true);
            same(on.gap(), 0, "stays in step", images, flat);
            same(on.extra, flat % images, "no more extra turns", images, flat);

            for (uint32_t apart = 0; apart < images; ++apart) {
                for (int i = 0; i < 8; ++i) on.stereo(true, apart);
                same(on.gap(), apart, "held apart", images, flat);
                for (int i = 0; i < 8; ++i) on.stereo(true);
                same(on.gap(), 0, "back in step", images, flat);
            }
        }
    printf("eye-step: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
