#include "stream_limit.h"
#include "patterns.h"
#include "core/util/log.h"

#include <windows.h>
#include <cstring>

namespace bvr::b1r::stream_limit {
namespace {

constexpr uint32_t kBytes = 0x1600000; // a 4096 DXT5 texture with its mips is 22,369,622

bool write(uint8_t* at, uint32_t value) {
    DWORD old = 0;
    if (!VirtualProtect(at, sizeof value, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, &value, sizeof value);
    VirtualProtect(at, sizeof value, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof value);
    return true;
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* base = const_cast<uint8_t*>(image.base);
    const auto* buffer = reinterpret_cast<void* const volatile*>(base + patterns::kStreamBufferRva);
    for (uint32_t rva : patterns::kStreamLimitRvas) {
        uint32_t now = 0;
        memcpy(&now, base + rva, sizeof now);
        if (now == patterns::kStreamLimitBytes) continue;
        BVR_LOG("[streamlimit] RVA 0x%X holds 0x%X, not the limit - left alone", rva, now);
        return;
    }
    // The allocations come first in the list. A check is raised only while there is still no buffer, so it can never
    // allow more than the buffer holds.
    for (uint32_t rva : patterns::kStreamLimitRvas) {
        if (*buffer) {
            BVR_LOG("[streamlimit] the engine already has its buffer - left alone");
            return;
        }
        if (!write(base + rva, kBytes)) {
            BVR_LOG("[streamlimit] RVA 0x%X is not writable (error %lu)", rva, GetLastError());
            return;
        }
    }
    BVR_LOG("[streamlimit] streamed textures up to %u bytes (was %u)", kBytes, patterns::kStreamLimitBytes);
}

} // namespace bvr::b1r::stream_limit
