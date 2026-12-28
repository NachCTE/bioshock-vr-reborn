#include "game/bioshock1r/lens_effects.h"

#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/lens_effects_plan.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <cstdint>

namespace bvr::b1r::lens_effects {
namespace {

constexpr uint64_t kSweepMs = 100; // the water at the start of the game comes 250 ms after its emitter
// Every emitter class of FXClass with a sprite in the camera's space.
constexpr const wchar_t* kClasses[] = {
    L"FXClass.sheetingwater", L"FXClass.Int_SheetingWater", L"FXClass.ScreenDrips", L"FXClass.Int_Drips",
    L"FXClass.Rec_EyeVeins", L"FXClass.Rec_FrostOver", L"FXClass.Med_HeadSteam",
    L"FXClass.Damage_Left", L"FXClass.Damage_Right", L"FXClass.PlayerDeathOverlay", L"FXClass.GhostStatic",
    L"FXClass.GathererSaveWhiteOut", L"FXClass.GathererHarvestBlood", L"FXClass.GathererSlugSpray",
    L"FXClass.Int_blackout", L"FXClass.Int_TitleCard",
    // the memory flashbacks
    L"FXClass.FB_Family", L"FXClass.FB_Farm", L"FXClass.FB_Father", L"FXClass.FB_HighJack", L"FXClass.FB_Lab",
    L"FXClass.FB_Mom", L"FXClass.FB_Plane", L"FXClass.FB_PlaneBoard", L"FXClass.RYFB_Family", L"FXClass.RYFB_Family_2",
    L"FXClass.RYFB_Farm", L"FXClass.RYFB_Hijack", L"FXClass.RYFB_Lab", L"FXClass.RYFB_Plane"};
constexpr int kClassCount = static_cast<int>(sizeof kClasses / sizeof kClasses[0]);

struct Emitters {
    uint8_t** data;
    int32_t num, max;
};

bool lay_out(void* sprite, bool inView) {
    if (!sprite) return false;
    const int32_t size = script::property_offset(sprite, L"StartSizeRange"), at = script::property_offset(sprite, L"StartLocationRange"),
                  offset = script::property_offset(sprite, L"StartLocationOffset"),
                  space = script::property_offset(sprite, L"CoordinateSystem"), count = script::property_offset(sprite, L"MaxParticles");
    if (size < 0 || at < 0 || offset < 0 || space < 0 || count < 0) return false;
    __try {
        auto* p = static_cast<uint8_t*>(sprite);
        return lay_out(Sprite{reinterpret_cast<Range*>(p + size), reinterpret_cast<Range*>(p + at),
                                reinterpret_cast<float*>(p + offset), p[space], *reinterpret_cast<int32_t*>(p + count)}, inView);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// AEmitter::Emitters, of an actor or of a class's defaults.
int sprites_of(void* actor, int32_t emittersAt, void** out, int cap) {
    __try {
        const auto& list = *reinterpret_cast<Emitters*>(static_cast<uint8_t*>(actor) + emittersAt);
        int n = 0;
        for (; n < list.num && n < cap; ++n) out[n] = list.data[n];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// One guard for the whole list.
int emitters_in(void** actors, int num, void* const* classes, void** out, int cap) {
    int n = 0;
    __try {
        for (int i = 0; i < num && n < cap; ++i) {
            auto* a = static_cast<uint8_t*>(actors[i]);
            if (!a) continue;
            void* cls = *reinterpret_cast<void**>(a + patterns::kUObjectClassOffset);
            for (int k = 0; cls && k < kClassCount; ++k)
                if (cls == classes[k]) { out[n++] = a; break; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

} // namespace

void tick(void* playerController) {
    static uint64_t next = 0;
    const uint64_t now = GetTickCount64();
    if (now < next) return;
    next = now + kSweepMs;
    // Both the sprites new emitters are copied from, which a load brings back as they were, and the emitters in the level:
    // a saved game brings back its own.
    const bool inView = !vr::cinematic_active();
    int templates = 0, live = 0;
    const auto lay = [inView](void* emitter, int32_t at) {
        void* sprites[8];
        const int count = emitter && at >= 0 ? sprites_of(emitter, at, sprites, 8) : 0;
        int changed = 0;
        for (int k = 0; k < count; ++k) changed += lay_out(sprites[k], inView);
        return changed;
    };
    void* classes[kClassCount];
    bool any = false;
    for (int i = 0; i < kClassCount; ++i) {
        classes[i] = script::find_object(kClasses[i]);
        if (!classes[i]) continue;
        any = true;
        templates += lay(script::class_defaults(classes[i]), script::class_property_offset(classes[i], L"Emitters"));
    }
    if (!any) return;
    void** actors = nullptr;
    int num = 0;
    void* found[16];
    const int n = attach_census::level_actors(playerController, &actors, &num) ? emitters_in(actors, num, classes, found, 16) : 0;
    for (int i = 0; i < n; ++i) live += lay(found[i], script::property_offset(found[i], L"Emitters"));
    if (templates || live)
        BVR_LOG("[lens] %d effect sprite(s) and %d in the level: %s", templates, live, inView ? "over the whole view" : "as on a monitor");
}

} // namespace bvr::b1r::lens_effects
