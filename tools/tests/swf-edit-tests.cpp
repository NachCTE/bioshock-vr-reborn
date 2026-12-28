// swf-edit-tests.cpp - host tests for src/game/bioshock1r/swf_edit.h, the edits to the game's movies.
// Run `.\tools\host-test.ps1 swf-edit`. The shapes are built here, bit by bit, the way the movies store them.

#include "game/bioshock1r/swf_edit.h"

#include <cstdio>

using namespace bvr::b1r::swf;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, int got = 0, int want = 0) {
    ++g_checks;
    if (ok) return;
    ++g_fails;
    printf("  FAIL %s: got %d want %d\n", what, got, want);
}

struct Bits {
    std::vector<uint8_t> b;
    size_t bit = 0;
    void put(uint32_t v, int n) {
        for (int i = n - 1; i >= 0; --i, ++bit) {
            if (bit % 8 == 0) b.push_back(0);
            b[bit / 8] |= static_cast<uint8_t>((v >> i & 1) << (7 - bit % 8));
        }
    }
    void align() { bit = b.size() * 8; }
    void byte(uint8_t v) { align(); put(v, 8); }
};

struct Fill { uint8_t type; int skewBits; int reach; uint8_t alpha[2]; int moveBits = 9; int y = 2; };
static std::vector<uint8_t> shape(const std::vector<Fill>& fills) {
    Bits s;
    s.byte(126); s.byte(0);                                    // the id
    s.put(13, 5); for (int i = 0; i < 4; ++i) s.put(100 * i, 13); // the bounds
    s.byte(static_cast<uint8_t>(fills.size()));
    for (const Fill& f : fills) {
        s.byte(f.type);
        s.put(1, 1); s.put(7, 5); s.put(3, 7); s.put(5, 7);
        s.put(f.skewBits ? 1 : 0, 1);
        if (f.skewBits) { s.put(static_cast<uint32_t>(f.skewBits), 5); s.put(static_cast<uint32_t>(f.reach), f.skewBits); s.put(77, f.skewBits); }
        s.put(static_cast<uint32_t>(f.moveBits), 5); s.put(1, f.moveBits); s.put(static_cast<uint32_t>(f.y), f.moveBits);
        s.byte(2);
        for (int k = 0; k < 2; ++k) { s.byte(static_cast<uint8_t>(255 * k)); for (int c = 1; c < 4; ++c) s.byte(static_cast<uint8_t>(c)); s.byte(f.alpha[k]); }
    }
    for (int i = 0; i < 9; ++i) s.byte(0xA5);                  // the outline: not to be touched
    return s.b;
}
static int differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    int n = a.size() != b.size() ? 1000 : 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) n += a[i] != b[i];
    return n;
}

