#pragma once
// One-euro filter (Casiez, Roussel, Vogel, CHI 2012) for controller poses: a low-pass whose cutoff rises with the
// speed of the motion, so a resting hand is steady and a fast one is barely delayed. Pure math, host-tested
// (tools/tests/one-euro-tests.cpp).

#include <cmath>

namespace bvr {

struct OneEuroTuning {
    float minCutoff; // Hz at rest: lower is steadier and later
    float beta;      // Hz added per unit of speed (m/s, or rad/s for a rotation): higher lags less on fast moves
};

// The player's 0..1 intensity as a rest cutoff: 8 Hz (barely there) to 0.5 Hz (heavy), even steps by ratio.
inline float one_euro_cutoff(float intensity) {
    const float s = intensity < 0.0f ? 0.0f : intensity > 1.0f ? 1.0f : intensity;
    return 8.0f * std::pow(0.5f / 8.0f, s);
}

// The blend toward the new sample for a low-pass of `cutoff` Hz over `dt` seconds.
inline float one_euro_alpha(float cutoff, float dt) {
    return 1.0f / (1.0f + 1.0f / (6.2831853f * cutoff * dt));
}

constexpr float kOneEuroSpeedCutoff = 2.0f; // Hz, on the speed estimate: tremor, which goes both ways, averages out

struct OneEuroVec3 {
    bool primed = false;
    float x[3] = {}, prev[3] = {}, vel[3] = {};

    void reset() { primed = false; }

    // Filters `p` in place. dt <= 0 repeats the last output.
    void apply(float p[3], float dt, const OneEuroTuning& t) {
        if (!primed) {
            primed = true;
            for (int i = 0; i < 3; ++i) { x[i] = prev[i] = p[i]; vel[i] = 0.0f; }
            return;
        }
        if (dt > 0.0f) {
            const float av = one_euro_alpha(kOneEuroSpeedCutoff, dt);
            for (int i = 0; i < 3; ++i) {
                vel[i] += ((p[i] - prev[i]) / dt - vel[i]) * av;
                prev[i] = p[i];
            }
            const float speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            const float a = one_euro_alpha(t.minCutoff + t.beta * speed, dt);
            for (int i = 0; i < 3; ++i) x[i] += (p[i] - x[i]) * a;
        }
        for (int i = 0; i < 3; ++i) p[i] = x[i];
    }
};

struct OneEuroQuat {
    bool primed = false;
    float q[4] = {}, prev[4] = {}, vel[3] = {};

    void reset() { primed = false; }

    // Filters the unit quaternion (x y z w) `in` in place. dt <= 0 repeats the last output.
    void apply(float in[4], float dt, const OneEuroTuning& t) {
        if (!primed) {
            primed = true;
            for (int i = 0; i < 4; ++i) q[i] = prev[i] = in[i];
            vel[0] = vel[1] = vel[2] = 0.0f;
            return;
        }
        if (dt > 0.0f) {
            // q and -q are one rotation: take the sign next to the last sample, or the blend goes the long way.
            float dot = 0.0f;
            for (int i = 0; i < 4; ++i) dot += in[i] * prev[i];
            const float sign = dot < 0.0f ? -1.0f : 1.0f;
            float n[4];
            for (int i = 0; i < 4; ++i) n[i] = in[i] * sign;
            // Rotation vector of n * conj(prev), small-angle: its rate is the angular velocity.
            const float* p = prev;
            const float d[3] = {-n[3] * p[0] + n[0] * p[3] - n[1] * p[2] + n[2] * p[1],
                                -n[3] * p[1] + n[1] * p[3] - n[2] * p[0] + n[0] * p[2],
                                -n[3] * p[2] + n[2] * p[3] - n[0] * p[1] + n[1] * p[0]};
            const float av = one_euro_alpha(kOneEuroSpeedCutoff, dt);
            for (int i = 0; i < 3; ++i) vel[i] += (2.0f * d[i] / dt - vel[i]) * av;
            const float speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            const float a = one_euro_alpha(t.minCutoff + t.beta * speed, dt);
            float len = 0.0f;
            for (int i = 0; i < 4; ++i) {
                prev[i] = n[i];
                q[i] += (n[i] - q[i]) * a; // nlerp: the step is small, so it matches slerp
                len += q[i] * q[i];
            }
            len = std::sqrt(len);
            for (int i = 0; i < 4; ++i) q[i] /= len;
        }
        for (int i = 0; i < 4; ++i) in[i] = q[i];
    }
};

} // namespace bvr
