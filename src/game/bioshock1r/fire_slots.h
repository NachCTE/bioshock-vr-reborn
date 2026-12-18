#pragma once
// What the engine put in each 12-byte out-param of the two GetPerfectFireStart seams, pure.
// Host-tested by tools\tests\fire-slots-tests.cpp; aim.cpp's substitute() writes the hand's ray by this kind.
//
// Decided from the value, because the fire-start functions hand back a mix and the order differs
// between the weapon and the ability signature:
//   FRotator - three rotation-unit int32s (65536 per turn). Their FLOAT
//              reinterpretation is a denormal, which is why a rotator prints as
//              "0.000 0.000 0.000" - the trap that cost session 10 a detour.
//   FVector direction - ordinary floats, length ~1.
//   FVector position  - ordinary floats, thousands of Unreal units.

#include <cstdint>
#include <cstring>

namespace bvr::b1r::fire_slots {

enum SlotKind { kUnused, kRotator, kDirection, kPosition };

inline SlotKind classify_slot(const float v[3]) {
    int32_t i[3];
    memcpy(i, v, sizeof i);
    if (i[0] == 0 && i[1] == 0 && i[2] == 0) return kUnused;
    bool allSmallInts = true;
    for (int k = 0; k < 3; ++k) {
        int32_t a = i[k] < 0 ? -i[k] : i[k];
        if (a > (1 << 21)) allSmallInts = false; // 2 million rot units is nonsense
    }
    if (allSmallInts) return kRotator;
    float len2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    return len2 < 4.0f ? kDirection : kPosition;
}

// Both seams hand the fire rotation back in out-param B (index 1), weapon and ability alike.
inline constexpr int kRotatorIndex = 1;

// classify_slot for out-param `index` of a fire seam. An all-zero B is the rotator of a view that
// looks exactly along +X with zero pitch (the simulator's start), not an unused slot (issue #162).
inline SlotKind classify_out(const float v[3], int index) {
    SlotKind k = classify_slot(v);
    return k == kUnused && index == kRotatorIndex ? kRotator : k;
}

} // namespace bvr::b1r::fire_slots
