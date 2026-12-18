// vrstereo-plan-tests.cpp - host tests for src/game/bioshock1r/vrstereo_plan.h, the order the one-toggle
// `vrstereo on|off` arms and drops its parts in. Run `.\tools\host-test.ps1 vrstereo-plan`.
//
// What has to hold:
//   off    - OFF disables VR as its last step, whatever was armed (the session must not outlive the toggle)
//   rearm  - ON enables VR as its first step, also when 1t and stereo are still armed (the re-arm after
//            "VR enabled" was unticked)
//   skip   - 1t and stereo are left out when they already hold; the order is stereo-last ON, stereo-first OFF
#include "game/bioshock1r/vrstereo_plan.h"

#include <cstdio>
#include <initializer_list>

using namespace bvr::b1r::vrstereo_plan;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

static bool is(const Plan& p, std::initializer_list<Step> want) {
    if (p.count != static_cast<int>(want.size())) {
        printf("    got %d steps, want %d\n", p.count, static_cast<int>(want.size()));
        return false;
    }
    int i = 0;
    for (Step s : want) {
        if (p.steps[i] != s) {
            printf("    step %d is %d, want %d\n", i, static_cast<int>(p.steps[i]), static_cast<int>(s));
            return false;
        }
        ++i;
    }
    return true;
}

int main() {
    // ---- off ----
    check(is(plan(false, true, true), {Step::StereoOff, Step::CameraOff, Step::OneTOff, Step::VrOff}),
          "off from full VR: stereo, camera, 1t, then VR");
    check(is(plan(false, false, false), {Step::CameraOff, Step::VrOff}), "off with nothing armed still drops VR");
    check(plan(false, true, false).steps[plan(false, true, false).count - 1] == Step::VrOff,
          "VR is the last step off");
    // ---- rearm ----
    check(is(plan(true, true, true), {Step::VrOn, Step::CameraOn}),
          "on with 1t and stereo still armed (VR unticked): VR comes back");
    check(plan(true, false, false).steps[0] == Step::VrOn, "VR is the first step on");
    // ---- skip ----
    check(is(plan(true, false, false), {Step::VrOn, Step::OneTOn, Step::CameraOn, Step::StereoOn}),
          "on from nothing: VR, 1t, camera, stereo");
    check(is(plan(true, true, false), {Step::VrOn, Step::CameraOn, Step::StereoOn}), "1t already on is skipped");
    check(is(plan(false, false, true), {Step::StereoOff, Step::CameraOff, Step::VrOff}), "1t already off is skipped");
    // negative control: the pre-fix plan (no VR steps) must not pass as the fixed one
    Plan old;
    old.steps[old.count++] = Step::StereoOff;
    old.steps[old.count++] = Step::CameraOff;
    old.steps[old.count++] = Step::OneTOff;
    printf("  (control: the mismatch line below is expected)\n");
    check(!is(old, {Step::StereoOff, Step::CameraOff, Step::OneTOff, Step::VrOff}),
          "control: a plan without the VR step fails the off check");

    printf("vrstereo-plan: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
