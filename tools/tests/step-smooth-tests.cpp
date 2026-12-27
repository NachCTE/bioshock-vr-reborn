// The camera's height on stairs (src/game/bioshock1r/step_smooth.h): a stair is spread over several frames, and every
// other change of height reaches the camera in its own frame.
#include "game/bioshock1r/step_smooth.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using bvr::b1r::StepSample;
using bvr::b1r::StepSmoother;

static int g_failed = 0;
static void check(bool ok, const char* what, float got, float want) {
    if (ok) return;
    ++g_failed;
    printf("FAIL %s: got %.3f, want %.3f\n", what, got, want);
}

static int s_pawn, s_otherPawn, s_floor, s_lift;

struct Walk {
    StepSmoother smoother;
    StepSample at;
    float dt = 1.0f / 90.0f;
    Walk() {
        at.pawn = &s_pawn;
        at.base = &s_floor;
        at.walking = true;
        frame();
    }
    // One frame; returns the camera's height.
    float frame() {
        smoother.advance(dt);
        smoother.sample(at);
        return at.feetZ + smoother.offset();
    }
};

// Five stairs of 18 UU, one each 0.25 s; the largest height change in one frame.
static float stairs(float hz, float dir, bool smooth, float* end) {
    Walk w;
    w.dt = 1.0f / hz;
    float last = 0.0f, worst = 0.0f, t = 0.0f;
    int done = 0;
    for (int i = 0; i < static_cast<int>(hz * 2.5f); ++i) {
        t += w.dt;
        if (done < 5 && t >= 0.25f * static_cast<float>(done + 1)) {
            w.at.feetZ += 18.0f * dir;
            ++done;
        }
        const float z = smooth ? w.frame() : w.at.feetZ;
        worst = std::fmax(worst, std::fabs(z - last));
        last = z;
    }
    *end = last;
    return worst;
}

// The camera in the frame where `change` was made, against the feet: 0 when it passed straight through.
template <class F> static float lag_after(F change) {
    Walk w;
    for (int i = 0; i < 20; ++i) w.frame();
    change(w);
    w.frame();
    return std::fabs(w.smoother.offset());
}

int main() {
    for (float dir : {1.0f, -1.0f})
        for (float hz : {45.0f, 90.0f, 120.0f}) {
            float end = 0.0f;
            const float worst = stairs(hz, dir, true, &end);
            check(worst < 6.0f * 60.0f / hz + 0.5f, "a stair in one frame", worst, 6.0f * 60.0f / hz + 0.5f);
            check(std::fabs(end - 90.0f * dir) < 0.05f, "the height after the stairs", end, 90.0f * dir);
        }

    // The same time at another frame rate gives the same height.
    float z[2];
    int n = 0;
    for (int hz : {40, 120}) {
        Walk w;
        w.dt = 1.0f / static_cast<float>(hz);
        w.at.feetZ = 18.0f;
        w.frame();
        for (int i = 0; i < hz / 10; ++i) w.frame();
        z[n++] = w.smoother.offset();
    }
    check(std::fabs(z[0] - z[1]) < 0.05f, "frame rate changes the ease", z[0], z[1]);

    // A frame with several camera calls eases once and keeps the step.
    {
        Walk w;
        w.frame();
        w.smoother.sample(w.at);
        w.at.feetZ = 18.0f;
        w.smoother.sample(w.at);
        w.smoother.sample(w.at);
        check(w.smoother.offset() == -18.0f, "one step, many calls", w.smoother.offset(), -18.0f);
    }

    check(lag_after([](Walk& w) { w.at.walking = false; w.at.feetZ -= 10.0f; }) == 0.0f, "a fall lags", 1.0f, 0.0f);
    check(lag_after([](Walk& w) { w.at.walking = false; w.at.feetZ += 5.0f; }) == 0.0f, "a jump lags", 1.0f, 0.0f);
    check(lag_after([](Walk& w) { w.at.feetZ += 500.0f; }) == 0.0f, "a teleport up lags", 1.0f, 0.0f);
    check(lag_after([](Walk& w) { w.at.x += 900.0f; w.at.feetZ += 20.0f; }) == 0.0f, "a teleport across lags", 1.0f, 0.0f);
    check(lag_after([](Walk& w) { w.at.pawn = &s_otherPawn; w.at.feetZ += 20.0f; }) == 0.0f, "another pawn lags", 1.0f, 0.0f);
    check(lag_after([](Walk& w) { w.dt = 0.6f; w.at.feetZ += 20.0f; }) == 0.0f, "a pause is eased", 1.0f, 0.0f);
    check(lag_after([](Walk& w) {
              w.at.base = &s_lift;
              w.frame();
              for (int i = 0; i < 30; ++i) {
                  w.at.feetZ += 3.0f;
                  w.at.baseZ += 3.0f;
                  w.frame();
              }
          }) == 0.0f, "a lift lags", 1.0f, 0.0f);

    // Negative control: without the ease a stair is one frame.
    float end = 0.0f;
    check(stairs(90.0f, 1.0f, false, &end) > 17.0f, "control: a bare stair is a jump", 0.0f, 18.0f);

    if (!g_failed) printf("step-smooth: ok\n");
    return g_failed != 0;
}
