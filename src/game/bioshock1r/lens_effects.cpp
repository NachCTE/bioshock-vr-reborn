#include "game/bioshock1r/lens_effects.h"

#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"
#include "game/bioshock1r/aim.h"
#include "game/bioshock1r/attach_census.h"
#include "game/bioshock1r/bones.h"
#include "game/bioshock1r/lens_effects_plan.h"
#include "game/bioshock1r/patterns.h"
#include "game/bioshock1r/script_call.h"

#include <windows.h>

#include <MinHook.h>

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
    // the memory flashbacks: kPhotoClasses
    L"FXClass.FB_Family", L"FXClass.FB_Farm", L"FXClass.FB_Father", L"FXClass.FB_HighJack", L"FXClass.FB_Lab",
    L"FXClass.FB_Mom", L"FXClass.FB_Plane", L"FXClass.FB_PlaneBoard", L"FXClass.RYFB_Family", L"FXClass.RYFB_Family_2",
    L"FXClass.RYFB_Farm", L"FXClass.RYFB_Hijack", L"FXClass.RYFB_Lab", L"FXClass.RYFB_Plane"};
constexpr uint8_t kAlphaBlend = 1; // EFrameBufferBlending
constexpr int kClassCount = static_cast<int>(sizeof kClasses / sizeof kClasses[0]), kPhotoClasses = 14;

struct Emitters {
    uint8_t** data;
    int32_t num, max;
};
struct ColorKeys {
    ColorKey* data;
    int32_t num, max;
};

struct SizeKeys {
    struct { float time, size; } *data;
    int32_t num, max;
};

// The ColorScale of a flash in a flashback; null for a photo.
ColorKey* flash_keys(uint8_t* sprite) {
    const int32_t at = script::property_offset(sprite, L"ColorScale");
    if (at < 0) return nullptr;
    const auto& keys = *reinterpret_cast<ColorKeys*>(sprite + at);
    return keys.data && keys.num == kFlashKeys ? keys.data : nullptr;
}

