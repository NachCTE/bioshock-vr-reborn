// Host tests for game/bioshock1r/quest_arrow_place.h: the quest arrow far enough out for both eyes to see one.
#include "game/bioshock1r/quest_arrow_place.h"

#include <cmath>
#include <cstdio>
#include <iterator>

namespace {
int g_failed = 0;
void check(bool ok, const char* what, double got, double want) {
    if (!ok) ++g_failed;
    printf("  [%s] %s: %.3f against %.3f\n", ok ? "PASS" : "FAIL", what, got, want);
}
// Degrees between the directions the eyes, 6.4 uu apart, see it in.
double apart(const float o[3]) { return 2 * std::atan2(3.2, o[0]) * 57.29578; }
} // namespace

int main() {
    using namespace bvr::b1r::quest_arrow;
    // The game's four: wide and narrow screen, mouse and pad.
    float offs[][3] = {{26.5f, 0, 7.5f}, {20.5f, 0, 7.5f}, {28.5f, 0, 7.5f}, {22.0f, 0, 7.5f}};
    check(apart(offs[0]) > 10, "control: where the game holds it the eyes disagree", apart(offs[0]), 10);
    for (auto& o : offs) {
        const double high = std::atan2(o[2], o[0]);
        check(move_out(o), "moved", o[0], 0);
        check(apart(o) < 2.5, "the eyes agree", apart(o), 2.5);
        check(std::fabs(std::atan2(o[2], o[0]) - high) < 1e-5, "as high in the view", std::atan2(o[2], o[0]), high);
        const float once = o[0];
        check(!move_out(o) && o[0] == once, "not moved again", o[0], once);
    }
    float none[3] = {}, bad[3] = {NAN, 0, 0};
    check(!move_out(none) && !move_out(bad), "nothing sensible to move", none[0], 0);
    printf("quest-arrow: %d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
