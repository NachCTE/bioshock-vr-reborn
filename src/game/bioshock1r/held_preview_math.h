#pragma once
// The camera of the F10 picture of the hands and the held gun (held_preview.cpp). PURE: no engine reads, no D3D;
// tools\tests\held-preview-tests.cpp runs it on the host.
//
// Everything is framed from R_grip, the frame a gun hangs on in the palm (camera_render::grip_frame): X along the
// barrel, Y to the side, Z up, mesh units. So the picture stands still however the hand is held, and shows what the
// size and offset settings do to the hand and the gun.
#include "game/bioshock1r/gun_geometry.h"
#include "game/bioshock1r/mirror_math.h"

#include <cmath>

namespace bvr::b1r::held_preview {

using arm_ik::Vec;

struct Subject {
    Vec centre;   // from R_grip
    float radius; // what the picture must hold
};
inline constexpr Subject kHand{{-1.0f, 0.0f, -1.0f}, 21.0f};
// A gun with no measured box (the wrench, the research camera).
inline constexpr Subject kSmallGun{{4.0f, 0.0f, 8.0f}, 30.0f};

// The gun by its class name. Its box is given in the frame of one of its bones, with R_grip's place in that frame; the
// guns' rest bones are parallel, so a point goes from one to the other by the offset alone.
inline Subject gun_subject(const wchar_t* cls) {
    const gun_geometry::Bounds* b = cls ? gun_geometry::find_bounds(cls) : nullptr;
    if (!b) return kSmallGun;
    const auto is = [](const char* a, const char* c) {
        while (*a && *a == *c) ++a, ++c;
        return *a == *c;
    };
    const Vec grip = is(b->ref, "R_grip") ? b->refAt : Vec{0, 0, 0};
    return {(b->lo + b->hi) * 0.5f - grip, arm_ik::length(b->hi - b->lo) * 0.5f};
}

struct View {
    float yawDeg = 60.0f;   // where the camera stands round the hand: 0 ahead of the muzzle, 90 on the Y side
    float pitchDeg = 15.0f; // above
};
inline constexpr float kFovDeg = 24.0f;

// The hands' mesh space to the picture's clip space, as four rows (clip = dot(row, float4(p, 1))). `grip` is R_grip of
// the hand shown, in mesh space; its scale is dropped, so a bigger hand is a bigger picture. A left hand's `grip` is a
// reflection (camera_render::grip_frame), so it is seen mirrored: the same view of the other hand. False: no such frame.
inline bool picture_rows(const mirror::Aff& grip, const Subject& s, const View& v, float rows[4][4]) {
    const float d = mirror::det(grip.R);
    if (!(std::fabs(d) > 1e-9f)) return false;
    mirror::Aff unit = grip, inv;
    const float k = 1.0f / std::cbrt(std::fabs(d));
    for (float& r : unit.R) r *= k;
    if (!mirror::inverse(unit, &inv)) return false;
    constexpr float kRad = 3.14159265f / 180.0f;
    const float cy = std::cos(v.yawDeg * kRad), sy = std::sin(v.yawDeg * kRad);
    const float cp = std::cos(v.pitchDeg * kRad), sp = std::sin(v.pitchDeg * kRad);
    const float f[3] = {-cp * cy, -cp * sy, -sp}; // into the picture
    const float up[3] = {-sp * cy, -sp * sy, cp};
    // Left-handed axes, like the engine's: right = up x forward.
    const float side = d < 0 ? -1.0f : 1.0f;
    const float r[3] = {side * (up[1] * f[2] - up[2] * f[1]), side * (up[2] * f[0] - up[0] * f[2]),
                        side * (up[0] * f[1] - up[1] * f[0])};
    const float half = kFovDeg * 0.5f * kRad, zoom = 1.0f / std::tan(half);
    const float away = s.radius / std::sin(half), nearZ = away * 0.2f, farZ = away * 4.0f;
    const float a = farZ / (farZ - nearZ);
    const float c[3] = {s.centre.x, s.centre.y, s.centre.z};
    const float* axes[3] = {r, up, f};
    float view[3][4]; // mesh space to camera space
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            view[i][j] = axes[i][0] * inv.R[j] + axes[i][1] * inv.R[3 + j] + axes[i][2] * inv.R[6 + j];
        view[i][3] = axes[i][0] * (inv.t[0] - c[0]) + axes[i][1] * (inv.t[1] - c[1]) + axes[i][2] * (inv.t[2] - c[2]);
    }
    view[2][3] += away;
    for (int j = 0; j < 4; ++j) {
        rows[0][j] = zoom * view[0][j];
        rows[1][j] = zoom * view[1][j];
        rows[2][j] = a * view[2][j] - (j == 3 ? a * nearZ : 0.0f);
        rows[3][j] = view[2][j];
    }
    return true;
}

} // namespace bvr::b1r::held_preview
