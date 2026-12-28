// The free hand on the research camera: where it goes, and when it takes hold and lets go.
#include "game/bioshock1r/camera_hold.h"

#include <cstdio>

using namespace bvr::b1r;
using arm_ik::Quat;
using arm_ik::Vec;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        printf("FAILED: %s\n", what);
    }
}
static bool near_to(Vec a, Vec b) { return arm_ik::length(a - b) < 1e-3f; }

int main() {
    {
        const float cq[4] = {0.18f, 0.37f, -0.55f, 0.73f}, ct[3] = {4.0f, 2.5f, -7.0f}, cs[3] = {0.4f, 0.4f, 0.4f};
        const mirror::Aff camera = mirror::from_frame(cq, ct, cs);
        const Vec palmLocal{3.0f, 1.0f, -0.5f}, palm{120.0f, -40.0f, 65.0f};
        const Quat wrist = arm_ik::normalized(Quat{{-0.3f, 0.2f, 0.6f, 0.7f}});
        const float scale = 1.3f;
        mirror::Aff flip; // a rig whose left bones are the right ones with their own z turned over
        flip.R[8] = -1.0f;

        Quat q;
        Vec p;
        check(camera_hold::place(wrist, palm, camera, palmLocal, scale, flip, &q, &p), "the place is found");
        const Vec centre = palm + arm_ik::rotate(wrist, (arm_ik::vec(camera.t) - palmLocal) * scale);
        check(std::fabs(arm_ik::length(p - centre) - arm_ik::length(palm - centre)) < 1e-3f,
              "both palms are as far from the camera's middle");
        check(!near_to(p, palm), "the free palm is at the other end");

        // The camera in the other hand, held from that place: the free hand goes where the first one was.
        const Vec pl = mirror::apply(flip, palmLocal);
        Quat q2;
        Vec p2;
        check(camera_hold::place(q, p, mirror::mul(flip, camera), pl, scale, flip, &q2, &p2), "and back");
        check(near_to(p2, palm), "the two places mirror each other");
        const Vec probe{1.0f, 2.0f, 3.0f};
        check(near_to(arm_ik::rotate(q2, probe), arm_ik::rotate(wrist, probe)), "and so do the wrists");
    }
    {
        camera_hold::Hold h;
        check(camera_hold::tick(h, true, 30.0f, 1000) == 0.0f, "far away: the hand is free");
        camera_hold::tick(h, true, 10.0f, 1010);
        check(!h.on, "on the way: not yet");
        camera_hold::tick(h, true, 6.0f, 1020);
        check(h.on && h.w < 0.2f, "near: it takes hold, eased");
        check(camera_hold::tick(h, true, 12.0f, 1400) == 1.0f && h.on, "a little further: it stays");
        check(camera_hold::tick(h, true, 16.0f, 1410) < 1.0f && !h.on, "away: it lets go");
        camera_hold::tick(h, true, 5.0f, 1500);
        check(h.on, "and takes hold again");
        camera_hold::tick(h, false, 5.0f, 1510);
        check(!h.on, "the camera is put away: it lets go");
    }
    printf("camera-hold: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
