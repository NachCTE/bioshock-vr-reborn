// swf-edit-tests.cpp - host tests for src/game/bioshock1r/swf_edit.h, the edits to the HUD movie's backing shapes.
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
    printf("swf-edit: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
