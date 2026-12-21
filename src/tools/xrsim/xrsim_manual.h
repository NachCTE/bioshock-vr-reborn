// bvr_xrsim32: manual control, the pure part.
//
// A person drives the simulated headset and both controllers with the mouse and
// keyboard (issue #183). The window thread (xrsim_window.cpp) records which bound
// keys are down and how far the mouse moved; at the commit point inside
// xrWaitFrame, manual_apply() turns that into changes on the staged rig.
//
// It lives in a header with no Win32 calls so tools/tests/xrsim-manual-tests.cpp
// can pin the mapping on the host.
//
// Two rules keep the manual input from fighting the command seam:
//
//  1. Buttons, triggers, grips and sticks are written only when the KEYBOARD
//     value changes. A held key does not overwrite a scripted `btn a press`
//     every frame; a script does not undo a key until the key changes.
//  2. Poses take DELTAS. A mouse move adds to wherever the head or hand already
//     is, so a scripted `head rot` and a mouse look compose instead of
//     snapping each other back.
//
// The body model, chosen for a desk and not a room: mouse yaw and the walk keys
// move the BODY (the head and any hand the user has placed), mouse pitch moves
// the head only. A hand left on its default follows the head, as it always has.
// Grabbing a hand (hold its key) unhooks it from the head at the pose it shows
// and from then on the mouse moves that hand; `hands reset` or the reset key
// hooks it back.

#pragma once

#include "xrsim_common.h"

#include <cstring>

