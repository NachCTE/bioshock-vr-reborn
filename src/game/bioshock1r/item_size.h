#pragma once
// Which of the level's actors item_scale.cpp resizes, and to what. Pure, so tools/tests/item-size-tests.cpp covers it.

#include <cwchar>

namespace bvr::b1r::item_size {

// Weapons that lie about larger than the same weapon in the player's hand. Lengths in UU along the longest side:
// `held` of the player's mesh (gun_geometry.h's boxes), `mesh` of the one on the floor. They are the same models at
// another size. The other weapons' pickups come out no longer than the held ones, so they are sized as pickups.
struct HeldTwin {
    const wchar_t* cls;
    float held, mesh;
};
inline constexpr HeldTwin kHeldTwins[] = {
    {L"SpawnedMeleeThugWrench", 49.8f, 61.0f}, // a splicer's
    {L"WrenchPickup", 49.8f, 100.6f},
    {L"PistolPickup", 48.0f, 31.4f}, // draws the splicers' pistol, at a class DrawScale of 2
    {L"PistolAndStandardBulletPickup", 48.0f, 31.4f},
    {L"GrenadeLauncherPickup", 82.4f, 124.7f},
    {L"GrenadeLauncherAndFragGrenadesPickup", 82.4f, 124.7f},
};

struct Rule {
    bool resized;
    float ofHeld; // the DrawScale at which it is as long as the held weapon at 1.0; 0 = sized as a pickup
    bool camera;  // the research camera: the mod draws this very mesh in the hand
};

// Pickups: every subclass of ShockGame's Pickup that is placed or dropped in the maps, plus the collectibles. And
// the flashlight splicers carry and drop: 62.4 UU long, and the player holds none to compare it with.
inline Rule rule_of(const wchar_t* cls) {
    if (!cls) return {false, 0.0f, false};
    if (!_wcsicmp(cls, L"ResearchCameraAndFilmPickup")) return {true, 0.0f, true};
    for (const HeldTwin& t : kHeldTwins)
        if (!_wcsicmp(cls, t.cls)) return {true, t.held / t.mesh, false};
    const size_t len = wcslen(cls);
    return {(len >= 6 && !_wcsicmp(cls + len - 6, L"Pickup")) || !_wcsicmp(cls, L"Smoking_Pipe") ||
                !_wcsicmp(cls, L"SpawnedMeleeThugFlashlight") ||
                !_wcsnicmp(cls, L"NarrativeCollectibleItem", 24),
            0.0f, false};
}

// The DrawScale to write. `pickups` is the pickups' size over their class's own DrawScale, `heldWeapon` the one the
// weapon in the player's hand is drawn at, `heldCamera` the research camera's.
inline float draw_scale(const Rule& rule, float classDefault, float pickups, float heldWeapon, float heldCamera) {
    if (rule.camera) return heldCamera;
    return rule.ofHeld > 0.0f ? rule.ofHeld * heldWeapon : classDefault * pickups;
}

} // namespace bvr::b1r::item_size
