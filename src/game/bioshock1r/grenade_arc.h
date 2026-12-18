#pragma once
// The grenade launcher's flight path, for the aim dots (2026-12-18, issue #72). Pure; host-tested by
// tools/tests/grenade-arc-tests.cpp. aim.cpp samples the path, cuts it where the engine's trace meets the world and
// hands it to laser_draw, which places the dots along it instead of along the straight fire ray.
//
// Per ammo type: the speed the projectile leaves the launcher at and whether gravity pulls it. The numbers and the
// gravity are derived in docs/bioshock1/engine/aim-and-fire.md ("The grenade launcher's flight path").

#include <math.h>
#include <string.h>

namespace bvr::b1r::grenade_arc {

struct Ammo {
    const char* name; // the ammo class (the weapon's CurrentAmmoSelection)
    float speedUu;    // launch speed, UU/s
    bool falls;       // false: it flies straight, and the dots stay on the straight ray
};

inline constexpr Ammo kAmmo[] = {
    {"GrenadeLauncher_FragGrenade", 2200.0f, true},
    {"GrenadeLauncher_StickyGrenade", 2200.0f, true},
    {"GrenadeLauncher_RPG", 1000.0f, false}, // measured: flies straight, gravity does not pull it
};

// The pull on a falling projectile, UU/s^2 (down, -Z): the level's HavokGravity is in Havok units, 50 UU each.
// kGravityUu is what VRTest sets (-15), the fallback while the level cannot be read.
inline constexpr float kHavokUu = 50.0f;
inline constexpr float kGravityUu = 750.0f;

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

// Where the projectile is `t` seconds after it left `o` along unit `d` at `speed`, pulled down by `g`.
inline void at(const float o[3], const float d[3], float speed, float g, float t, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = o[k] + d[k] * speed * t;
    out[2] -= 0.5f * g * t * t;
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

// The flight from `o` along unit `d`, cut at the first surface: kPoints samples kStepS apart, each chord asked of
// `hit(from, unitDir, len)` - the distance along it to a surface, or >= len when there is none. Fills pts and returns
// how many points the path has (its last is the hit, or the 3 s point).
template <class Hit>
int trace(const float o[3], const float d[3], float speed, float g, Hit hit, float (*pts)[3]) {
    memcpy(pts[0], o, sizeof(float) * 3);
    for (int i = 1; i < kPoints; ++i) {
        at(o, d, speed, g, kStepS * static_cast<float>(i), pts[i]);
        float u[3] = {pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1], pts[i][2] - pts[i - 1][2]};
        const float len = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (len <= 0.0f) return i;
        for (float& c : u) c /= len;
        const float h = hit(pts[i - 1], u, len);
        if (h >= 0.0f && h < len) {
            for (int k = 0; k < 3; ++k) pts[i][k] = pts[i - 1][k] + u[k] * h;
            return i + 1;
        }
    }
    return kPoints;
}

} // namespace bvr::b1r::grenade_arc
