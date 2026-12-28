#pragma once
// The held gun's muzzle composed from the hand as drawn (#141), instead of read from the world: a world read of the
// weapon's socket is 0-2 bone composes old and the laser trailed the wrist.
//   muzzle = S * R * L   S the grip socket (bone 43) as this build composed it, R the weapon actor's constant turn on
//                        that socket, L the muzzle in the weapon actor's space (muzzle::local).
// Pure: host suite tools\tests\barrel-compose-tests.cpp.

#include "game/bioshock1r/arm_ik.h"

#include <cstdint>

namespace bvr::b1r::barrel_compose {

struct Socket {
    float p[3] = {};
    float q[4] = {0, 0, 0, 1};
    float scale = 1.0f; // of what hangs on it, when the gun's draw is corrected on top of the socket
    float rawP[3] = {}; // where the engine puts the weapon actor: the socket before that correction
    float rawQ[4] = {0, 0, 0, 1};
    uint64_t ms = 0;
    uint32_t serial = 0;
    bool late = false; // composed at the scene build: the pose that is drawn
};

constexpr float kMatchUu = 0.3f;  // the weapon actor is on its socket
constexpr float kStillDeg = 0.5f; // a turn about the socket does not move it: calibrate only on a gun holding still

// R from the weapon actor's placement, against whichever recent compose it was placed by (it lags). `dist` gets
// that compose's distance. Null on success, else why not.
inline const char* calibrate(const Socket* ring, int n, const float loc[3], const float q[4], float R[4], float* dist) {
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < n; ++i) {
        const float d = arm_ik::length(arm_ik::vec(ring[i].rawP) - arm_ik::vec(loc));
        if (d < bestD) { bestD = d; best = i; }
    }
    *dist = bestD;
    if (best < 0) return "no compose to match";
    if (!(bestD <= kMatchUu)) return "the weapon actor is not on the grip socket";
    const arm_ik::Quat bq = arm_ik::normalized(arm_ik::quat(ring[best].rawQ));
    for (int i = 0; i < n; ++i) {
        const arm_ik::Quat o = arm_ik::normalized(arm_ik::quat(ring[i].rawQ));
        float dot = 0.0f;
        for (int c = 0; c < 4; ++c) dot += o.v[c] * bq.v[c];
        if (2.0f * acosf(fminf(1.0f, fabsf(dot))) * 57.29578f > kStillDeg) return "the gun is turning";
    }
    const arm_ik::Quat r = arm_ik::normalized(arm_ik::mul(arm_ik::conj(bq), arm_ik::normalized(arm_ik::quat(q))));
    for (int c = 0; c < 4; ++c) R[c] = r.v[c];
    return nullptr;
}

// A weapon-actor direction in the world.
inline void direction(const Socket& s, const float R[4], const float v[3], float out[3]) {
    const arm_ik::Quat q = arm_ik::normalized(arm_ik::mul(arm_ik::quat(s.q), arm_ik::quat(R)));
    arm_ik::put(arm_ik::rotate(q, arm_ik::vec(v)), out);
}

// A weapon-actor point (DrawScale included) in the world.
inline void point(const Socket& s, const float R[4], const float L[3], float out[3]) {
    direction(s, R, L, out);
    for (int c = 0; c < 3; ++c) out[c] = s.p[c] + out[c] * s.scale;
}

} // namespace bvr::b1r::barrel_compose
