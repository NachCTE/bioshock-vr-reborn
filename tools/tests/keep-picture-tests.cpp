// keep-picture-tests.cpp - the presents the flat-screen switch does not capture (core/vr/keep_picture.h). Run with
// tools/host-test.ps1 keep-picture.
#include "core/vr/keep_picture.h"

#include <cstdio>

using bvr::vr::KeepPicture;

namespace {

int g_checks = 0;
int g_failed = 0;

bool same(bool got, bool want) { return got == want; }

void check(const char* what, bool got, bool want) {
    ++g_checks;
    if (same(got, want)) return;
    ++g_failed;
    std::printf("FAIL %s: keep %d, want %d\n", what, got, want);
}

constexpr uint64_t kStep = 11; // one present at 90 Hz
constexpr uint64_t kMax = KeepPicture::kMaxMs;
constexpr int kMin = KeepPicture::kMinPresents;

// A game whose view is up and captured.
KeepPicture in_view() {
    KeepPicture k;
    k.captured();
    k.update(false, false, false, 0);
    return k;
}

// The flat screen is up and shows a board.
KeepPicture on_board() {
    KeepPicture k = in_view();
    k.update(true, true, false, 0);
    return k;
}

void no_picture_yet() {
    // A save load: the loading screen is the first thing the mod sees.
    KeepPicture k;
    for (int i = 0; i < 5; ++i) check("board before the first capture", k.update(false, true, false, i * kStep), false);
    k.captured();
    check("board after the first capture", k.update(false, true, false, 5 * kStep), true);
    // A session restart or a resize destroys the swapchains, also in the middle of a wait.
    k.lost();
    check("board after the swapchains went", k.update(false, true, false, 6 * kStep), false);
    KeepPicture s = on_board();
    s.lost();
    check("world on the screen after the swapchains went", s.update(true, false, false, kStep), false);
}

void opening() {
    KeepPicture k = in_view();
    check("world in the view", k.update(false, false, false, 10), false);
    for (int i = 0; i < 6; ++i) check("board while the view is up", k.update(false, true, false, 20 + i * kStep), true);
    check("board once the screen is up", k.update(true, true, false, 90), false);
}

void closing() {
    KeepPicture k = on_board();
    for (int i = 1; i < 4; ++i) check("world while the screen is up", k.update(true, false, false, i * kStep), true);
    check("world once the view is back", k.update(false, false, false, 4 * kStep), false);
    // Only a board is kept: the screen of a scripted camera or a letterbox shows the world itself.
    KeepPicture w = in_view();
    check("screen that never showed a board", w.update(true, false, false, kStep), false);
}

void time_limit() {
    // Measured from the first kept present, so a slow load before it does not use the time up.
    KeepPicture in = in_view();
    const uint64_t t = 5000;
    for (int i = 0; i < kMin; ++i) check("opening, first presents after a hitch", in.update(false, true, false, t), true);
    check("opening, just inside the limit", in.update(false, true, false, t + kMax - 1), true);
    check("opening, at the limit", in.update(false, true, false, t + kMax), false);
    check("opening, stays released", in.update(false, true, false, t + kMax + kStep), false);
    in.update(false, false, false, t + 2 * kMax);
    check("opening, a later board gets the full time", in.update(false, true, false, t + 3 * kMax), true);

    KeepPicture out = on_board();
    for (int i = 0; i < kMin; ++i) check("closing, first presents after a hitch", out.update(true, false, false, t), true);
    check("closing, just inside the limit", out.update(true, false, false, t + kMax - 1), true);
    check("closing, at the limit", out.update(true, false, false, t + kMax), false);
    out.update(true, false, true, t + kMax + kStep); // pause and back: the board is long gone from the screen
    check("closing, not started over by a pause", out.update(true, false, false, t + kMax + 2 * kStep), false);
}

void slow_presents() {
    // A load can take longer than the limit over the switch's own presents.
    KeepPicture k = in_view();
    for (int i = 0; i < kMin; ++i) check("slow present of the switch", k.update(false, true, false, i * kMax), true);
    check("slow present after the switch", k.update(false, true, false, kMin * kMax), false);
}

void pause() {
    KeepPicture k = on_board();
    check("pause screen after a board", k.update(true, false, true, kStep), false);
    check("the world behind it", k.update(true, false, false, 2 * kStep), false);
}

} // namespace

int main() {
    no_picture_yet();
    opening();
    closing();
    time_limit();
    slow_presents();
    pause();

    // Negative control: the comparison above must be able to fail.
    ++g_checks;
    if (same(in_view().update(false, true, false, kStep), false)) {
        std::printf("FAIL negative control: a kept present compared equal to a captured one\n");
        ++g_failed;
    }

    std::printf("keep-picture: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
