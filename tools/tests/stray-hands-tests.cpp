// Host tests for game/bioshock1r/stray_hands.h: hands a saved game brought back, told from the ones in use.
#include "game/bioshock1r/stray_hands.h"

#include <cstdio>

namespace {
int g_failed = 0;
void check(const char* what, int got, int want) {
    if (got != want) ++g_failed;
    printf("  [%s] %s: %d against %d\n", got == want ? "PASS" : "FAIL", what, got, want);
}
struct Actor {
    int cls;
    bool ours, pawns;
};
int kHands, kDoor;
} // namespace

int main() {
    // The game's hands, a door, an empty slot, a stray, the mod's own pair, another pawn's hands, a second stray.
    Actor a[] = {{1, false, true}, {2, false, false}, {1, false, false}, {1, true, false}, {1, false, true}, {1, false, false}};
    void* level[] = {&a[0], &a[1], nullptr, &a[2], &a[3], &a[4], &a[5]};
    auto find = [&](const void* mainHands, void** out, int max) {
        return bvr::b1r::stray_hands::find(
            7, mainHands, [&](int i) { return level[i]; },
            [](const void* p) -> const void* {
                const int c = static_cast<const Actor*>(p)->cls;
                return c == 1 ? &kHands : c == 2 ? &kDoor : nullptr;
            },
            [](const void* p) { return static_cast<const Actor*>(p)->ours; },
            [](const void* p) { return static_cast<const Actor*>(p)->pawns; }, out, max);
    };
    void* out[8] = {};
    check("both strays found", find(&a[0], out, 8), 2);
    check("the first is the stray", out[0] == &a[2], 1);
    check("the second is the stray", out[1] == &a[5], 1);
    check("no more than asked for", find(&a[0], out, 1), 1);
    check("nothing without the game's hands", find(nullptr, out, 8), 0);
    Actor unread{0, false, false}; // its class could not be read: nothing is like it
    check("nothing when the hands' class is not read", find(&unread, out, 8), 0);
    a[2].pawns = a[5].ours = true;
    check("hands in use are never strays", find(&a[0], out, 8), 0);
    printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
