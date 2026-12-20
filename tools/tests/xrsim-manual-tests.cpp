// xrsim-manual-tests.cpp - host tests for src/tools/xrsim/xrsim_manual.h, the
// mouse-and-keyboard rig of the simulated runtime (issue #183).
// Run with `.\tools\host-test.ps1 xrsim-manual`.
//
// What it pins: a held key writes a control once and does not fight a script;
// the mouse turns the head the way the sim's own yaw/pitch convention reads
// (positive yaw = left); grabbing a hand unhooks it at the pose it showed; the
// walk keys move the body in the facing direction; reset hooks the hands back.
#include <openxr/openxr.h>

#include "tools/xrsim/xrsim_manual.h"

#include <cmath>
#include <cstdio>

using namespace xrsim;

// rig_defaults lives in xrsim_log.cpp with the logger; the suite needs only the
// pose part of it, so it carries the same values here.
void xrsim::rig_defaults(Rig& r) {
    r = Rig{};
    r.head = pose_identity();
    r.head.p = Vec3{0.0f, 1.6f, 0.0f};
    r.headValid = true;
    for (int h = 0; h < 2; ++h) {
        r.handValid[h] = true;
        r.handFollowsHead[h] = true;
        r.handOffset[h] = Vec3{(h == 0) ? -0.20f : 0.20f, -0.30f, -0.35f};
        r.grip[h] = pose_identity();
        r.aim[h] = pose_identity();
        r.aimTrimPitch[h] = -40.0f;
    }
}

static int g_fail = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_fail;
    }
}
static bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

static float yaw_deg(const Quat& q) {
    float y, p, r;
    quat_to_ypr(q, y, p, r);
    return rad2deg(y);
}
static float pitch_deg(const Quat& q) {
    float y, p, r;
    quat_to_ypr(q, y, p, r);
    return rad2deg(p);
}

