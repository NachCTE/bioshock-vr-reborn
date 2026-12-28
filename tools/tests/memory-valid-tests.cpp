// memory-valid-tests.cpp - host tests for bvr::pattern_scan::is_memory_valid, the check in front of every read of the
// game's objects. Run with `.\tools\host-test.ps1 memory-valid`.
//
// What it pins:
//   - an answer never outlives the memory: freed or closed off after a good answer, the same address fails
//   - a range past the end of its region fails, also when the region was seen before
//   - a thread's guard page stays armed
//   - a repeated check costs far less than the system call it replaces
#include "core/hooks/pattern_scan.cpp"

#include <cstdio>

using bvr::pattern_scan::is_memory_valid;

static int g_checks = 0, g_fails = 0;

static void check(bool got, bool want, const char* what) {
    ++g_checks;
    if (got != want) {
        ++g_fails;
        printf("  FAIL %s: got %d want %d\n", what, got, want);
    }
}

static double us_per_call(const uint8_t* p, bool viaWindows, size_t apart = 0) { // `apart`: takes turns with another address
    constexpr int kCalls = 20000;
    double best = 1e9;
    for (int round = 0; round < 5; ++round) {
        LARGE_INTEGER a, b, f;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&a);
        for (int i = 0; i < kCalls; ++i) {
            MEMORY_BASIC_INFORMATION mbi;
            const uint8_t* at = p + (i & 1) * apart;
            if (viaWindows ? !VirtualQuery(at, &mbi, sizeof(mbi)) : !is_memory_valid(at, 4)) return 1e9;
        }
        QueryPerformanceCounter(&b);
        const double us = (b.QuadPart - a.QuadPart) * 1e6 / f.QuadPart / kCalls;
        if (us < best) best = us;
    }
    return best;
}

int main() {
    constexpr size_t kPage = 0x1000;
    DWORD old = 0;
    auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16 * kPage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!m) return 2;

    check(is_memory_valid(nullptr, 4), false, "null");
    check(is_memory_valid(reinterpret_cast<void*>(0x8000), 4), false, "low address");
    for (int pass = 0; pass < 2; ++pass) { // the second pass meets a region already seen
        check(is_memory_valid(m, 4), true, "start of a region");
        check(is_memory_valid(m + 16 * kPage - 4, 4), true, "last bytes of a region");
        check(is_memory_valid(m, 16 * kPage), true, "the whole region");
    }

    VirtualFree(m + 8 * kPage, 8 * kPage, MEM_DECOMMIT);
    check(is_memory_valid(m + 8 * kPage, 4), false, "freed after a good answer");
    check(is_memory_valid(m + 8 * kPage - 2, 4), false, "a range into freed memory");
    check(is_memory_valid(m, 9 * kPage), false, "a long range into freed memory");
    check(is_memory_valid(m, 4), true, "the part still there");
    VirtualAlloc(m + 8 * kPage, 8 * kPage, MEM_COMMIT, PAGE_READWRITE);
    check(is_memory_valid(m + 8 * kPage, 4), true, "committed again");

    VirtualProtect(m + 2 * kPage, kPage, PAGE_NOACCESS, &old);
    check(is_memory_valid(m + 2 * kPage, 4), false, "no access after a good answer");

    auto* g = static_cast<uint8_t*>(VirtualAlloc(nullptr, kPage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE | PAGE_GUARD));
    check(is_memory_valid(g, 4), false, "guard page");
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(g, &mbi, sizeof(mbi));
    check((mbi.Protect & PAGE_GUARD) != 0, true, "guard page still armed");

    const double ours = us_per_call(m, false), windows = us_per_call(m, true);
    printf("  a repeated check %.4f us, VirtualQuery %.4f us\n", ours, windows);
    check(ours * 4 < windows, true, "a repeated check is at least 4 times cheaper than VirtualQuery");

    // The game's objects lie all over its memory: two regions 16 MB apart are both remembered.
    constexpr size_t kApart = 0x1000000;
    auto* far2 = static_cast<uint8_t*>(VirtualAlloc(nullptr, 2 * kApart, MEM_RESERVE, PAGE_READWRITE));
    if (!far2 || !VirtualAlloc(far2, kPage, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(far2 + kApart, kPage, MEM_COMMIT, PAGE_READWRITE)) return 2;
    const double turns = us_per_call(far2, false, kApart), turnsWindows = us_per_call(far2, true, kApart);
    printf("  taking turns %.4f us, VirtualQuery %.4f us\n", turns, turnsWindows);
    check(turns * 4 < turnsWindows, true, "two regions 16 MB apart do not push each other out");

    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