namespace xrsim {

enum ManualAction : uint8_t {
    MA_STICK_L_UP, MA_STICK_L_DOWN, MA_STICK_L_LEFT, MA_STICK_L_RIGHT,
    MA_STICK_R_UP, MA_STICK_R_DOWN, MA_STICK_R_LEFT, MA_STICK_R_RIGHT,
    MA_TRIGGER_L, MA_TRIGGER_R,
    MA_GRIP_L, MA_GRIP_R,
    MA_BTN_A, MA_BTN_B, MA_BTN_X, MA_BTN_Y,
    MA_MENU,
    MA_CLICK_L, MA_CLICK_R,
    MA_REST_L, MA_REST_R,
    MA_HEAD_FORWARD, MA_HEAD_BACK, MA_HEAD_LEFT, MA_HEAD_RIGHT, MA_HEAD_UP, MA_HEAD_DOWN,
    MA_HAND_L, MA_HAND_R,          // hold: the mouse moves this hand
    MA_HAND_MOVE,                  // hold with a hand key: the mouse moves it instead of turning it
    MA_HAND_ROLL,                  // hold with a hand key: horizontal mouse rolls it
    MA_RECENTER,
    MA_RESET,                      // head and hands back to their defaults
    MA_TOGGLE,                     // manual input on/off (handled in the hook)
    MA_PREVIEW_CYCLE,              // both eyes / left / right
    MA_PREVIEW_FULL,               // the preview window full screen / back
    MA_LEGEND,                     // the controls legend over the preview on / off
    MA_COUNT
};

// The ini key for each action, in enum order.
inline const char* manual_action_name(int a) {
    static const char* const kNames[MA_COUNT] = {
        "stick_l_up", "stick_l_down", "stick_l_left", "stick_l_right",
        "stick_r_up", "stick_r_down", "stick_r_left", "stick_r_right",
        "trigger_l", "trigger_r",
        "grip_l", "grip_r",
        "btn_a", "btn_b", "btn_x", "btn_y",
        "menu",
        "click_l", "click_r",
        "rest_l", "rest_r",
        "head_forward", "head_back", "head_left", "head_right", "head_up", "head_down",
        "hand_l", "hand_r",
        "hand_move",
        "hand_roll",
        "recenter",
        "reset",
        "toggle",
        "preview_cycle",
        "preview_full",
        "legend",
    };
    return (a >= 0 && a < MA_COUNT) ? kNames[a] : "";
}

// Momentary actions fire once per press; everything else is a held state.
inline bool manual_action_momentary(int a) {
    return a == MA_RECENTER || a == MA_RESET || a == MA_TOGGLE || a == MA_PREVIEW_CYCLE ||
           a == MA_PREVIEW_FULL || a == MA_LEGEND;
}

// The tuning knobs, all overridable from keymap.ini [mouse] / [move].
struct ManualParams {
    float lookDegPerCount = 0.12f;   // mouse look and hand turn
    bool  invertY = false;
    float handMetersPerCount = 0.0008f;
    float wheelMeters = 0.03f;       // one wheel notch, hand forward/back
    float headMetersPerSec = 1.0f;   // the walk keys
    float pitchLimitDeg = 89.0f;
};

// One commit's worth of input, consumed (and its accumulators zeroed) at the
// commit point.
struct ManualFrame {
    bool down[MA_COUNT] = {};
    uint32_t presses[MA_COUNT] = {};   // momentary actions: presses since the last commit
    float mouseDx = 0.0f, mouseDy = 0.0f;   // counts; +x right, +y down (screen)
    float wheel = 0.0f;                     // notches; + away from the user
};

// What manual_apply leaves behind between commits: the last value it wrote for
// every edge-written control, so it writes again only on a change.
struct ManualMemory {
    float stick[2][2] = {};
    float trigger[2] = {};
    float squeeze[2] = {};
    bool btnA = false, btnB = false, btnX = false, btnY = false, menu = false;
    bool click[2] = {};
    bool rest[2] = {};
};

// Side effects manual_apply cannot do on a Rig.
struct ManualResult {
    bool changed = false;
    bool recenter = false;
};

namespace manual_detail {

inline float axis(bool neg, bool pos) { return (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f); }

inline void stick_from_keys(const ManualFrame& in, int base, float out[2]) {
    out[0] = axis(in.down[base + 2], in.down[base + 3]);   // left, right
    out[1] = axis(in.down[base + 1], in.down[base + 0]);   // down, up
    // A diagonal is a full deflection, not 1.41: clamp to the unit circle.
    if (out[0] != 0.0f && out[1] != 0.0f) {
        out[0] *= 0.70710678f;
        out[1] *= 0.70710678f;
    }
}

template <typename T>
inline bool edge(T& memo, T value, T& slot) {
    if (memo == value) return false;
    memo = value;
    slot = value;
    return true;
}

// The pose a following hand shows this frame - the same expression the frame
// path uses (xrsim_frame.cpp compose_snapshot) and `hand to` parks at.
inline Pose followed_grip(const Rig& rig, int h) {
    Pose p;
    p.q = rig.head.q;
    p.p = v3_add(rig.head.p, quat_rotate(rig.head.q, rig.handOffset[h]));
    return p;
}

inline Quat yaw_only(const Quat& q) {
    float y, p, r;
    quat_to_ypr(q, y, p, r);
    return quat_from_ypr(y, 0.0f, 0.0f);
}

} // namespace manual_detail

// Apply one commit of manual input to the staged rig. dtSec is the time since the
// previous commit on the motion clock, clamped by the caller.
inline ManualResult manual_apply(Rig& rig, const ManualFrame& in, ManualMemory& mem,
                                 const ManualParams& prm, float dtSec) {
    using namespace manual_detail;
    ManualResult res;

    // --- edge-written controls --------------------------------------------
    float sl[2], sr[2];
    stick_from_keys(in, MA_STICK_L_UP, sl);
    stick_from_keys(in, MA_STICK_R_UP, sr);
    for (int i = 0; i < 2; ++i) {
        res.changed |= edge(mem.stick[0][i], sl[i], rig.stick[0][i]);
        res.changed |= edge(mem.stick[1][i], sr[i], rig.stick[1][i]);
    }
    for (int h = 0; h < 2; ++h) {
        res.changed |= edge(mem.trigger[h], in.down[MA_TRIGGER_L + h] ? 1.0f : 0.0f, rig.trigger[h]);
        res.changed |= edge(mem.squeeze[h], in.down[MA_GRIP_L + h] ? 1.0f : 0.0f, rig.squeeze[h]);
        res.changed |= edge(mem.click[h], in.down[MA_CLICK_L + h], rig.click[h]);
        res.changed |= edge(mem.rest[h], in.down[MA_REST_L + h], rig.rest[h]);
    }
    res.changed |= edge(mem.btnA, in.down[MA_BTN_A], rig.btnA);
    res.changed |= edge(mem.btnB, in.down[MA_BTN_B], rig.btnB);
    res.changed |= edge(mem.btnX, in.down[MA_BTN_X], rig.btnX);
    res.changed |= edge(mem.btnY, in.down[MA_BTN_Y], rig.btnY);
    res.changed |= edge(mem.menu, in.down[MA_MENU], rig.menu);

    // --- momentary --------------------------------------------------------
    if (in.presses[MA_RESET]) {
        Rig fresh;
        rig_defaults(fresh);
        rig.head = fresh.head;
        for (int h = 0; h < 2; ++h) {
            rig.grip[h] = fresh.grip[h];
            rig.aim[h] = fresh.aim[h];
            rig.handFollowsHead[h] = true;
            rig.handOffset[h] = fresh.handOffset[h];
            rig.aimTrimPitch[h] = fresh.aimTrimPitch[h];
            rig.aimTrimYaw[h] = fresh.aimTrimYaw[h];
        }
        res.changed = true;
    }
    res.recenter = in.presses[MA_RECENTER] > 0;

    // --- mouse ------------------------------------------------------------
    const float dx = in.mouseDx;
    const float dy = prm.invertY ? -in.mouseDy : in.mouseDy;
    const int grab = in.down[MA_HAND_R] ? 1 : (in.down[MA_HAND_L] ? 0 : -1);

    if (grab >= 0 && (dx != 0.0f || dy != 0.0f || in.wheel != 0.0f)) {
        const int h = grab;
        if (rig.handFollowsHead[h]) {
            const Pose parked = followed_grip(rig, h);
            rig.grip[h] = parked;
            rig.aim[h] = parked;
            rig.handFollowsHead[h] = false;
        }
        Pose& g = rig.grip[h];
        const Quat body = yaw_only(rig.head.q);
        if (in.down[MA_HAND_MOVE]) {
            // In the plane facing the body: mouse right = hand right, up = up.
            const Vec3 local = v3(dx * prm.handMetersPerCount, -dy * prm.handMetersPerCount, 0.0f);
            g.p = v3_add(g.p, quat_rotate(body, local));
        } else if (in.down[MA_HAND_ROLL]) {
            const Quat roll = quat_from_ypr(0.0f, 0.0f, deg2rad(dx * prm.lookDegPerCount));
            g.q = quat_norm(quat_mul(g.q, roll));
        } else {
            // Yaw about world up, pitch about the hand's own right axis.
            const Quat yaw = quat_from_ypr(deg2rad(-dx * prm.lookDegPerCount), 0.0f, 0.0f);
            const Quat pitch = quat_from_ypr(0.0f, deg2rad(-dy * prm.lookDegPerCount), 0.0f);
            g.q = quat_norm(quat_mul(quat_mul(yaw, g.q), pitch));
        }
        if (in.wheel != 0.0f) {
            const Vec3 fwd = quat_rotate(body, v3(0.0f, 0.0f, -in.wheel * prm.wheelMeters));
            g.p = v3_add(g.p, fwd);
        }
        rig.aim[h] = g;
        res.changed = true;
    } else if (grab < 0 && (dx != 0.0f || dy != 0.0f)) {
        float yaw, pitch, roll;
        quat_to_ypr(rig.head.q, yaw, pitch, roll);
        const float dYaw = deg2rad(-dx * prm.lookDegPerCount);
        float newPitch = pitch + deg2rad(-dy * prm.lookDegPerCount);
        const float lim = deg2rad(prm.pitchLimitDeg);
        if (newPitch > lim) newPitch = lim;
        if (newPitch < -lim) newPitch = -lim;
        rig.head.q = quat_from_ypr(yaw + dYaw, newPitch, roll);
        // The body turns with the yaw: a placed hand swings round the head.
        const Quat turn = quat_from_ypr(dYaw, 0.0f, 0.0f);
        for (int h = 0; h < 2; ++h) {
            if (rig.handFollowsHead[h]) continue;
            const Vec3 rel = v3_sub(rig.grip[h].p, rig.head.p);
            rig.grip[h].p = v3_add(rig.head.p, quat_rotate(turn, rel));
            rig.grip[h].q = quat_norm(quat_mul(turn, rig.grip[h].q));
            rig.aim[h] = rig.grip[h];
        }
        res.changed = true;
    }

    // --- walking the body -------------------------------------------------
    const float fwd = axis(in.down[MA_HEAD_BACK], in.down[MA_HEAD_FORWARD]);
    const float right = axis(in.down[MA_HEAD_LEFT], in.down[MA_HEAD_RIGHT]);
    const float up = axis(in.down[MA_HEAD_DOWN], in.down[MA_HEAD_UP]);
    if ((fwd != 0.0f || right != 0.0f || up != 0.0f) && dtSec > 0.0f) {
        const float step = prm.headMetersPerSec * dtSec;
        const Vec3 local = v3(right * step, 0.0f, -fwd * step);
        const Vec3 delta = v3_add(quat_rotate(yaw_only(rig.head.q), local), v3(0.0f, up * step, 0.0f));
        rig.head.p = v3_add(rig.head.p, delta);
        for (int h = 0; h < 2; ++h) {
            if (rig.handFollowsHead[h]) continue;
            rig.grip[h].p = v3_add(rig.grip[h].p, delta);
            rig.aim[h] = rig.grip[h];
        }
        res.changed = true;
    }
    return res;
}

} // namespace xrsim
