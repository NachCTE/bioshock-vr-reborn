// lens-effects-tests.cpp - host tests for src/game/bioshock1r/lens_effects_plan.h: the game's full-screen effects fill a
// headset's view. Run `.\tools\host-test.ps1 lens-effects`. The sizes are the game's, read from its emitters.

#include "game/bioshock1r/lens_effects_plan.h"

#include <cmath>
#include <cstdio>

using namespace bvr::ue;
using namespace bvr::b1r::lens_effects;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* name, const char* what, float got = 0, float want = 0) {
    ++g_checks;
    if (ok) return;
    ++g_fails;
    printf("  FAIL %s: %s: got %f want %f\n", name, what, got, want);
}

struct Data {
    Range size[3], at[3];
    float offset[3];
    int space = kCameraSpace, count = 1;
    float grown = 1;
    bool fill(bool inView = true, bool photo = false) { return lay_out(Sprite{size, at, offset, space, count, grown}, inView, photo); }
};
static Data cover(float w, float h) { return {{{w, w}, {h, h}, {100, 100}}, {{0, 0}, {0, 0}, {50, 50}}, {0, 0, 0}}; }

int main() {
    // The headset's view 50 units ahead: a sprite's size that covers it, and where its edges are.
    constexpr float kView = 850.0f, kEdgeX = 59.0f, kEdgeY = 51.0f;
    // Sprites the game covers a monitor with. `scale`: the smallest its SizeScale makes it once it is up.
    const struct { const char* name; float w, h, scale; } covers[] = {
        {"water on the lens", 150, 300, 2.0f},   {"the first plasmid's flash", 300, 250, 1},
        {"its lightning", 300, 300, 1},          {"its lightning, the larger", 400, 400, 1},
        {"rescue flash", 300, 300, 1},           {"harvest flash", 300, 300, 1},
        {"death overlay", 300, 300, 1},          {"ghost static", 300, 250, 1},
        {"blackout", 300, 300, 1},               {"behind the title card", 1000, 900, 0.5f}};
    check(1000 * 0.7f * kSize >= kView && 900 * 0.7f * kSize >= kView, "a flashback's backdrop", "covers the view", 900 * 0.7f * kSize, kView);
    int small = 0;
    for (const auto& c : covers) {
        Data d = cover(c.w, c.h);
        small += c.w * c.scale < kView || c.h * c.scale < kView;
        check(d.fill(), c.name, "is laid out");
        check(d.size[0].min * c.scale >= kView, c.name, "as wide as the view", d.size[0].min * c.scale, kView);
        check(d.size[1].min * c.scale >= kView, c.name, "as high as the view", d.size[1].min * c.scale, kView);
        check(d.at[2].min == 50 && d.at[0].min == 0, c.name, "stays in the middle, as far as it was", d.at[2].min, 50);
        const float w = d.size[0].min;
        check(!d.fill() && d.size[0].min == w, c.name, "is laid out once only", d.size[0].min, w);
        Data copy = d; // a new emitter is a copy of its template
        check(!copy.fill(), c.name, "a copy is not laid out again");
    }
    check(small == static_cast<int>(sizeof covers / sizeof covers[0]), "as the game has them", "every one is too small: the check can fail",
          static_cast<float>(small), static_cast<float>(sizeof covers / sizeof covers[0]));
    {   // a scene on the flat screen: as the game has it, and back
        Data d = cover(1400, 1200);
        d.offset[0] = -33;
        d.grown = 0.75f;
        check(!d.fill(false, true) && d.size[0].min == 1400, "a flashback on the flat screen", "is left alone", d.size[0].min, 1400);
        d.fill(true, true);
        const float inView = d.size[0].min;
        check(inView < 1400 && d.fill(false, true) && std::fabs(d.size[0].min - 1400) < 0.01f && d.offset[0] + d.at[0].min == -33,
              "a flashback on the flat screen", "gets its own size and place back", d.size[0].min, 1400);
        check(!d.fill(false, true) && d.fill(true, true) && std::fabs(d.size[0].min - inView) < 0.01f, "a flashback on the flat screen", "fits the view again after", d.size[0].min, inView);
    }
    // What the player sees of a flashback: every photo whole, in the part of the view the eyes reach with ease. `grown`: its
    // SizeScale in the end. The game zooms into all but the smallest, off to a side.
    const struct { const char* name; float w, h, grown, right, down; } photos[] = {
        {"a photo, the smallest", 650, 500, 0.5f, 0, 0},   {"a photo, the usual last", 700, 600, 0.5f, 0, -5},
        {"a photo, zoomed in", 900, 800, 0.5f, 12, 0},     {"a photo, zoomed in more", 1200, 1000, 0.5f, -18, -16},
        {"a photo, the largest", 1400, 1300, 0.5f, 15, 0}, {"a photo that grows more", 1400, 1200, 0.75f, 33, -12}};
    int cut = 0;
    for (const auto& c : photos) {
        Data d = cover(c.w, c.h);
        d.offset[0] = c.right, d.offset[1] = c.down, d.grown = c.grown;
        cut += c.w * c.grown * kPhoto > 0.65f * kView;
        check(d.fill(true, true) && d.size[0].min * c.grown <= 0.65f * kView && d.size[1].min * c.grown <= 0.65f * kView, c.name, "is whole in the view",
              d.size[0].min * c.grown, 0.65f * kView);
        check(d.size[0].min * c.grown >= 0.55f * kView, c.name, "is no stamp", d.size[0].min * c.grown, 0.55f * kView);
        check(std::fabs(d.size[0].min / d.size[1].min - c.w / c.h) < 0.001f, c.name, "keeps its shape", d.size[0].min / d.size[1].min, c.w / c.h);
        check(d.at[0].min + d.offset[0] == 0 && d.at[1].max + d.offset[1] == 0, c.name, "is in the middle", d.at[0].min + d.offset[0], 0);
        Data copy = d;
        check(!copy.fill(true, true), c.name, "a copy is not laid out again");
    }
    check(cut == 4, "the photos zoomed in", "would run past the view by one factor: the check can fail", static_cast<float>(cut), 4);
    {   // the first flash behind the photos: the game's keys, and the last flash 1.3 s in
        ColorKey key[kFlashKeys] = {{0, {255, 255, 255, 255}}, {0.1f, {255, 255, 255, 255}}, {1, {0, 0, 0, 0}}};
        Range life = {0.3f, 0.3f};
        check(make_backdrop(key, life, 1.3f), "a flashback's backdrop", "is made of the first flash");
        check(key[0].c[0] == 255 && key[1].c[0] == 0 && key[1].c[3] == 255 && key[2].c[3] == 255, "a flashback's backdrop", "flashes, then is black and solid");
        check(std::fabs(key[1].time * life.max - 0.15f) < 0.001f, "a flashback's backdrop", "is black soon", key[1].time * life.max, 0.15f);
        check(life.min >= 1.3f && life.max <= 1.331f, "a flashback's backdrop", "goes while the last flash is all white", life.max, 1.33f);
        const Range was = life;
        check(!make_backdrop(key, life, 1.3f) && life.max == was.max, "a flashback's backdrop", "is made once only", life.max, was.max);
    }
    {   // spots over the view: blood, frost. Spread over the headset's view as over the monitor's, and still inside it
        Data d{{{40, 60}, {30, 50}, {100, 100}}, {{-25, 25}, {-18, 18}, {50, 50}}, {0, 0, 0}};
        d.count = 20;
        check(d.fill(), "spots", "are laid out");
        check(d.at[0].max > 0.6f * kEdgeX && d.at[0].max < kEdgeX, "spots", "reach out to the sides", d.at[0].max, 0.6f * kEdgeX);
        check(d.at[1].max > 0.6f * kEdgeY && d.at[1].max < kEdgeY, "spots", "reach up and down", d.at[1].max, 0.6f * kEdgeY);
        check(d.at[0].min == -d.at[0].max && d.at[1].min == -d.at[1].max, "spots", "stay centred");
        check(d.size[0].min < d.size[0].max, "spots", "keep their variety");
    }
    {   // where a hit came from: a bar that is brightest in its middle, which stands on the edge of the view
        Data d{{{120, 120}, {40, 100}, {100, 100}}, {{-38, -38}, {0, 0}, {50, 50}}, {0, 0, 0}};
        check(d.fill() && d.at[0].max <= -kEdgeX, "a hit from the left", "has its middle on the edge", d.at[0].max, -kEdgeX);
        check(d.at[0].min >= -1.1f * kEdgeX, "a hit from the left", "is not lost beyond it", d.at[0].min, -1.1f * kEdgeX);
    }
    {
        Data d = cover(200, 100); // "1960": a picture, not a cover
        check(!d.fill() && d.size[0].min == 200, "the title card", "keeps its size", d.size[0].min, 200);
        Data world = cover(300, 300);
        world.space = 0;
        check(!world.fill() && world.size[0].min == 300, "a sprite in the world", "is left alone", world.size[0].min, 300);
    }
    check(view_angle_scale(1.5f, true) == 1.0f, "the rescue's camera animation", "leaves the headset's angle alone", view_angle_scale(1.5f, true), 1.0f);
    check(view_angle_scale(1.5f, false) == 1.5f, "the rescue's camera animation", "opens the flat screen's", view_angle_scale(1.5f, false), 1.5f);
    {   // Telekinesis' whirlpool, for a head and a hand that point different ways
        const FVector eye = {100, 200, 300};
        const float hand[3] = {128, 173, 275}, along[3] = {0.8f, 0, 0.6f};
        // How far `p` is from the middle line of a funnel placed so, and how far along it from the mouth (in its own UU).
        const auto from_axis = [](const FVector& at, const FRotator& rot, float scale, const float p[3], float* down) {
            float f[3], r[3], u[3], v[3] = {p[0] - at.x, p[1] - at.y, p[2] - at.z}, l[3] = {0, 0, 0};
            ue_rot_basis(rot, f, r, u);
            for (int k = 0; k < 3; ++k) l[0] += v[k] * f[k] / scale, l[1] += v[k] * r[k] / scale, l[2] += v[k] * u[k] / scale;
            const float dx = kFunnelTip[0] - kFunnelMouth[0], dy = kFunnelTip[1] - kFunnelMouth[1], n = std::sqrt(dx * dx + dy * dy);
            const float ox = l[0] - kFunnelMouth[0], oy = l[1] - kFunnelMouth[1];
            *down = (ox * dx + oy * dy) / n;
            const float side = (oy * dx - ox * dy) / n;
            return std::sqrt(side * side + l[2] * l[2]);
        };
        const auto wall = [](float down) { return 28.0f - 23.0f * down / 109.6f; };
        const Whirlpool w = whirlpool(eye, hand, along);
        float down = 0;
        const float e[3] = {eye.x, eye.y, eye.z};
        const float off = from_axis(w.funnelAt, w.funnelRot, kFunnelScale, e, &down);
        check(off < 0.5f && down > 15, "whirlpool", "the eye is in its middle, past the rim", off, 0);
        const float far_[3] = {hand[0] + along[0] * 218, hand[1] + along[1] * 218, hand[2] + along[2] * 218};
        const float miss = from_axis(w.funnelAt, w.funnelRot, kFunnelScale, far_, &down);
        check(miss < 5 && down > 95, "whirlpool", "it ends where the hand aims", miss, 5);
        const float palm[3] = {eye.x + 40, eye.y - 25, eye.z - 35};
        const float in = from_axis(w.funnelAt, w.funnelRot, kFunnelScale, palm, &down);
        check(in < wall(down), "whirlpool", "a hand is inside it", in, wall(down));
        const float game = from_axis({eye.x, eye.y, eye.z - 28}, {}, 1, e, &down);
        check(game > wall(down) - 2, "whirlpool", "at the game's eye the headset is at its wall: the check can fail", game, wall(down));
    }
    printf("lens-effects: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
