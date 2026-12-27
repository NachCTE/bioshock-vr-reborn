#pragma once
// Which of the level's actors item_scale.cpp resizes, and to what. Pure, so tools/tests/item-size-tests.cpp covers it.

#include <cwchar>

namespace bvr::b1r::item_size {

enum class Kind { None, Pickup, SplicerWrench };

// Pickup: every subclass of ShockGame's Pickup that is placed or dropped in the maps, plus the collectibles.
inline Kind kind_of(const wchar_t* cls) {
    if (!cls) return Kind::None;
    const size_t len = wcslen(cls);
    if ((len >= 6 && !_wcsicmp(cls + len - 6, L"Pickup")) || !_wcsicmp(cls, L"Smoking_Pipe") ||
        !_wcsnicmp(cls, L"NarrativeCollectibleItem", 24))
        return Kind::Pickup;
    return _wcsicmp(cls, L"SpawnedMeleeThugWrench") ? Kind::None : Kind::SplicerWrench;
}

// A splicer's wrench is a longer mesh than the player's: 61.0 UU against 49.8, both along their longest side.
// Every other splicer weapon that the player also holds is the shorter of the two, so those stay as they are.
constexpr float kPlayerWrenchToSplicers = 49.8f / 61.0f;

// A size over the class's own DrawScale. `pickups` is that of the pickups, `heldWeapon` the one the weapon in the
// player's hand is drawn at: the wrench a splicer drops is then as long as the player's.
inline float factor(Kind kind, float pickups, float heldWeapon) {
    switch (kind) {
    case Kind::Pickup: return pickups;
    case Kind::SplicerWrench: return heldWeapon * kPlayerWrenchToSplicers;
    default: return 1.0f;
    }
}

} // namespace bvr::b1r::item_size
