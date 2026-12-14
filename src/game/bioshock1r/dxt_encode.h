#pragma once
// 2026-12-12: a small DXT5 (BC3) encoder for the mod's own icons (button_icons.cpp), which replace game glyphs stored
// as DXT5 in the Flash movies' bitmap tag (tools\flash-decode.py: code 512, format 4). Straight alpha in, as the game
// stores it. Bounding-box endpoints with the nearest of the palette per pixel: plenty for flat-coloured 64 px icons.
// Host suite tools\tests\dxt-encode-tests.cpp (encode, decode back, compare).
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::dxt {

inline uint16_t to565(int r, int g, int b) {
    return static_cast<uint16_t>(((r * 31 + 127) / 255) << 11 | ((g * 63 + 127) / 255) << 5 | ((b * 31 + 127) / 255));
}
inline void from565(uint16_t c, int* rgb) {
    rgb[0] = ((c >> 11) & 31) * 255 / 31;
    rgb[1] = ((c >> 5) & 63) * 255 / 63;
    rgb[2] = (c & 31) * 255 / 31;
}

// One 4x4 block: px = 16 RGBA pixels, out = 16 bytes (8 alpha, 8 colour).
inline void encode_block(const uint8_t px[16][4], uint8_t out[16]) {
    // Alpha: the 8-value mode (a0 > a1), endpoints the block's extremes.
    int amin = 255, amax = 0;
    for (int i = 0; i < 16; ++i) {
        amin = std::min<int>(amin, px[i][3]);
        amax = std::max<int>(amax, px[i][3]);
    }
    int a0 = amax, a1 = amin;
    if (a0 == a1) a1 = a0 > 0 ? a0 - 1 : 0, a0 = a1 + 1; // keep a0 > a1
    int apal[8] = {a0, a1};
    for (int k = 1; k < 7; ++k) apal[k + 1] = ((7 - k) * a0 + k * a1) / 7;
    uint64_t abits = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0, bd = 1 << 30;
        for (int k = 0; k < 8; ++k) {
            const int d = std::abs(apal[k] - px[i][3]);
            if (d < bd) bd = d, best = k;
        }
        abits |= static_cast<uint64_t>(best) << (3 * i);
    }
    out[0] = static_cast<uint8_t>(a0);
    out[1] = static_cast<uint8_t>(a1);
    for (int b = 0; b < 6; ++b) out[2 + b] = static_cast<uint8_t>(abits >> (8 * b));
    // Colour: the bounding box of the pixels that show (alpha > 0), four-colour mode (c0 > c1).
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, shown = 0;
    for (int i = 0; i < 16; ++i) {
        if (px[i][3] == 0) continue;
        ++shown;
        for (int c = 0; c < 3; ++c) {
            lo[c] = std::min<int>(lo[c], px[i][c]);
            hi[c] = std::max<int>(hi[c], px[i][c]);
        }
    }
    if (!shown) lo[0] = lo[1] = lo[2] = hi[0] = hi[1] = hi[2] = 0;
    uint16_t c0 = to565(hi[0], hi[1], hi[2]), c1 = to565(lo[0], lo[1], lo[2]);
    if (c0 < c1) std::swap(c0, c1);
    if (c0 == c1) {
        if (c1 > 0) --c1;
        else ++c0;
    }
    int pal[4][3];
    from565(c0, pal[0]);
    from565(c1, pal[1]);
    for (int c = 0; c < 3; ++c) {
        pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
        pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
    }
    uint32_t cbits = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0, bd = 1 << 30;
        for (int k = 0; k < 4; ++k) {
            const int dr = pal[k][0] - px[i][0], dg = pal[k][1] - px[i][1], db = pal[k][2] - px[i][2];
            const int d = dr * dr + dg * dg + db * db;
            if (d < bd) bd = d, best = k;
        }
        cbits |= static_cast<uint32_t>(best) << (2 * i);
    }
    out[8] = static_cast<uint8_t>(c0);
    out[9] = static_cast<uint8_t>(c0 >> 8);
    out[10] = static_cast<uint8_t>(c1);
    out[11] = static_cast<uint8_t>(c1 >> 8);
    for (int b = 0; b < 4; ++b) out[12 + b] = static_cast<uint8_t>(cbits >> (8 * b));
}

// A w x h RGBA image (w, h multiples of 4) into w*h bytes of DXT5.
inline void encode(const uint8_t* rgba, int w, int h, uint8_t* out) {
    for (int by = 0; by < h / 4; ++by)
        for (int bx = 0; bx < w / 4; ++bx) {
            uint8_t px[16][4];
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) memcpy(px[y * 4 + x], rgba + ((by * 4 + y) * w + bx * 4 + x) * 4, 4);
            encode_block(px, out + (by * (w / 4) + bx) * 16);
        }
}

// The same into w*h/2 bytes of DXT1 (BC1, opaque): each DXT5 block's colour half. encode_block always writes
// c0 > c1, the four-colour mode, so the colour half reads the same as DXT1.
inline void encode_dxt1(const uint8_t* rgba, int w, int h, uint8_t* out) {
    for (int by = 0; by < h / 4; ++by)
        for (int bx = 0; bx < w / 4; ++bx) {
            uint8_t px[16][4], block[16];
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) {
                    memcpy(px[y * 4 + x], rgba + ((by * 4 + y) * w + bx * 4 + x) * 4, 4);
                    px[y * 4 + x][3] = 255;
                }
            encode_block(px, block);
            memcpy(out + (by * (w / 4) + bx) * 8, block + 8, 8);
        }
}

} // namespace bvr::b1r::dxt
