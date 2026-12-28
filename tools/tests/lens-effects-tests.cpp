// lens-effects-tests.cpp - host tests for src/game/bioshock1r/lens_effects_plan.h: the game's full-screen effects fill a
// headset's view. Run `.\tools\host-test.ps1 lens-effects`. The sizes are the game's, read from its emitters.

#include "game/bioshock1r/lens_effects_plan.h"

#include <cmath>
#include <cstdio>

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
    bool fill(bool inView = true) { return lay_out(Sprite{size, at, offset, space, count}, inView); }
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
        {"blackout", 300, 300, 1},               {"a flashback's picture", 700, 600, 0.45f},
        {"a flashback's dark layer", 1000, 900, 0.7f}, {"behind the title card", 1000, 900, 0.5f}};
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
        check(!d.fill(false) && d.size[0].min == 1400, "a flashback on the flat screen", "is left alone", d.size[0].min, 1400);
        d.fill();
        check(d.fill(false) && std::fabs(d.size[0].min - 1400) < 0.01f && std::fabs(d.offset[0] + 33) < 0.01f,
              "a flashback on the flat screen", "gets its own size back", d.size[0].min, 1400);
        check(!d.fill(false) && d.fill() && d.size[0].min > 4000, "a flashback on the flat screen", "fills the view again after", d.size[0].min, 5180);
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
        Data off = cover(1400, 1200);
        off.offset[0] = -33;
        check(off.fill() && off.offset[0] < -33, "a flashback's side picture", "moves out with the rest", off.offset[0], -53);
    }
    printf("lens-effects: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
