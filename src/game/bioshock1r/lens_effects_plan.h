#pragma once
// How a full-screen effect made for a monitor is laid out over a headset's view. Pure, host-tested
// (tools\tests\lens-effects-tests.cpp).

#include "game/shared/ue_math.h"

#include <cmath>
#include <cstdint>

namespace bvr::b1r::lens_effects {

struct Range { float min, max; };
struct Sprite {      // the fields of a USpriteEmitter that place it, as the engine keeps them
    Range* size;     // StartSizeRange: X, Y, and a Z that a sprite does not use
    Range* at;       // StartLocationRange: right, down, ahead
    float* offset;   // StartLocationOffset: added to it
    int space;       // CoordinateSystem
    int count;       // MaxParticles
    float grown = 1; // the largest its SizeScale makes it
};

constexpr int kCameraSpace = 3;
// Measured in the simulator, 50 units ahead. A sprite of 300 x 250 covers a monitor, one of 850 x 850 a headset's view.
// Places are in other units: the monitor's edge is at 38 x 29, the view's at 59 (the outer side of each eye) x 51.
constexpr float kSize = 3.7f, kRight = 1.6f, kDown = 1.75f;
// A flashback's photo is there to be seen whole: 525 x 450, in the middle. The game zooms into most of them, up to
// 1050 x 900 and off to a side, and lets the monitor's edge cut them. They have a soft light border of a tenth on every side.
// Their size is that of the sprite as the game has it; the photo fills a part of it (TextureScale).
constexpr float kPhoto = 1.5f, kPhotoWide = 525.0f, kPhotoHigh = 450.0f;
constexpr float kDone = -3.7f; // left in the unused Z: an emitter is copied from its template, and saved with the game

// `inView`: over the headset's view; else as the game has it, for a scene shown on the flat screen. False if there is
// nothing to do: not on the lens, already laid out so, or a small picture in the middle (the title card).
// `photo`: the part of its sprite a flashback's photo fills, 0 for anything else.
inline bool lay_out(const Sprite& s, bool inView, float photo = 0) {
    const bool done = s.size[2].min == kDone;
    if (s.space != kCameraSpace || done == inView) return false;
    if (!done && s.count == 1 && s.size[0].max > 0 && s.size[0].max <= 200 && s.size[1].max <= 100 && s.at[0].min == 0 && s.at[0].max == 0)
        return false;
    if (photo > 0) {
        const float fits = std::fmin(kPhotoWide / (s.size[0].max * s.grown), kPhotoHigh / (s.size[1].max * s.grown));
        // The factor stays beside the mark, for the way back. The place of a photo is all in its offset.
        const float factor = inView ? std::fmin(kPhoto, fits) * photo : 1.0f / s.size[2].max;
        for (int k = 0; k < 2; ++k) {
            s.size[k].min *= factor;
            s.size[k].max *= factor;
            s.at[k].min = s.at[k].max = inView ? -s.offset[k] : 0.0f;
        }
        s.size[2] = inView ? Range{kDone, factor} : Range{0.0f, 0.0f};
        return true;
    }
    for (int k = 0; k < 2; ++k) {
        float place = k ? kDown : kRight, size = kSize;
        if (!inView) place = 1.0f / place, size = 1.0f / size;
        s.size[k].min *= size;
        s.size[k].max *= size;
        s.at[k].min *= place;
        s.at[k].max *= place;
        s.offset[k] *= place;
    }
    s.size[2].min = s.size[2].max = inView ? kDone : 0.0f;
    return true;
}

struct TextureScale { float u, v, middleU, middleV; }; // of a TextureScalar

// The part of its sprite a flashback's photo fills, 0.55 to 0.7 as the game has it. The rest repeats the photo's last row or
// column: streaks. In the view it fills all of its sprite, which lay_out makes smaller by as much. The middle does nothing
// then, and keeps the game's scale: the photos of a flashback share it, and a load brings it back as it was.
inline float photo_part(const TextureScale& t) { return t.u == 1 ? t.middleU : t.u; }
inline void lay_out_texture(TextureScale& t, bool inView) {
    const float part = photo_part(t);
    t = inView ? TextureScale{1, 1, part, part} : TextureScale{part, part, 0.5f, 0.5f};
}

struct ColorKey { float time; uint8_t c[4]; }; // of a ColorScale: the time is a part of the sprite's life
constexpr int kFlashKeys = 3;                  // white, white, gone: a flashback's flash. Its photos have two
constexpr float kSpriteHalf = 0.0694f; // from the size of a sprite to how far its edge is from its middle, as a place
// The backdrop is a copy of the photo so large that the view (59) sees only its corner, inside the light border.
constexpr float kBackdrop = 20000.0f, kBackdropAt = kBackdrop * kSpriteHalf - 77.0f;

// A flashback's first white flash becomes what is behind its `photos`: paper of the photo's own colour, so that no world and
// no edge shows around it. `key` darkens as `photo` does, once for each: a new one comes `every` s, before the last is gone.
// The sprite's life, as long as the last photo's, and its ColorScaleRepeats go with it.
inline void make_backdrop(ColorKey* key, const ColorKey* photo, int photos, float photoLife, float every, Range& life, float& repeats) {
    for (int k = 0; k < kFlashKeys; ++k) {
        const float t = 0.5f * static_cast<float>(k), at = t * every / photoLife;
        key[k].time = t;
        for (int i = 0; i < 4; ++i)
            key[k].c[i] = static_cast<uint8_t>(static_cast<float>(photo[0].c[i]) + at * (static_cast<float>(photo[1].c[i]) - static_cast<float>(photo[0].c[i])) + 0.5f);
    }
    life.min = life.max = every * static_cast<float>(photos - 1) + photoLife;
    repeats = life.max / every - 1;
}

// A camera animation multiplies the game's angle of view by this. In the Little Sister's rescue it opens from 100 to 150
// degrees: on a monitor a rush, in the headset the whole world shrinks and smears. There the view keeps its angle.
inline float view_angle_scale(float games, bool inView) { return inView ? 1.0f : games; }

// Telekinesis' whirlpool is a funnel (UU, in its own frame): the middle of its mouth, 28 wide, and of its tip, 5 wide.
constexpr float kFunnelMouth[2] = {0.0f, -17.4f}, kFunnelTip[2] = {108.0f, 1.0f};
// The eye looks down its middle from this far inside, so that the rim of the mouth stays behind both eyes. It is made larger
// around the eye, which looks the same from there but keeps the hands inside: seen through its wall they were distorted.
constexpr float kFunnelInside = 20.0f, kFunnelScale = 2.5f;

struct Whirlpool {
    FVector funnelAt;
    FRotator funnelRot, aimRot; // aimRot: for what is drawn along +X from the eye
};

// The whirlpool seen from `eye`, its tip on the aim ray (`from`, unit `along`).
inline Whirlpool whirlpool(const FVector& eye, const float from[3], const float along[3]) {
    const float dx = kFunnelTip[0] - kFunnelMouth[0], dy = kFunnelTip[1] - kFunnelMouth[1];
    const float inX = kFunnelMouth[0] + kFunnelInside, inY = kFunnelMouth[1] + dy * kFunnelInside / dx;
    const float len = std::sqrt(dx * dx + dy * dy), reach = len * (1 - kFunnelInside / dx) * kFunnelScale;
    const float aim[3] = {from[0] + along[0] * reach - eye.x, from[1] + along[1] * reach - eye.y, from[2] + along[2] * reach - eye.z};
    Whirlpool w;
    w.aimRot = ue_dir_to_rot(aim);
    float fwd[3], right[3], up[3], x[3];
    ue_rot_basis(w.aimRot, fwd, right, up);
    for (int k = 0; k < 3; ++k) x[k] = fwd[k] * dx / len - right[k] * dy / len; // its middle leans that much from its +X
    w.funnelRot = ue_dir_to_rot(x);
    ue_rot_basis(w.funnelRot, fwd, right, up);
    w.funnelAt = {eye.x - (fwd[0] * inX + right[0] * inY) * kFunnelScale, eye.y - (fwd[1] * inX + right[1] * inY) * kFunnelScale,
                  eye.z - (fwd[2] * inX + right[2] * inY) * kFunnelScale};
    return w;
}

} // namespace bvr::b1r::lens_effects
