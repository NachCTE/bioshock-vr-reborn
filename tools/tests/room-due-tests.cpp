// room-due-tests.cpp - when the room snapshot takes an eye image (core/vr/room_due.h). Run with
// tools/host-test.ps1 room-due.
#include "core/vr/room_due.h"

#include <cstdio>

using namespace bvr::vr;

namespace {

int g_checks = 0;
int g_failed = 0;

void check(const char* what, uint64_t got, uint64_t want) {
    ++g_checks;
    if (got == want) return;
    ++g_failed;
    std::printf("FAIL %s: %llu, want %llu\n", what, static_cast<unsigned long long>(got),
                static_cast<unsigned long long>(want));
}

// One second of images `frame` ms apart; the adapter has an image's depth when it was asked for it one image earlier,
// or never. Counts what the room took.
struct Taken { uint64_t withDepth = 0, without = 0; };
Taken run(uint64_t frame, uint64_t total, bool waits, bool depthWorks) {
    Taken t;
    uint64_t last = 0;
    bool asked = false;
    for (uint64_t now = frame; now <= total; now += frame) {
        const bool depth = asked && depthWorks;
        asked = room_due::wants_depth(now - last);
        if (!room_due::take(now - last, waits, depth)) continue;
        ++(depth ? t.withDepth : t.without);
        last = now;
    }
    return t;
}

}

int main() {
    Taken t = run(11, 1100, true, true);
    check("90 Hz: every image taken has depth", t.without, 0);
    check("90 Hz: ten a second, none lost to the wait", t.withDepth, 10);
    t = run(100, 1000, true, true);
    check("10 Hz: every image taken has depth", t.without, 0);
    check("10 Hz: still taken", t.withDepth > 3, true);
    t = run(11, 5500, true, false);
    check("no depth at all: the room still fills", t.without > 3, true);
    t = run(11, 1100, false, false);
    check("a game that never asked: as before", t.without, 10);
    check("due, no depth: waits", room_due::take(100, true, false), false);
    check("the same image where nothing waits: taken", room_due::take(100, false, false), true);
    check("a fade or the HUD in the image: never taken, however long the wait", room_due::take(5000, true, true, true), false);
    std::printf("room-due: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
