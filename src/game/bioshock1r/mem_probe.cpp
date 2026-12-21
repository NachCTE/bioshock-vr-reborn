#include "game/bioshock1r/mem_probe.h"

#include "core/util/log.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

namespace bvr::b1r::mem_probe {
namespace {

constexpr DWORD kSampleMs = 50;
std::atomic<uint64_t> g_current{0}; // used virtual bytes, latest sample
std::atomic<uint64_t> g_peak{0};    // highest sample since the last on_map
std::atomic<uint64_t> g_total{0};   // the process's virtual address space
std::atomic<bool> g_started{false};

// ponytail: samples the whole process, not the game heap. Good enough to compare loads; a heap walk is the upgrade path.
DWORD WINAPI sampler(LPVOID) {
    for (;;) {
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) {
            const uint64_t used = ms.ullTotalVirtual - ms.ullAvailVirtual;
            g_total = ms.ullTotalVirtual;
            g_current = used;
            uint64_t peak = g_peak.load();
            while (used > peak && !g_peak.compare_exchange_weak(peak, used)) {
            }
        }
        Sleep(kSampleMs);
    }
}

} // namespace

void start() {
    if (g_started.exchange(true)) return;
    HANDLE t = CreateThread(nullptr, 0, sampler, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else BVR_LOG("[memprobe] CreateThread failed (%lu) - no address-space samples", GetLastError());
}

// The name changes while the new map is still loading, so the peak is reported when the map is LEFT: it then covers
// that map's whole load and its play. Game thread only.
void on_map(const wchar_t* map) {
    static wchar_t s_prev[64] = L"(start)";
    const uint64_t cur = g_current.load();
    uint64_t peak = g_peak.exchange(cur);
    if (cur > peak) peak = cur;
    BVR_LOG("[memprobe] left %ls: peak %u MB; entering %ls, now %u MB of %u MB", s_prev,
            static_cast<unsigned>(peak >> 20), map, static_cast<unsigned>(cur >> 20),
            static_cast<unsigned>(g_total.load() >> 20));
    wcsncpy_s(s_prev, map, _TRUNCATE);
}

} // namespace bvr::b1r::mem_probe
