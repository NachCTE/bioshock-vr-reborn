// fire-slots-tests.cpp - host tests for src/game/bioshock1r/fire_slots.h, how the two fire seams'
// out-params are read before the hand's ray is written into them. Run `.\tools\host-test.ps1 fire-slots`.
//
// What has to hold:
//   kinds  - small int32s read as a rotator, unit floats as a direction, large floats as a position
//   zero-B - an all-zero out-param B is the rotator of a view along +X with zero pitch (issue #162)
//   zero   - an all-zero A or C stays unused (negative control: index matters)
#include "game/bioshock1r/fire_slots.h"

#include <cstdio>

using namespace bvr::b1r::fire_slots;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

static void rot(float out[3], int32_t p, int32_t y, int32_t r) {
    int32_t i[3] = {p, y, r};
    memcpy(out, i, sizeof i);
}

int main() {
    float r[3], zero[3] = {0, 0, 0};
    float dir[3] = {0.6f, 0.8f, 0.0f};
    float pos[3] = {-7210.96f, 1106.66f, 2567.15f};

    rot(r, 144, 116, 0);
    check(classify_slot(r) == kRotator, "kinds: (144 116 0) reads as a rotator");
    rot(r, -2000, 55599, 0);
    check(classify_slot(r) == kRotator, "kinds: a negative pitch reads as a rotator");
    check(classify_slot(dir) == kDirection, "kinds: a unit vector reads as a direction");
    check(classify_slot(pos) == kPosition, "kinds: a level position reads as a position");

    check(classify_slot(zero) == kUnused, "zero: classify_slot alone still calls zero unused");
    check(classify_out(zero, kRotatorIndex) == kRotator, "zero-B: an all-zero B is the zero rotator");
    check(classify_out(zero, 0) == kUnused, "zero: an all-zero A stays unused");
    check(classify_out(zero, 2) == kUnused, "zero: an all-zero C stays unused");

    check(classify_out(pos, kRotatorIndex) == kPosition, "kinds: B keeps its value-driven kind when set");
    check(classify_out(dir, 0) == kDirection, "kinds: A keeps its value-driven kind");

    printf("fire-slots: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
