#pragma once
// The turn axis above full tilt.
//
// Turn speed multiplies the stick, and an XInput axis ends at 1.0. BioShock 1 also adds a second, faster turn (250
// instead of 100 deg/s before sensitivity, 0.1 s late and over 0.2 s) once the stick passes 0.94. A turn speed above
// 1.0 reached that at part tilt: at 1.4x the turn went from 83 to 208 deg/s between 0.70 and 0.72 of tilt. Here the
// stick stops at 1.0 and the rest becomes a gain on the game's own top rate. The rate rises with tilt and ends where
// the game's fast turn does.

#include <cmath>

namespace bvr::input {

struct TurnDrive {
    float stick; // what the game reads, -1..1
    float gain;  // times the game's top turn rate, 1..kTurnMaxGain
};

constexpr float kTurnDeadZone = 0.225f; // the game's own binding: "Axis xTurn SpeedBase=1.0 DeadZone=0.225"
constexpr float kTurnMaxGain = 2.5f;    // the game's own fast turn over its normal one

// `tilt` is the stick, -1..1; `speed` the turn speed.
inline TurnDrive turn_drive(float tilt, float speed) {
    const float scaled = tilt * speed;
    const float a = std::fabs(scaled);
    if (!(a > 1.0f)) return {scaled, 1.0f};
    const float n = (a - kTurnDeadZone) / (1.0f - kTurnDeadZone);
    const float curve = n * n;                                              // the game's own squared response, continued
    const float line = 1.0f + (kTurnMaxGain - 1.0f) * (a - 1.0f) / (speed - 1.0f); // the fast turn at full tilt
    const float gain = curve > line ? curve : line;
    return {scaled < 0.0f ? -1.0f : 1.0f, gain < kTurnMaxGain ? gain : kTurnMaxGain};
}

} // namespace bvr::input
