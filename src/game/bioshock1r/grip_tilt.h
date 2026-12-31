#pragma once
// The hand's rotation trims were tuned on Touch controllers, whose aim ray lies 60 degrees below the grip pose's own forward
// (VDXR's calibration poses). A Steam Frame controller has 43 between the two, so with the same trims the hand and the gun
// pointed 17 degrees under the controller's ray. This is the grip a Touch controller held along the same ray would have.
// Host-tested by tools\tests\grip-tilt-tests.cpp.

#include "core/util/xr_math.h"

namespace bvr::b1r {

constexpr float kTouchGripToAimDeg = 60.0f;

inline void touch_grip_from_aim(const float aim[4], float grip[4]) {
    float up[4];
    bvr::xrmath::quat_axis_angle(1.0f, 0.0f, 0.0f, kTouchGripToAimDeg * 3.14159265f / 180.0f, up);
    bvr::xrmath::quat_mul(aim, up, grip);
}

} // namespace bvr::b1r
