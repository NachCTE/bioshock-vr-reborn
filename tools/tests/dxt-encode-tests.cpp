// dxt-encode-tests.cpp - the DXT5 encoder (src/game/bioshock1r/dxt_encode.h): every controller icon encoded and
// decoded back (a decoder written here from the format, as tools\flash-decode.py reads the game's) stays close to the
// original, and the encoder keeps the four-colour and eight-alpha modes the decoder expects.
#include "game/bioshock1r/button_glyphs.h"
#include "game/bioshock1r/dxt_encode.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace g = bvr::b1r::button_glyphs;
namespace dxt = bvr::b1r::dxt;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, int icon, double got) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL icon %d: %s (%.2f)\n", icon, what, got);
    }
}

static void decode(const uint8_t* in, int w, int h, uint8_t* rgba) {
    for (int by = 0; by < h / 4; ++by)
        for (int bx = 0; bx < w / 4; ++bx) {
            const uint8_t* b = in + (by * (w / 4) + bx) * 16;
            int apal[8] = {b[0], b[1]};
            for (int k = 1; k < 7; ++k)
                apal[k + 1] = b[0] > b[1] ? ((7 - k) * b[0] + k * b[1]) / 7
                                          : (k < 5 ? ((5 - k) * b[0] + k * b[1]) / 5 : (k == 5 ? 0 : 255));
            uint64_t abits = 0;
            for (int i = 0; i < 6; ++i) abits |= static_cast<uint64_t>(b[2 + i]) << (8 * i);
            const uint16_t c0 = static_cast<uint16_t>(b[8] | b[9] << 8), c1 = static_cast<uint16_t>(b[10] | b[11] << 8);
            int pal[4][3];
            dxt::from565(c0, pal[0]);
            dxt::from565(c1, pal[1]);
            for (int c = 0; c < 3; ++c) {
                pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
                pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
            }
            const uint32_t cbits = static_cast<uint32_t>(b[12] | b[13] << 8 | b[14] << 16 | b[15] << 24);
            for (int i = 0; i < 16; ++i) {
                uint8_t* p = rgba + ((by * 4 + i / 4) * w + bx * 4 + i % 4) * 4;
                const int ci = (cbits >> (2 * i)) & 3;
                for (int c = 0; c < 3; ++c) p[c] = static_cast<uint8_t>(pal[ci][c]);
                p[3] = static_cast<uint8_t>(apal[(abits >> (3 * i)) & 7]);
            }
        }
}

int main() {
    const int S = g::kSize, n = static_cast<int>(g::Icon::Count);
    for (int i = 0; i < n; ++i) {
        std::vector<uint8_t> src(S * S * 4), enc(S * S), back(S * S * 4);
        g::draw(static_cast<g::Icon>(i), src.data());
        dxt::encode(src.data(), S, S, enc.data());
        decode(enc.data(), S, S, back.data());
        double aerr = 0, cerr = 0;
        int shown = 0;
        bool modes = true;
        for (int b = 0; b < S * S / 16; ++b) {
            const uint8_t* blk = &enc[b * 16];
            modes = modes && blk[0] > blk[1] && (blk[8] | blk[9] << 8) > (blk[10] | blk[11] << 8);
        }
        for (int p = 0; p < S * S; ++p) {
            aerr += std::abs(src[p * 4 + 3] - back[p * 4 + 3]);
            if (src[p * 4 + 3] > 200) {
                ++shown;
                for (int c = 0; c < 3; ++c) cerr += std::abs(src[p * 4 + c] - back[p * 4 + c]);
            }
        }
        aerr /= S * S;
        cerr = shown ? cerr / (3.0 * shown) : 0;
        check(modes, "four-colour and eight-alpha modes in every block", i, 0);
        check(aerr < 6.0, "mean alpha error", i, aerr);
        check(cerr < 14.0, "mean colour error where opaque", i, cerr);
    }
    // NEGATIVE CONTROL: decoding a different icon's blocks against this one's pixels is far off
    {
        std::vector<uint8_t> a(S * S * 4), b(S * S * 4), enc(S * S), back(S * S * 4);
        g::draw(g::Icon::A, a.data());
        g::draw(g::Icon::Menu, b.data());
        dxt::encode(b.data(), S, S, enc.data());
        decode(enc.data(), S, S, back.data());
        double err = 0;
        for (int p = 0; p < S * S; ++p) err += std::abs(a[p * 4 + 3] - back[p * 4 + 3]);
        err /= S * S;
        check(err > 20.0, "control: another icon's blocks are far off", -1, err);
    }
    printf("dxt-encode: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
