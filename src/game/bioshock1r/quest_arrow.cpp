#include "game/bioshock1r/quest_arrow.h"

#include "core/util/log.h"
#include "game/bioshock1r/bones.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/quest_arrow_place.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::quest_arrow {
namespace {

bool copy(void* to, const void* from, size_t n) {
    __try {
        memcpy(to, from, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T read(const void* base, int32_t off) {
    T v{};
    if (base) copy(&v, static_cast<const uint8_t*>(base) + off, sizeof v);
    return v;
}

bool is(const void* object, int32_t off, float v) { return fabsf(read<float>(object, off) - v) < 0.001f; }

// A field still at the game's own value.
void grow(void* object, int32_t off, float game) {
    const float v = game * kFarther;
    if (is(object, off, game)) copy(static_cast<uint8_t*>(object) + off, &v, sizeof v);
}

// The player's four offsets (screen shape, pad or mouse), in one object.
void move_offsets(void* object, const int32_t (&offs)[4]) {
    for (int32_t off : offs) {
        float v[3];
        auto* at = static_cast<uint8_t*>(object) + off;
        if (object && copy(v, at, sizeof v) && move_out(v)) copy(at, v, sizeof v);
    }
}

} // namespace

// Class defaults and live objects alike: the arrow's animation takes its size from the class default on every step.
void tick(void* pawn) {
    static void* s_pawn = nullptr;
    static int32_t s_offs[4], s_arrowAt = -1, s_pulseAt = 0;
    static float s_size = 0, s_pulse = 0; // the arrow's class values as the game has them; 0 = not read yet
    if (!pawn || !script::ready() || !script::properties_ready(pawn)) return;
    if (pawn != s_pawn) {
        static const wchar_t* const kNames[4] = {L"GPSOffsetWidescreenPC", L"GPSOffsetPC", L"GPSOffsetWidescreen", L"GPSOffset"};
        s_arrowAt = script::property_offset(pawn, L"GPSArrow");
        for (int i = 0; i < 4; ++i)
            if ((s_offs[i] = script::property_offset(pawn, kNames[i])) < 0) s_arrowAt = -1;
        s_pawn = pawn;
    }
    void* arrow = s_arrowAt < 0 ? nullptr : read<void*>(pawn, s_arrowAt);
    void* defaults = arrow ? script::class_defaults(read<void*>(arrow, patterns::kUObjectClassOffset)) : nullptr;
    if (!defaults) return;
    if (!s_size) {
        // How much the pulse adds to the size, in the size's own units.
        s_pulseAt = script::property_offset(arrow, L"PulseSizeModifier");
        const float size = read<float>(defaults, patterns::kActorDrawScaleOffset);
        if (s_pulseAt < 0 || !(size > 0.01f && size < 2.0f)) return;
        s_size = size;
        s_pulse = read<float>(defaults, s_pulseAt);
        BVR_LOG("[arrow] the quest arrow stands %.0f times farther out and is as many times bigger (class size %.3f)",
                kFarther, size);
    }
    grow(defaults, patterns::kActorDrawScaleOffset, s_size);
    grow(defaults, s_pulseAt, s_pulse);
    grow(arrow, s_pulseAt, s_pulse);
    // One that is not in its animation keeps the size it was loaded with.
    if (is(arrow, patterns::kActorDrawScaleOffset, s_size)) bones::write_draw_scale(arrow, s_size * kFarther);
    move_offsets(script::class_defaults(read<void*>(pawn, patterns::kUObjectClassOffset)), s_offs);
    move_offsets(pawn, s_offs);
}

} // namespace bvr::b1r::quest_arrow
