#pragma once
// The grenade launcher's flight path, for the aim dots (2026-12-18, issue #72). Pure; host-tested by
// tools/tests/grenade-arc-tests.cpp. aim.cpp samples the path, cuts it where the engine's trace meets the world and
// hands it to laser_draw, which places the dots along it instead of along the straight fire ray.
//
// Per ammo type: the speed the projectile leaves the launcher at, whether gravity pulls it and how much Havok damps it.
// The numbers, the gravity and the step are derived in docs/bioshock1/engine/aim-and-fire.md ("The grenade launcher's
// flight path").

#include <math.h>
#include <string.h>

namespace bvr::b1r::grenade_arc {

struct Ammo {
    const char* name; // the ammo class (the weapon's CurrentAmmoSelection)
    float speedUu;    // launch speed, UU/s
    bool falls;       // false: it flies straight, and the dots stay on the straight ray
    float damping;    // Havok linear damping, 1/s: each step keeps (1 - damping * kStepHavokS) of the speed
    float radiusUu;   // how far its body reaches below its centre: it lands when that point meets a surface
};

inline constexpr Ammo kAmmo[] = {
    // measured: its Havok data damps it, the mine's does not; its centre stays 10 UU above the floor it lies on
    {"GrenadeLauncher_FragGrenade", 2200.0f, true, 1.0f, 10.0f},
    {"GrenadeLauncher_StickyGrenade", 2200.0f, true, 0.0f, 0.0f}, // measured: its centre sticks on the surface
    {"GrenadeLauncher_RPG", 1000.0f, false, 0.0f, 0.0f},          // measured: flies straight, gravity does not pull it
};

// The pull on a falling projectile, UU/s^2 (down, -Z): the level's HavokGravity is in Havok units, 50 UU each.
// kGravityUu is what VRTest sets (-15), the fallback while the level cannot be read.
inline constexpr float kHavokUu = 50.0f;
inline constexpr float kGravityUu = 750.0f;

// Havok moves the projectile in fixed steps of 1/60 s: gravity, then damping, then the move (measured to 0.2 UU).
inline constexpr float kStepHavokS = 1.0f / 60.0f;

// The dots and the beam start this far along the path (metres). The straight laser starts 5 cm out; on the
// launcher, its long barrel covers that stretch, and the dots there were drawn over the gun instead of hidden by it.
inline constexpr float kClearM = 0.5f;

// The path is sampled this often and this long: kPoints points, kStepS apart (3 s of flight).
inline constexpr int kPoints = 25;
inline constexpr float kStepS = 0.125f;

// The ammo `name` names, or null (another gun's ammo, an unknown type).
inline const Ammo* find(const char* name) {
    if (!name) return nullptr;
    for (const Ammo& a : kAmmo)
        if (!strcmp(a.name, name)) return &a;
    return nullptr;
}

// Where the projectile is `t` seconds after it left `o` along unit `d` at `speed`, pulled down by `g` and damped by
// `damping`: Havok's steps summed in closed form, exact at every whole step and smooth between them.
inline void at(const float o[3], const float d[3], float speed, float g, float damping, float t, float out[3]) {
    const float h = kStepHavokS, n = t / h, a = 1.0f - damping * h;
    // After n steps the launch speed has carried it h * (a + a^2 + ... + a^n), gravity has pulled it down
    // g h^2 * (that sum for 1, 2, ... n steps).
    float carried = n, pulled = 0.5f * n * (n + 1.0f);
    if (damping > 0.0f) {
        carried = a * (1.0f - powf(a, n)) / (1.0f - a);
        pulled = a * (n - carried) / (1.0f - a);
    }
    for (int k = 0; k < 3; ++k) out[k] = o[k] + d[k] * speed * h * carried;
    out[2] -= g * h * h * pulled;
}

// The path's length along pts[0..n-1].
inline float length(const float (*pts)[3], int n) {
    float s = 0.0f;
    for (int i = 1; i < n; ++i) {
        const float dx = pts[i][0] - pts[i - 1][0], dy = pts[i][1] - pts[i - 1][1], dz = pts[i][2] - pts[i - 1][2];
        s += sqrtf(dx * dx + dy * dy + dz * dz);
    }
    return s;
}

// The point `s` along the path pts[0..n-1] (n >= 1); its first point below 0, its last past the end.
inline void along(const float (*pts)[3], int n, float s, float out[3]) {
    for (int i = 1; i < n; ++i) {
        const float dx = pts[i][0] - pts[i - 1][0], dy = pts[i][1] - pts[i - 1][1], dz = pts[i][2] - pts[i - 1][2];
        const float seg = sqrtf(dx * dx + dy * dy + dz * dz);
        if (s <= seg && seg > 0.0f) {
            const float f = s < 0.0f ? 0.0f : s / seg;
            out[0] = pts[i - 1][0] + dx * f;
            out[1] = pts[i - 1][1] + dy * f;
            out[2] = pts[i - 1][2] + dz * f;
            return;
        }
        s -= seg;
    }
    memcpy(out, pts[n - 1], sizeof(float) * 3);
}

// The flight of `a` from `o` along unit `d` under `g`, cut where it lands: kPoints samples kStepS apart, each chord
// (lowered by the body's radius) asked of `hit(from, unitDir, len)` - the distance along it to a surface, or >= len
// when there is none. Fills pts and returns how many points the path has (its last is the landing point, or the 3 s
// point).
template <class Hit>
int trace(const float o[3], const float d[3], const Ammo& a, float g, Hit hit, float (*pts)[3]) {
    memcpy(pts[0], o, sizeof(float) * 3);
    for (int i = 1; i < kPoints; ++i) {
        at(o, d, a.speedUu, a.falls ? g : 0.0f, a.damping, kStepS * static_cast<float>(i), pts[i]);
        float u[3] = {pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1], pts[i][2] - pts[i - 1][2]};
        const float len = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (len <= 0.0f) return i;
        for (float& c : u) c /= len;
        // The chord the bottom of the body sweeps; where it meets a surface is where the projectile lands.
        const float low[3] = {pts[i - 1][0], pts[i - 1][1], pts[i - 1][2] - a.radiusUu};
        const float h = hit(low, u, len);
        if (h >= 0.0f && h < len) {
            for (int k = 0; k < 3; ++k) pts[i][k] = low[k] + u[k] * h;
            return i + 1;
        }
    }
    return kPoints;
}

} // namespace bvr::b1r::grenade_arc
