#pragma once
// The vertex skinner, pure (host tests: tools/tests/skin-kernel-tests.cpp). It gives the engine's results; what it
// replaces and why that was slow: rendering-and-lenses.md "The skinner's inner loop".
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace bvr::b1r::skin_kernel {

inline constexpr uint32_t kRigidStride = 60;   // position, three basis vectors, uv, one bone slot
inline constexpr uint32_t kSkinnedStride = 64; // the same, four bone slots, four weights (/255)
inline constexpr uint32_t kOutStride = 56;     // position, three basis vectors, uv
inline constexpr uint32_t kUvOffset = 48;
inline constexpr uint32_t kBonesOffset = 56;
inline constexpr uint32_t kWeightsOffset = 60;

// One vertex through a row-vector matrix. The four 16-byte stores overlap upwards and the uv closes the last one, so
// nothing is written past the vertex.
inline void transform(const uint8_t* in, const __m128 (&m)[4], uint8_t* out) {
    for (int i = 0; i < 4; ++i) {
        const __m128 v = _mm_loadu_ps(reinterpret_cast<const float*>(in + 12 * i));
        __m128 r = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(v, v, 0x00), m[0]),
                                         _mm_mul_ps(_mm_shuffle_ps(v, v, 0x55), m[1])),
                              _mm_mul_ps(_mm_shuffle_ps(v, v, 0xAA), m[2]));
        if (i == 0) r = _mm_add_ps(r, m[3]);
        _mm_storeu_ps(reinterpret_cast<float*>(out + 12 * i), r);
    }
    memcpy(out + kUvOffset, in + kUvOffset, 8);
}

// The rigid vertices first, then the skinned ones, into one output array. `palette` holds 64-byte matrices.
inline void run(const uint8_t* rigid, int rigidCount, const uint8_t* skinned, int skinnedCount, const uint8_t* palette,
                uint8_t* out) {
    __m128 m[4];
    for (; rigidCount > 0; --rigidCount, rigid += kRigidStride, out += kOutStride) {
        const float* bone = reinterpret_cast<const float*>(palette + 64u * rigid[kBonesOffset]);
        for (int r = 0; r < 4; ++r) m[r] = _mm_loadu_ps(bone + 4 * r);
        transform(rigid, m, out);
    }
    const __m128 scale = _mm_set1_ps(1.0f / 255.0f);
    const __m128i zero = _mm_setzero_si128();
    for (; skinnedCount > 0; --skinnedCount, skinned += kSkinnedStride, out += kOutStride) {
        int packed;
        memcpy(&packed, skinned + kWeightsOffset, 4);
        const __m128i bytes = _mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(packed), zero), zero);
        const __m128 w = _mm_mul_ps(_mm_cvtepi32_ps(bytes), scale);
        const __m128 weight[4] = {_mm_shuffle_ps(w, w, 0x00), _mm_shuffle_ps(w, w, 0x55), _mm_shuffle_ps(w, w, 0xAA),
                                  _mm_shuffle_ps(w, w, 0xFF)};
        for (int r = 0; r < 4; ++r) m[r] = _mm_setzero_ps();
        for (int b = 0; b < 4; ++b) {
            const float* bone = reinterpret_cast<const float*>(palette + 64u * skinned[kBonesOffset + b]);
            for (int r = 0; r < 4; ++r) m[r] = _mm_add_ps(m[r], _mm_mul_ps(_mm_loadu_ps(bone + 4 * r), weight[b]));
        }
        transform(skinned, m, out);
    }
}

} // namespace bvr::b1r::skin_kernel
