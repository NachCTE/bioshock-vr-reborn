#pragma once
// Edits to the bytes of the game's movies, applied as the game reads them (button_icons.cpp): the records keep their
// size. Pure, host-tested (tools\tests\swf-edit-tests.cpp).

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bvr::b1r::swf {

// Bits in a SWF record, MSB first.
struct BitCursor {
    std::vector<uint8_t>& b;
    size_t bit;
    uint32_t get(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i, ++bit) v = (v << 1) | ((bit >> 3) < b.size() ? (b[bit >> 3] >> (7 - (bit & 7))) & 1 : 0);
        return v;
    }
    void put(size_t at, int n, uint32_t v) {
        for (int i = 0; i < n; ++i) {
            const size_t k = at + i;
            const uint8_t m = static_cast<uint8_t>(1 << (7 - (k & 7)));
            if ((v >> (n - 1 - i)) & 1) b[k >> 3] |= m;
            else b[k >> 3] &= static_cast<uint8_t>(~m);
        }
    }
};

struct GradientFill {
    bool radial = false;
    size_t skewBit = 0; // the matrix's RotateSkew0: how far a turned gradient reaches up and down
    int skewBits = 0;
    size_t moveBit = 0; // its translation, x then y
    int moveBits = 0;
    std::vector<size_t> alpha; // each stop's alpha byte
};

// The fills of a DefineShape3 body. False unless every one is a gradient and all of them lie inside the body.
inline bool gradient_fills(std::vector<uint8_t>& body, std::vector<GradientFill>* out) {
    out->clear();
    BitCursor c{body, 16};
    const int nb = static_cast<int>(c.get(5));
    size_t q = 2 + (5 + 4 * static_cast<size_t>(nb) + 7) / 8;
    if (q >= body.size()) return false;
    const int fills = body[q++];
    if (fills == 0 || fills == 0xFF) return false;
    for (int i = 0; i < fills; ++i) {
        if (q >= body.size() || (body[q] != 0x10 && body[q] != 0x12)) return false;
        GradientFill f;
        f.radial = body[q++] == 0x12;
        c.bit = q * 8;
        if (c.get(1)) { const int n = static_cast<int>(c.get(5)); c.bit += 2 * static_cast<size_t>(n); }
        if (c.get(1)) { f.skewBits = static_cast<int>(c.get(5)); f.skewBit = c.bit; c.bit += 2 * static_cast<size_t>(f.skewBits); }
        f.moveBits = static_cast<int>(c.get(5));
        f.moveBit = c.bit;
        q = (c.bit + 2 * static_cast<size_t>(f.moveBits) + 7) / 8;
        if (q >= body.size()) return false;
        const int stops = body[q++] & 15;
        if (q + 5 * static_cast<size_t>(stops) > body.size()) return false;
        for (int s = 0; s < stops; ++s, q += 5) f.alpha.push_back(q + 4);
        out->push_back(f);
    }
    return true;
}

// The shape draws nothing: every stop transparent.
inline bool hide_gradients(std::vector<uint8_t>& body) {
    std::vector<GradientFill> fills;
    if (!gradient_fills(body, &fills)) return false;
    for (const GradientFill& f : fills) for (const size_t a : f.alpha) body[a] = 0;
    return true;
}

// Two turned radial gradients, an upper half and a lower one that reaches further and is centred lower. They become the
// halves of one: the lower gets the upper's reach, the upper the lower's centre (else a line shows where they meet).
inline bool match_halves(std::vector<uint8_t>& body) {
    std::vector<GradientFill> f;
    if (!gradient_fills(body, &f) || f.size() != 2 || !f[0].radial || !f[1].radial) return false;
    const GradientFill &up = f[0], &low = f[1];
    if (up.skewBits < 2 || up.skewBits != low.skewBits || low.moveBits < 2 || up.moveBits < low.moveBits) return false;
    BitCursor c{body, up.skewBit};
    c.put(low.skewBit, low.skewBits, c.get(up.skewBits));
    c.bit = low.moveBit + low.moveBits;
    uint32_t y = c.get(low.moveBits);
    if (y >> (low.moveBits - 1)) y |= ~0u << low.moveBits; // negative: keep it so in the wider field
    c.put(up.moveBit + up.moveBits, up.moveBits, y);
    return true;
}

// A PlaceObject2 body puts its character `twips` further along x (axis 0) or y (axis 1). False when it has no place, or
// no room for the new one.
inline bool move_along(std::vector<uint8_t>& body, int axis, int twips) {
    if (body.size() < 6 || (body[0] & 6) != 6) return false; // a character and a matrix
    BitCursor c{body, 5 * 8};
    for (int i = 0; i < 2; ++i) // scale, then rotation
        if (c.get(1)) { const int n = static_cast<int>(c.get(5)); c.bit += 2 * static_cast<size_t>(n); }
    const int bits = static_cast<int>(c.get(5));
    if (bits < 2 || c.bit + 2 * static_cast<size_t>(bits) > body.size() * 8) return false;
    const size_t at = c.bit += static_cast<size_t>(axis) * static_cast<size_t>(bits);
    int x = static_cast<int>(c.get(bits));
    if (x >> (bits - 1)) x -= 1 << bits;
    x += twips;
    if (x < -(1 << (bits - 1)) || x >= 1 << (bits - 1)) return false;
    c.put(at, bits, static_cast<uint32_t>(x));
    return true;
}
inline bool move_right(std::vector<uint8_t>& body, int twips) { return move_along(body, 0, twips); }
inline bool move_down(std::vector<uint8_t>& body, int twips) { return move_along(body, 1, twips); }

// A PlaceObject2 body draws its character as tall as it is wide. False when it already does, or has no place or scale.
inline bool as_tall_as_wide(std::vector<uint8_t>& body) {
    if (body.size() < 6 || (body[0] & 6) != 6) return false; // a character and a matrix
    BitCursor c{body, 5 * 8};
    if (!c.get(1)) return false;
    const int bits = static_cast<int>(c.get(5));
    if (bits < 2 || c.bit + 2 * static_cast<size_t>(bits) > body.size() * 8) return false;
    const auto read = [&] { const int v = static_cast<int>(c.get(bits)); return v >> (bits - 1) ? v - (1 << bits) : v; };
    const int x = read();
    const size_t at = c.bit;
    const int y = read();
    const int size = x < 0 ? -x : x;
    if (y == size || y == -size || size >= 1 << (bits - 1)) return false;
    c.put(at, bits, static_cast<uint32_t>(y < 0 ? -size : size));
    return true;
}

} // namespace bvr::b1r::swf