int main() {
    std::vector<GradientFill> f;
    {   // the radio's backing: every stop transparent, nothing else changed
        const auto was = shape({{0x10, 0, 0, {0, 255}}, {0x10, 0, 0, {0, 255}}, {0x10, 12, 40, {9, 200}}});
        auto now = was;
        check(hide_gradients(now), "a shape of gradients is hidden");
        check(gradient_fills(now, &f) && f.size() == 3, "it still reads as one", static_cast<int>(f.size()), 3);
        int seen = 0;
        for (const GradientFill& g : f) for (const size_t a : g.alpha) seen += now[a];
        check(seen == 0, "no stop is left visible", seen, 0);
        check(differing(was, now) == 4, "only the visible stops' alpha changed", differing(was, now), 4);
        check(was[f[0].alpha[1]] == 255, "the check can fail: it was visible before", was[f[0].alpha[1]], 255);
    }
    // The area name's backing: the lower half ends as soon as the upper one, and both have one centre.
    for (const int y : {73, -73}) {
        const auto was = shape({{0x12, 16, 4508, {255, 0}, 9, -169}, {0x12, 16, 19866, {255, 0}, 8, y}});
        auto now = was;
        check(match_halves(now) && gradient_fills(now, &f), "two radial halves are matched");
        BitCursor c{now, f[1].skewBit};
        const int reach = static_cast<int>(c.get(16)), across = static_cast<int>(c.get(16));
        check(reach == 4508, "the lower half reaches as far as the upper", reach, 4508);
        check(across == 77, "its width is left alone", across, 77);
        c.bit = f[0].moveBit;
        const int x = static_cast<int>(c.get(9)), upY = static_cast<int>(c.get(9));
        check(x == 1 && upY == (y & 511), "the upper half's centre is the lower's", upY, y & 511);
        check(differing(was, now) <= 5 && differing(was, now) > 0, "nothing else changed", differing(was, now), 5);
    }
    {   // another movie's shape under the same number is left as it is
        auto solid = shape({{0x00, 0, 0, {0, 255}}});
        const auto solidWas = solid;
        check(!hide_gradients(solid) && solid == solidWas, "a solid fill is refused");
        auto linear = shape({{0x10, 16, 1, {0, 255}}, {0x10, 16, 2, {0, 255}}});
        const auto linearWas = linear;
        check(!match_halves(linear) && linear == linearWas, "linear gradients have no halves");
        auto wide = shape({{0x12, 16, 4508, {255, 0}}, {0x12, 12, 900, {255, 0}}});
        const auto wideWas = wide;
        check(!match_halves(wide) && wide == wideWas, "fields of another size are refused");
        auto far = shape({{0x12, 16, 4508, {255, 0}, 7, 9}, {0x12, 16, 19866, {255, 0}, 8, 73}});
        const auto farWas = far;
        check(!match_halves(far) && far == farWas, "a centre that does not fit is refused");
        for (size_t n = 0; n < 40; ++n) {
            auto cut = shape({{0x12, 16, 4508, {255, 0}}, {0x12, 16, 19866, {255, 0}}});
            cut.resize(n);
            const auto cutWas = cut;
            check(!hide_gradients(cut) && !match_halves(cut) && cut == cutWas, "a body cut short is refused", static_cast<int>(n));
        }
    }
    {   // a piece placed on the stage moves right, and only that
        auto place = [](int flags, bool scaled, int bits, int x, int y) {
            Bits s;
            for (const int v : {flags, 98, 1, 125, 0}) s.byte(static_cast<uint8_t>(v)); // depth 354, character 125
            s.put(scaled, 1);
            if (scaled) { s.put(17, 5); s.put(65000, 17); s.put(65000, 17); }
            s.put(0, 1);
            s.put(static_cast<uint32_t>(bits), 5);
            s.put(static_cast<uint32_t>(x), bits);
            s.put(static_cast<uint32_t>(y), bits);
            s.byte('L');
            s.byte(0);
            return s.b;
        };
        for (const bool scaled : {false, true})
            for (const int x : {3643, -3643, -100}) {
                auto b = place(0x26, scaled, 15, x, 12596);
                check(move_right(b, 480), "a placed piece moves", x);
                check(b == place(0x26, scaled, 15, x + 480, 12596), "by that much, and nothing else changed", x);
            }
        // The two HUDs' cutscene bars: as far up as the field goes, which is off the stage.
        for (const bool scaled : {false, true})
            for (const int y : {7260, 7060}) {
                auto b = place(0x26, scaled, 15, 12802, y);
                check(move_down(b, -23260), "the bars move up", y);
                check(b == place(0x26, scaled, 15, 12802, y - 23260), "by that much, and not sideways", y);
            }
        auto high = place(0x26, false, 15, 0, -1);
        const auto highWas = high;
        check(!move_down(high, -16384) && high == highWas, "a height that does not fit its field is refused");
        auto full = place(0x26, false, 13, 3643, 100);
        const auto fullWas = full;
        check(!move_right(full, 480) && full == fullWas, "a place that does not fit its field is refused");
        auto bare = place(0x22, false, 15, 3643, 12596);
        const auto bareWas = bare;
        check(!move_right(bare, 480) && bare == bareWas, "a piece with no place is refused");
        for (size_t n = 0; n < 10; ++n) {
            auto cut = place(0x26, false, 15, 3643, 12596);
            cut.resize(n);
            const auto cutWas = cut;
            check(!move_right(cut, 480) && cut == cutWas, "a place cut short is refused", static_cast<int>(n));
        }
    }
    {   // a piece placed taller than wide becomes as tall as it is wide, and nothing else changes
        auto place = [](int flags, bool scaled, int bits, int sx, int sy) {
            Bits s;
            for (const int v : {flags, 4, 0, 132, 1}) s.byte(static_cast<uint8_t>(v)); // depth 4, character 388
            s.put(scaled, 1);
            if (scaled) {
                s.put(static_cast<uint32_t>(bits), 5);
                s.put(static_cast<uint32_t>(sx), bits);
                s.put(static_cast<uint32_t>(sy), bits);
            }
            s.put(0, 1);
            s.put(14, 5);
            s.put(1415, 14);
            s.put(380, 14);
            s.byte('b');
            s.byte(0);
            return s.b;
        };
        for (const auto [sx, sy] : {std::pair{46072, 51773}, std::pair{51773, 46072}, std::pair{-46072, 51773}}) {
            auto b = place(0x26, true, 17, sx, sy);
            check(as_tall_as_wide(b), "a scaled piece is made square", sx);
            check(b == place(0x26, true, 17, sx, sx < 0 ? -sx : sx), "its height follows its width, and nothing else changed", sx);
        }
        auto flipped = place(0x26, true, 17, 46072, -51773);
        check(as_tall_as_wide(flipped) && flipped == place(0x26, true, 17, 46072, -46072), "an upside-down piece stays upside down");
        auto even = place(0x26, true, 17, 46072, 46072);
        check(!as_tall_as_wide(even), "a square piece needs no change");
        auto plain = place(0x26, false, 0, 0, 0);
        const auto plainWas = plain;
        check(!as_tall_as_wide(plain) && plain == plainWas, "a piece at its own size is refused");
        auto bare = place(0x22, true, 17, 46072, 51773);
        const auto bareWas = bare;
        check(!as_tall_as_wide(bare) && bare == bareWas, "a piece with no place is refused");
        for (size_t n = 0; n < 10; ++n) {
            auto cut = place(0x26, true, 17, 46072, 51773);
            cut.resize(n);
            const auto cutWas = cut;
            check(!as_tall_as_wide(cut) && cut == cutWas, "a place cut short is refused", static_cast<int>(n));
        }
    }
    printf("swf-edit: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
