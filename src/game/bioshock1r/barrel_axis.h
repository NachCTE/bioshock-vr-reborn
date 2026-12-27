#pragma once
// Which axis of a held gun runs along its barrel (aim.cpp). Pure: host suite tools\tests\barrel-axis-tests.cpp.

namespace bvr::b1r::barrel_axis {

constexpr int kNone = 6; // no axis fits: the direction stays the controller's

// The signed axis of `axes` nearest `fwd` (0..5 = +X -X +Y -Y +Z -Z) and its dot; -1 when the
// set is degenerate.
inline int nearest(const float axes[3][3], const float fwd[3], float* dot) {
    if (axes[0][0] == 0.0f && axes[0][1] == 0.0f && axes[0][2] == 0.0f) return -1;
    int best = -1;
    float bestDot = -2.0f;
    for (int k = 0; k < 6; ++k) {
        const float* v = axes[k / 2];
        const float d = (k & 1 ? -1.0f : 1.0f) * (v[0] * fwd[0] + v[1] * fwd[1] + v[2] * fwd[2]);
        if (d > bestDot) { bestDot = d; best = k; }
    }
    *dot = bestDot;
    return best;
}

// The gun body's +X is the barrel on every BS1 gun. It is never picked by the fire ray: that ray is
// itself locked to the last pick, so one wrong pick (a gun still open from a cancelled reload, a fast
// hand mid equip) agreed with itself and passed on to every gun drawn after it (#217).
// `*socket` is the muzzle socket's axis nearest that +X and `*dot` how near: the pick when `useSocket`.
inline int pick(const float socketAxes[3][3], const float bodyAxes[3][3], bool useSocket, int* socket, float* dot) {
    *socket = nearest(socketAxes, bodyAxes[0], dot);
    return !useSocket ? 0 : *socket >= 0 && *dot >= 0.5f ? *socket : kNone;
}

} // namespace bvr::b1r::barrel_axis
