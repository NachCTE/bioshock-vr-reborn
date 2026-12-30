// eye-separation-tests.cpp - host tests for src/core/vr/eye_separation.h. Run `.\tools\host-test.ps1 eye-separation`.
//
// A point drawn for one eye distance and looked at with another is seen at a depth scaled by their ratio. The suite
// draws points, looks at them with the headset's eyes, and checks that they are seen where they were put.
#include "core/vr/eye_separation.h"

#include <cstdio>
#include <initializer_list>

static int g_checks = 0, g_fails = 0;

static void near_to(float got, float want, float tol, const char* what) {
    ++g_checks;
    if (fabsf(got - want) <= tol) return;
    ++g_fails;
    printf("FAIL %s: got %.4f, want %.4f\n", what, got, want);
}

// Where eyes `seenMm` apart see a point that was drawn at `depth` metres for eyes `drawnMm` apart.
static float seen_depth(float depth, float drawnMm, float seenMm) {
    const float disparity = drawnMm / depth;
    return seenMm / disparity;
}

int main() {
    using namespace bvr::vr;
    for (float mm : {54.0f, 63.0f, 69.95f, 72.0f}) {
        const float h = mm / 2000.0f;
        const float level[2][3] = {{-h, 1.6f, 0.0f}, {h, 1.6f, 0.0f}};
        near_to(eye_separation_mm(level[0], level[1]), mm, 0.01f, "level head");
        const float c = 0.6f, s = 0.8f; // the head tilted and turned: the distance must not change
        const float tilted[2][3] = {{1 - h * c, 1.6f - h * s * c, h * s * s}, {1 + h * c, 1.6f + h * s * c, -h * s * s}};
        near_to(eye_separation_mm(tilted[0], tilted[1]), mm, 0.01f, "tilted head");
        const float drawn = rendered_eye_separation_mm(eye_separation_mm(level[0], level[1]), 58.0f);
        for (float depth : {0.3f, 1.3f, 10.0f}) near_to(seen_depth(depth, drawn, mm), depth, depth * 1e-3f, "seen depth");
    }
    // Control: the fixed 64 mm shows a 72 mm headset 1.30 m at 1.46 m, so the check above can fail.
    near_to(seen_depth(1.3f, 64.0f, 72.0f), 1.4625f, 1e-3f, "control, fixed 64 mm");

    const float zero[3] = {}, far_[3] = {1.0f, 0.0f, 0.0f};
    const float nan_[3] = {NAN, 0.0f, 0.0f}, inf_[3] = {INFINITY, 0.0f, 0.0f};
    const float real_[3] = {0.072f, 0.0f, 0.0f};
    const float slider = 58.0f;
    near_to(rendered_eye_separation_mm(0.0f, slider), slider, 0.0f, "no headset yet: the slider");
    near_to(rendered_eye_separation_mm(eye_separation_mm(zero, zero), slider), slider, 0.0f, "both eyes in one place: the slider");
    near_to(rendered_eye_separation_mm(eye_separation_mm(zero, far_), slider), slider, 0.0f, "eyes a metre apart: the slider");
    near_to(rendered_eye_separation_mm(eye_separation_mm(zero, nan_), slider), slider, 0.0f, "not a number: the slider");
    near_to(rendered_eye_separation_mm(eye_separation_mm(zero, inf_), slider), slider, 0.0f, "infinity: the slider");
    near_to(rendered_eye_separation_mm(eye_separation_mm(zero, real_), slider), 72.0f, 1e-3f, "a real distance: the headset");
    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
