#pragma once
// Which ray the game looks along for the thing to use (a pickup, a door, a machine, a hack): the eyes' while they are
// tracked, the head's otherwise. The game asks eight times a second with one thin line, so an eye's own tremble would
// blink the prompt of a small thing on and off. Once the eyes have found something the ray therefore stays on that spot
// until they have really left it. Pure logic: gaze_pickup.cpp feeds it, tools/tests/gaze-focus-tests.cpp checks it.

#include <cmath>
#include <cstdint>

namespace bvr::b1r::gaze_focus {

inline constexpr float kNearDeg = 1.5f;       // an eye resting on a spot wanders within this
inline constexpr float kFarDeg = 4.0f;        // past this the eyes are on something else
inline constexpr uint64_t kNearLeaveMs = 350; // how long between the two before the spot is let go
inline constexpr uint64_t kFarLeaveMs = 100;  // past kFarDeg: the next look agrees, so one bad sample does not count
inline constexpr uint64_t kBlinkMs = 400;     // the eyes gone for less than this is a blink

enum class Source { Head, Gaze, Held };

struct Input {
    uint64_t nowMs = 0;
    bool gazeValid = false;
    float eye[3] = {};    // where the ray starts (between the eyes), world
    float gaze[3] = {};   // unit direction of the eyes, world
    bool found = false;   // the last ray handed out found something to use
};
struct Output {
    Source source = Source::Head;
    float dir[3] = {};    // unit, for Gaze and Held
    float offDeg = -1.0f; // the eyes against the held spot; -1 when nothing is held or the eyes are shut
};
struct State {
    Source last = Source::Head;
    float lastEye[3] = {}, lastDir[3] = {};
    bool holding = false;
    float spot[3] = {};       // what the ray stays on, world
    uint64_t awaySinceMs = 0; // 0 = the eyes are on the spot
    uint64_t farSinceMs = 0;
    float gaze[3] = {};       // the last good direction
    uint64_t gazeMs = 0;
    bool haveGaze = false;
};

inline float angle_deg(const float a[3], const float b[3]) {
    const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    return atan2f(sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]), a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) * 57.29578f;
}

// One look of the game's. `distance(start, dir)` answers how far along a ray the first thing is (<= 0 when it cannot
// tell); asked once for each thing found.
template <class Distance>
Output step(State& s, const Input& in, Distance distance) {
    if (!in.found) s.holding = false;
    if (in.found && !s.holding && s.last == Source::Gaze) {
        const float d = distance(s.lastEye, s.lastDir);
        if (d > 0.0f) {
            for (int i = 0; i < 3; ++i) s.spot[i] = s.lastEye[i] + s.lastDir[i] * d;
            s.holding = true;
            s.awaySinceMs = s.farSinceMs = 0;
        }
    }
    if (in.gazeValid) {
        for (int i = 0; i < 3; ++i) s.gaze[i] = in.gaze[i];
        s.gazeMs = in.nowMs;
        s.haveGaze = true;
    } else if (s.haveGaze && in.nowMs - s.gazeMs > kBlinkMs) {
        s.haveGaze = false;
    }

    Output out;
    if (!s.haveGaze) {
        s.holding = false;
        s.last = Source::Head;
        return out;
    }
    float to[3] = {};
    if (s.holding) {
        for (int i = 0; i < 3; ++i) to[i] = s.spot[i] - in.eye[i];
        const float len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (len > 1.0f)
            for (float& v : to) v /= len;
        else
            s.holding = false;
    }
    if (s.holding && in.gazeValid) {
        out.offDeg = angle_deg(in.gaze, to);
        if (out.offDeg <= kNearDeg) s.awaySinceMs = 0;
        else if (!s.awaySinceMs) s.awaySinceMs = in.nowMs;
        if (out.offDeg <= kFarDeg) s.farSinceMs = 0;
        else if (!s.farSinceMs) s.farSinceMs = in.nowMs;
        if ((s.awaySinceMs && in.nowMs - s.awaySinceMs >= kNearLeaveMs) ||
            (s.farSinceMs && in.nowMs - s.farSinceMs >= kFarLeaveMs)) {
            s.holding = false;
            out.offDeg = -1.0f;
        }
    }
    out.source = s.holding ? Source::Held : Source::Gaze;
    for (int i = 0; i < 3; ++i) {
        out.dir[i] = s.holding ? to[i] : s.gaze[i];
        s.lastEye[i] = in.eye[i];
        s.lastDir[i] = out.dir[i];
    }
    s.last = out.source;
    return out;
}

} // namespace bvr::b1r::gaze_focus
