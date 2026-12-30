#pragma once
// How far apart the game draws the two eyes.
//
// It has to be the distance the headset reports: the headset shows each picture from its own eye position, so a pair
// drawn closer together puts the world too far away for the eyes, while everything the headset places by itself (the HUD
// panel) stays where it is.
// Tested by tools/tests/eye-separation-tests.cpp.

#include <cmath>

namespace bvr::vr {

// The distance between two located eyes, in mm. 0 for one no head has, or for no number at all.
inline float eye_separation_mm(const float (&left)[3], const float (&right)[3]) {
    const float dx = right[0] - left[0], dy = right[1] - left[1], dz = right[2] - left[2];
    const float mm = sqrtf(dx * dx + dy * dy + dz * dz) * 1000.0f;
    return mm >= 40.0f && mm <= 90.0f ? mm : 0.0f;
}

// headset: eye_separation_mm, 0 = it gave no usable distance. slider: the player's F10 value, for that case only.
inline float rendered_eye_separation_mm(float headset, float slider) {
    return headset > 0.0f ? headset : slider;
}

} // namespace bvr::vr
