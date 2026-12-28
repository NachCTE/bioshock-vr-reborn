#pragma once
// The device's pools of dynamic buffers between the two eyes' builds, as plain memory (host-tested:
// tools/tests/skin-share-tests.cpp). Offsets and what the pools are: patterns.h, kDynPoolResetRva.

#include "game/bioshock1r/patterns.h"

#include <cstdint>

namespace bvr::b1r::skin_share {

template <class T>
T& at(void* p, uint32_t offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + offset);
}

inline void detach(uint8_t* buffer) {
    uint8_t*& stream = at<uint8_t*>(buffer, patterns::kDynBufferStreamOffset);
    if (!stream) return;
    at<void*>(stream, patterns::kStreamBufferOffset) = nullptr;
    stream = nullptr;
}

// Every stream loses its buffer, as in the engine's own reset, except the skinned ones. The ring is not rewound and the
// used counts stay, so the second build takes new space after the first one's; the next frame's own reset frees all.
inline void release_all_but_skins(uint8_t* device, const void* skinVtable, const void* bufferVtable) {
    for (uint32_t i = 0; i < patterns::kDynPoolSets; ++i) {
        uint8_t* pool = device + i * patterns::kDynPoolStride;
        uint8_t** vertex = at<uint8_t**>(pool, patterns::kDynPoolVertexArrayOffset);
        for (int k = 0, n = at<int>(pool, patterns::kDynPoolVertexUsedOffset); k < n; ++k) {
            uint8_t* stream = at<uint8_t*>(vertex[k], patterns::kDynBufferStreamOffset);
            if (stream && at<const void*>(vertex[k], 0) == bufferVtable && at<const void*>(stream, 0) == skinVtable)
                continue;
            detach(vertex[k]);
        }
        uint8_t** second = at<uint8_t**>(pool, patterns::kDynPoolSecondArrayOffset);
        for (int k = 0, n = at<int>(pool, patterns::kDynPoolSecondUsedOffset); k < n; ++k) detach(second[k]);
    }
}

// Whether a stream may keep the buffer it has. `sizeNow` is what its mesh needs now: another size means the mesh changed
// its level of detail between the eyes, so the kept vertices are another level's. Such a stream is detached.
inline bool keep_or_detach(uint8_t* buffer, int sizeNow) {
    if (at<int>(buffer, patterns::kDynBufferSizeOffset) == sizeNow) return true;
    detach(buffer);
    return false;
}

} // namespace bvr::b1r::skin_share
