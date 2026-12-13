#include "game/bioshock1r/lens_water.h"

#include "core/util/log.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <cstdint>

namespace bvr::b1r::lens_water {
namespace {

// Width and height of the sheet. The game's covers 0.87 by 1.7 of the view's tangent.
constexpr float kGameWidth = 150.0f, kGameHeight = 300.0f, kWidth = 750.0f, kHeight = 750.0f;
constexpr uint64_t kSweepMs = 100; // the sheet at the start of the game comes 250 ms after its emitter
// The emitter at the start of the game and the one everywhere else, each with the sheet new ones are copied from.
constexpr const wchar_t* kClasses[2] = {L"FXClass.Int_SheetingWater", L"FXClass.sheetingwater"};
constexpr const wchar_t* kTemplates[2] = {L"FXClass.Int_SheetingWater.SpriteEmitter20",
                                          L"FXClass.sheetingwater.SpriteEmitter38"};

struct Emitters {
    uint8_t** data;
    int32_t num, max;
};

// The size tells the sheet from its splash sprites, and from one already widened.
bool widen(void* sprite) {
    const int32_t at = sprite ? script::property_offset(sprite, L"StartSizeRange") : -1;
    if (at < 0) return false;
    __try {
        float* size = reinterpret_cast<float*>(static_cast<uint8_t*>(sprite) + at); // X min, max, Y min, max, Z ...
        if (size[0] != kGameWidth || size[2] != kGameHeight) return false;
        size[0] = size[1] = kWidth;
        size[2] = size[3] = kHeight;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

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
            if (cls && (cls == classes[0] || cls == classes[1])) out[n++] = a;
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
    // A load brings the templates back as they were, and a saved game brings back an emitter of its own.
    void* classes[2];
    for (int i = 0; i < 2; ++i) {
        classes[i] = script::find_object(kClasses[i]);
        if (widen(script::find_object(kTemplates[i]))) BVR_LOG("[lenswater] %ls widened", kTemplates[i]);
    }
    if (!classes[0] && !classes[1]) return;
    void** actors = nullptr;
    int num = 0;
    if (!attach_census::level_actors(playerController, &actors, &num)) return;
    void* found[8];
    const int n = emitters_in(actors, num, classes, found, 8);
    for (int i = 0; i < n; ++i) {
        const int32_t at = script::property_offset(found[i], L"Emitters");
        void* sprites[8];
        const int count = at < 0 ? 0 : sprites_of(found[i], at, sprites, 8);
        for (int k = 0; k < count; ++k)
            if (widen(sprites[k])) BVR_LOG("[lenswater] a live %ls widened", patterns::object_class_name(found[i]));
    }
}

} // namespace bvr::b1r::lens_water
