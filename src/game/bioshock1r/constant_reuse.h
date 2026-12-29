#pragma once
// Shader constants that did not change since the last draw (rendering-and-lenses.md "Constants that did not change").
// The engine gives every draw a new constant buffer per stage. When the constants equal the ones it uploaded last, the
// buffer that holds them is still bound, so the draw keeps it. Host tests: tools/tests/constant-reuse-tests.cpp.
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace bvr::b1r::constant_reuse {

// The engine's pool of one stage: rings of kRingSize buffers, one ring per size class.
struct Ring {
    uint32_t unknown0;
    uint32_t next; // the index the next upload takes
    void** buffers;
    uint32_t unknown12, unknown16;
};
static_assert(sizeof(void*) != 4 || sizeof(Ring) == 20);
inline constexpr uint32_t kRingSize = 512;

// The engine's own choice of a ring, from the number of floats.
inline uint32_t ring_of(uint32_t floats) { return floats <= 16 ? 0 : (floats - 16) / 64 + 1; }

inline bool equal(const void* a, const void* b, size_t bytes) {
    const auto* x = static_cast<const uint8_t*>(a);
    const auto* y = static_cast<const uint8_t*>(b);
    size_t i = 0;
    for (; i + 16 <= bytes; i += 16) {
        const __m128i same = _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(x + i)),
                                            _mm_loadu_si128(reinterpret_cast<const __m128i*>(y + i)));
        if (_mm_movemask_epi8(same) != 0xFFFF) return false;
    }
    for (; i < bytes; ++i)
        if (x[i] != y[i]) return false;
    return true;
}

// What one stage uploaded last.
class Last {
public:
    static constexpr uint32_t kMaxFloats = 1024;

    // The buffer that already holds these constants, or null. It has to be the newest one of its ring: then no other
    // upload can have overwritten it.
    void* find(const Ring* rings, const void* data, uint32_t floats) const {
        if (floats == 0 || floats > floats_ || ring_of(floats) != ring_of(floats_)) return nullptr;
        const Ring& ring = rings[ring_of(floats)];
        if (ring.next >= kRingSize || ring.buffers[(ring.next + kRingSize - 1) % kRingSize] != buffer_) return nullptr;
        return equal(data_, data, floats * 4u) ? buffer_ : nullptr;
    }

    void store(const void* data, uint32_t floats, void* buffer) {
        floats_ = floats <= kMaxFloats ? floats : 0;
        buffer_ = buffer;
        memcpy(data_, data, floats_ * 4u);
    }

private:
    alignas(16) uint8_t data_[kMaxFloats * 4];
    uint32_t floats_ = 0;
    void* buffer_ = nullptr;
};

// Hooks the engine's upload once; Stereo calls it when it starts.
void install();

} // namespace bvr::b1r::constant_reuse