bool is_flash(void* sprite) {
    __try {
        return !sprite || flash_keys(static_cast<uint8_t*>(sprite));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

// How a photo lies on its sprite; null if its material is the texture itself, which fills it.
TextureScale* texture_scale(void* sprite) {
    const int32_t material = script::property_offset(sprite, L"Material");
    if (material < 0) return nullptr;
    __try {
        auto* shader = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(sprite) + material);
        const int32_t animator = shader ? script::property_offset(shader, L"DiffuseTextureAnimator") : -1;
        auto* scalar = animator < 0 ? nullptr : *reinterpret_cast<uint8_t**>(shader + animator);
        const int32_t scale = scalar ? script::property_offset(scalar, L"ScaleU") : -1;
        return scale < 0 ? nullptr : reinterpret_cast<TextureScale*>(scalar + scale); // ScaleU, ScaleV, CenterU, CenterV
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The template of a flashback has its photos first, then a flash for each and one more. The first flash goes behind them all.
bool back_photos(void* defaults, int32_t emittersAt) {
    __try {
        const auto& list = *reinterpret_cast<Emitters*>(static_cast<uint8_t*>(defaults) + emittersAt);
        int photos = 0;
        while (photos < list.num && !flash_keys(list.data[photos])) ++photos;
        if (photos == 0 || photos >= list.num - 1) return false; // done, or not the shape known
        uint8_t *flash = list.data[photos], *photo = list.data[0];
        const auto at = [flash](const wchar_t* name) { return script::property_offset(flash, name); };
        const int32_t colors = at(L"ColorScale"), repeats = at(L"ColorScaleRepeats"), life = at(L"LifetimeRange"), delay = at(L"InitialDelayRange"),
                      material = at(L"Material"), size = at(L"StartSizeRange"), scale = at(L"SizeScale"), offset = at(L"StartLocationOffset"),
                      blending = at(L"Blending");
        if (colors < 0 || repeats < 0 || life < 0 || delay < 0 || material < 0 || size < 0 || scale < 0 || offset < 0 || blending < 0) return false;
        const auto& photoKeys = *reinterpret_cast<ColorKeys*>(photo + colors);
        const float lasts = reinterpret_cast<Range*>(photo + life)->max;
        const float every = photos > 1 ? reinterpret_cast<Range*>(list.data[1] + delay)->min : lasts;
        if (!photoKeys.data || photoKeys.num != 2 || lasts <= 0) return false;
        make_backdrop(flash_keys(flash), photoKeys.data, photos, lasts, every, *reinterpret_cast<Range*>(flash + life), *reinterpret_cast<float*>(flash + repeats));
        // A flash adds light and hides nothing. A photo with a shader is solid. Four flashbacks have a plain texture, which lets
        // the world through: with a full alpha it is solid too. (Overwriting is drawn after the flashes and hides them.)
        *reinterpret_cast<void**>(flash + material) = *reinterpret_cast<void**>(photo + material);
        for (int i = 0; i <= photos; ++i) {
            const auto& keys = *reinterpret_cast<ColorKeys*>(list.data[i] + colors);
            for (int32_t k = 0; keys.data && k < keys.num; ++k) keys.data[k].c[3] = 255;
            list.data[i][blending] = kAlphaBlend;
        }
        auto* sizes = reinterpret_cast<Range*>(flash + size);
        const auto& grows = *reinterpret_cast<SizeKeys*>(flash + scale);
        for (int k = 0; k < 2; ++k) {
            sizes[k] = {kBackdrop, kBackdrop};
            reinterpret_cast<float*>(flash + offset)[k] = kBackdropAt;
        }
        for (int32_t k = 0; grows.data && k < grows.num; ++k) grows.data[k].size = 1.0f;
        for (int i = photos; i > 0; --i) list.data[i] = list.data[i - 1];
        list.data[0] = flash;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool lay_out(void* sprite, bool inView, float photo) {
    if (!sprite) return false;
    const int32_t size = script::property_offset(sprite, L"StartSizeRange"), at = script::property_offset(sprite, L"StartLocationRange"),
                  offset = script::property_offset(sprite, L"StartLocationOffset"),
                  space = script::property_offset(sprite, L"CoordinateSystem"), count = script::property_offset(sprite, L"MaxParticles"),
                  scale = script::property_offset(sprite, L"SizeScale");
    if (size < 0 || at < 0 || offset < 0 || space < 0 || count < 0 || scale < 0) return false;
    __try {
        auto* p = static_cast<uint8_t*>(sprite);
        const auto& keys = *reinterpret_cast<SizeKeys*>(p + scale);
        float grown = 0;
        for (int32_t k = 0; keys.data && k < keys.num; ++k) grown = keys.data[k].size > grown ? keys.data[k].size : grown;
        return lay_out(Sprite{reinterpret_cast<Range*>(p + size), reinterpret_cast<Range*>(p + at),
                                reinterpret_cast<float*>(p + offset), p[space], *reinterpret_cast<int32_t*>(p + count), grown > 0 ? grown : 1.0f}, inView, photo);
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
int emitters_in(void** actors, int num, void* const* classes, void** out, int* kind, int cap) {
    int n = 0;
    __try {
        for (int i = 0; i < num && n < cap; ++i) {
            auto* a = static_cast<uint8_t*>(actors[i]);
            if (!a) continue;
            void* cls = *reinterpret_cast<void**>(a + patterns::kUObjectClassOffset);
            for (int k = 0; cls && k < kClassCount; ++k)
                if (cls == classes[k]) { kind[n] = k; out[n++] = a; break; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

struct Aimed { // Telekinesis' effects on the hands, now
    void* actor[4];
    void* cls[4];
    void* funnel; // the class of the one that is a mesh
    void* hands;
    int32_t baseAt;
    int n, hand;
    bool grow; // not made larger yet
} g_aimed;

bool hangs_on(void* actor, void* cls, void* hands, int32_t baseAt) {
    __try {
        auto* a = static_cast<uint8_t*>(actor);
        return a && *reinterpret_cast<void**>(a + patterns::kUObjectClassOffset) == cls && *reinterpret_cast<void**>(a + baseAt) == hands;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool put(void* actor, const FVector& at, const FRotator& rot) {
    __try {
        auto* a = static_cast<uint8_t*>(actor) + patterns::kActorLocOffset;
        *reinterpret_cast<FVector*>(a) = at;
        *reinterpret_cast<FRotator*>(a + sizeof(FVector)) = rot; // AActor::Rotation follows Location
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using ScaleFn = void(__fastcall*)(void* controller, void* edx, void* stack, float* result);
ScaleFn g_scale = nullptr;

void __fastcall scale_detour(void* controller, void* edx, void* stack, float* result) {
    g_scale(controller, edx, stack, result);
    if (result) *result = view_angle_scale(*result, vr::session_live() && !vr::cinematic_active());
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    bvr::pattern_scan::NativeScanResult found;
    MH_STATUS st = MH_ERROR_FUNCTION_NOT_FOUND;
    if (bvr::pattern_scan::find_native_function(image, "APlayerController", "GetCombinedCameraAnimationsFOVScale", found))
        st = MH_CreateHook(found.function, reinterpret_cast<void*>(&scale_detour), reinterpret_cast<void**>(&g_scale));
    if (st == MH_OK) st = MH_EnableHook(found.function);
    BVR_LOG("[lens] a camera animation's angle of view: %s", st == MH_OK ? "held in the headset" : MH_StatusToString(st));
}

void on_hands_event(void* hands, const wchar_t* event) {
    if (!hands || !event || wcscmp(event, L"TelekinesisActive")) return;
    g_aimed = {};
    g_aimed.hands = hands;
    g_aimed.hand = aim::telekinesis_hand();
    g_aimed.baseAt = script::property_offset(hands, L"Base");
    g_aimed.funnel = script::find_object(L"FXClass.TK_Vortex");
    g_aimed.grow = true;
    void** actors = nullptr;
    int num = 0;
    if (g_aimed.baseAt < 0 || !attach_census::level_actors(hands, &actors, &num)) return;
    for (const wchar_t* path : {L"FXClass.TK_Vortex", L"FXClass.TK_VortexEm", L"FXClass.TK_Burst"}) {
        void* cls = script::find_object(path);
        for (int i = 0; cls && i < num && g_aimed.n < 4; ++i) {
            if (!hangs_on(actors[i], cls, hands, g_aimed.baseAt)) continue;
            g_aimed.actor[g_aimed.n] = actors[i];
            g_aimed.cls[g_aimed.n++] = cls;
        }
    }
    if (g_aimed.n) BVR_LOG("[lens] Telekinesis: %d effect(s) put around the eye, along the %s hand's aim", g_aimed.n, g_aimed.hand ? "right" : "left");
}

void place_on_aim(const FVector& eye) {
    if (!g_aimed.n) return;
    float from[3], along[3];
    if (!aim::telekinesis_ray(g_aimed.hand, from, along)) return;
    const Whirlpool w = whirlpool(eye, from, along);
    for (int i = 0; i < g_aimed.n;) {
        if (hangs_on(g_aimed.actor[i], g_aimed.cls[i], g_aimed.hands, g_aimed.baseAt) &&
            (g_aimed.cls[i] == g_aimed.funnel ? put(g_aimed.actor[i], w.funnelAt, w.funnelRot) : put(g_aimed.actor[i], eye, w.aimRot))) {
            if (g_aimed.grow && g_aimed.cls[i] == g_aimed.funnel) bones::write_draw_scale(g_aimed.actor[i], kFunnelScale);
            ++i;
            continue;
        }
        --g_aimed.n; // it has played out
        g_aimed.actor[i] = g_aimed.actor[g_aimed.n];
        g_aimed.cls[i] = g_aimed.cls[g_aimed.n];
    }
    g_aimed.grow = false;
}

void tick(void* playerController) {
    static uint64_t next = 0;
    const uint64_t now = GetTickCount64();
    if (now < next) return;
    next = now + kSweepMs;
    // Both the sprites new emitters are copied from, which a load brings back as they were, and the emitters in the level:
    // a saved game brings back its own.
    const bool inView = !vr::cinematic_active();
    int templates = 0, live = 0;
    const auto lay = [inView](void* emitter, int32_t at, bool flashback) {
        void* sprites[8];
        const int count = emitter && at >= 0 ? sprites_of(emitter, at, sprites, 8) : 0;
        int changed = 0;
        for (int k = 0; k < count; ++k) {
            const bool flash = !flashback || is_flash(sprites[k]);
            if (flashback && flash && k == 0) continue; // the backdrop
            TextureScale* texture = flash ? nullptr : texture_scale(sprites[k]);
            changed += lay_out(sprites[k], inView, flash ? 0.0f : texture ? photo_part(*texture) : 1.0f);
            if (texture) lay_out_texture(*texture, inView);
        }
        return changed;
    };
    void* classes[kClassCount];
    bool any = false;
    for (int i = 0; i < kClassCount; ++i) {
        classes[i] = script::find_object(kClasses[i]);
        if (!classes[i]) continue;
        any = true;
        void* defaults = script::class_defaults(classes[i]);
        const int32_t at = script::class_property_offset(classes[i], L"Emitters");
        const bool flashback = i >= kClassCount - kPhotoClasses;
        if (flashback && defaults && at >= 0) back_photos(defaults, at);
        templates += lay(defaults, at, flashback);
    }
    if (!any) return;
    void** actors = nullptr;
    int num = 0;
    void* found[16];
    int kind[16];
    const int n = attach_census::level_actors(playerController, &actors, &num) ? emitters_in(actors, num, classes, found, kind, 16) : 0;
    for (int i = 0; i < n; ++i) live += lay(found[i], script::property_offset(found[i], L"Emitters"), kind[i] >= kClassCount - kPhotoClasses);
    if (templates || live)
        BVR_LOG("[lens] %d effect sprite(s) and %d in the level: %s", templates, live, inView ? "over the whole view" : "as on a monitor");
}

} // namespace bvr::b1r::lens_effects