int main() {
    ManualParams prm;
    Rig rig;
    rig_defaults(rig);
    ManualMemory mem;

    // --- a held key writes once and does not fight a script -------------
    {
        ManualFrame in;
        in.down[MA_STICK_L_UP] = true;
        ManualResult r = manual_apply(rig, in, mem, prm, 0.011f);
        check(r.changed && approx(rig.stick[0][1], 1.0f), "W deflects the left stick up");
        rig.stick[0][1] = -0.5f;   // a script writes the stick while W is still held
        manual_apply(rig, in, mem, prm, 0.011f);
        check(approx(rig.stick[0][1], -0.5f), "a held key does not overwrite a script every frame");
        in.down[MA_STICK_L_UP] = false;
        manual_apply(rig, in, mem, prm, 0.011f);
        check(approx(rig.stick[0][1], 0.0f), "releasing the key centres the stick");
    }

    // --- a diagonal is a full deflection, not 1.41 ----------------------
    {
        ManualFrame in;
        in.down[MA_STICK_L_UP] = in.down[MA_STICK_L_RIGHT] = true;
        manual_apply(rig, in, mem, prm, 0.011f);
        const float len = std::sqrt(rig.stick[0][0] * rig.stick[0][0] + rig.stick[0][1] * rig.stick[0][1]);
        check(approx(len, 1.0f) && rig.stick[0][0] > 0.0f, "diagonal stays on the unit circle");
        in.down[MA_STICK_L_UP] = in.down[MA_STICK_L_RIGHT] = false;
        manual_apply(rig, in, mem, prm, 0.011f);
    }

    // --- buttons and triggers -------------------------------------------
    {
        ManualFrame in;
        in.down[MA_TRIGGER_R] = in.down[MA_BTN_A] = in.down[MA_GRIP_L] = true;
        manual_apply(rig, in, mem, prm, 0.011f);
        check(approx(rig.trigger[1], 1.0f) && rig.btnA && approx(rig.squeeze[0], 1.0f),
              "trigger, button and grip go down");
        ManualFrame up;
        manual_apply(rig, up, mem, prm, 0.011f);
        check(approx(rig.trigger[1], 0.0f) && !rig.btnA && approx(rig.squeeze[0], 0.0f),
              "and come back up on release");
    }

    // --- mouse look -----------------------------------------------------
    {
        rig_defaults(rig);
        ManualFrame in;
        in.mouseDx = 100.0f;   // right
        manual_apply(rig, in, mem, prm, 0.011f);
        check(approx(yaw_deg(rig.head.q), -100.0f * prm.lookDegPerCount, 0.01f),
              "mouse right turns the head right (negative yaw)");
        ManualFrame up;
        up.mouseDy = -50.0f;   // screen up
        manual_apply(rig, up, mem, prm, 0.011f);
        check(approx(pitch_deg(rig.head.q), 50.0f * prm.lookDegPerCount, 0.01f), "mouse up looks up");
        ManualFrame farIn;
        farIn.mouseDy = -100000.0f;
        manual_apply(rig, farIn, mem, prm, 0.011f);
        check(pitch_deg(rig.head.q) <= prm.pitchLimitDeg + 0.01f, "pitch stops at the limit");
        check(rig.handFollowsHead[0] && rig.handFollowsHead[1], "looking does not unhook the hands");
    }

    // --- grabbing a hand ------------------------------------------------
    {
        rig_defaults(rig);
        rig.head.q = quat_from_ypr(deg2rad(30.0f), 0.0f, 0.0f);
        const Pose shown = manual_detail::followed_grip(rig, 0);
        ManualFrame in;
        in.down[MA_HAND_L] = true;
        in.mouseDx = 1.0f;
        manual_apply(rig, in, mem, prm, 0.011f);
        check(!rig.handFollowsHead[0], "grabbing unhooks the hand");
        check(approx(rig.grip[0].p.x, shown.p.x) && approx(rig.grip[0].p.y, shown.p.y) &&
                  approx(rig.grip[0].p.z, shown.p.z),
              "the hand stays where it was shown");
        check(approx(yaw_deg(rig.grip[0].q), 30.0f - prm.lookDegPerCount, 0.01f),
              "mouse right turns the hand right");
        check(rig.handFollowsHead[1], "the other hand stays hooked");
        check(approx(yaw_deg(rig.head.q), 30.0f, 0.01f), "the head does not move while a hand is held");

        ManualFrame mv;
        mv.down[MA_HAND_L] = mv.down[MA_HAND_MOVE] = true;
        mv.mouseDy = -100.0f;   // up
        const float y0 = rig.grip[0].p.y;
        manual_apply(rig, mv, mem, prm, 0.011f);
        check(approx(rig.grip[0].p.y, y0 + 100.0f * prm.handMetersPerCount), "hand_move + mouse up raises the hand");

        ManualFrame wh;
        wh.down[MA_HAND_L] = true;
        wh.wheel = 1.0f;
        const Vec3 before = rig.grip[0].p;
        manual_apply(rig, wh, mem, prm, 0.011f);
        const Vec3 d = v3_sub(rig.grip[0].p, before);
        const Vec3 fwd = quat_rotate(quat_from_ypr(deg2rad(30.0f), 0.0f, 0.0f), v3(0, 0, -1));
        check(approx(v3_dot(d, fwd), prm.wheelMeters), "wheel pushes the hand forward along the body");
    }

    // --- the body turns with mouse yaw -----------------------------------
    {
        const float r0 = v3_len(v3_sub(rig.grip[0].p, rig.head.p));
        const float hy0 = yaw_deg(rig.grip[0].q);
        ManualFrame in;
        in.mouseDx = -250.0f;   // left
        manual_apply(rig, in, mem, prm, 0.011f);
        check(approx(v3_len(v3_sub(rig.grip[0].p, rig.head.p)), r0), "a placed hand keeps its distance");
        check(approx(yaw_deg(rig.grip[0].q), hy0 + 250.0f * prm.lookDegPerCount, 0.05f),
              "and turns with the body");
    }

    // --- walking ----------------------------------------------------------
    {
        rig_defaults(rig);
        ManualFrame in;
        in.down[MA_HEAD_FORWARD] = true;
        manual_apply(rig, in, mem, prm, 1.0f);
        check(approx(rig.head.p.z, -prm.headMetersPerSec) && approx(rig.head.p.y, 1.6f),
              "forward at yaw 0 walks down -Z at the set speed");
        rig.head.q = quat_from_ypr(deg2rad(90.0f), deg2rad(-60.0f), 0.0f);   // facing -X, looking down
        const Vec3 p0 = rig.head.p;
        manual_apply(rig, in, mem, prm, 0.5f);
        check(approx(rig.head.p.x, p0.x - 0.5f * prm.headMetersPerSec) && approx(rig.head.p.y, p0.y),
              "walking follows the body's yaw, not the head's pitch");
        ManualFrame up;
        up.down[MA_HEAD_UP] = true;
        manual_apply(rig, up, mem, prm, 0.25f);
        check(approx(rig.head.p.y, p0.y + 0.25f * prm.headMetersPerSec), "up raises the head");
    }

    // --- reset and recenter -----------------------------------------------
    {
        rig.handFollowsHead[0] = false;
        ManualFrame in;
        in.presses[MA_RESET] = 1;
        in.presses[MA_RECENTER] = 1;
        ManualResult r = manual_apply(rig, in, mem, prm, 0.011f);
        check(rig.handFollowsHead[0] && approx(rig.head.p.y, 1.6f) && approx(rig.head.p.x, 0.0f),
              "reset puts the head and hands back");
        check(r.recenter, "recenter is passed to the caller");
    }

    // --- nothing pressed, nothing written ----------------------------------
    {
        ManualFrame idle;
        ManualResult r = manual_apply(rig, idle, mem, prm, 0.011f);
        check(!r.changed, "an idle frame changes nothing");
    }

    if (g_fail) {
        std::printf("xrsim-manual: %d check(s) FAILED\n", g_fail);
        return 1;
    }
    std::printf("xrsim-manual: all checks passed\n");
    return 0;
}
