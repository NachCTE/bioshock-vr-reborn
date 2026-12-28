// Host tests for src/game/bioshock1r/swf_purge_gate.h: which thread may delete the Flash renderer's textures.
// The list below behaves like the game's (no lock, the last slot kept after a removal), and the interleaving is
// played out step by step, so the result does not depend on timing.
#include "game/bioshock1r/swf_purge_gate.h"

#include <cstdio>
#include <vector>

using bvr::b1r::swf_purge::LoadingThread;

static int g_failed = 0;

static void check(bool ok, const char* what, int got, int want) {
    if (ok) return;
    std::printf("FAIL %s: got %d, want %d\n", what, got, want);
    ++g_failed;
}

namespace {

constexpr uint32_t kGame = 10, kLoading = 20, kNextLoading = 30;

struct Texture {
    int refs = 0;
    int deletes = 0;
};

// The game's list: a count, and slots that keep their old pointer after the count drops.
struct TextureList {
    std::vector<Texture*> slots = std::vector<Texture*>(16, nullptr);
    int count = 0;

    void purge() {
        for (int i = count - 1; i >= 0; --i) {
            if (slots[i]->refs != 0) continue;
            ++slots[i]->deletes;
            for (int k = i; k + 1 < count; ++k) slots[k] = slots[k + 1];
            --count;
        }
    }
};

// The game thread reads the count, the loading thread purges, and the game thread writes its count and its slot.
// Returns how often the texture that dies later is deleted.
int deletes_after_overlap(bool gated) {
    LoadingThread loading;
    loading.enter(kLoading);
    Texture dead, late, fresh;
    late.refs = 1;
    fresh.refs = 1;
    TextureList list;
    list.slots[0] = &dead;
    list.slots[1] = &late;
    list.count = 2;

    const int seen = list.count;
    if (!gated || loading.may_purge(kLoading)) list.purge();
    list.count = seen + 1;
    list.slots[seen] = &fresh;

    late.refs = 0;
    loading.leave(kLoading);
    if (loading.may_purge(kGame)) list.purge();
    return late.deletes;
}

} // namespace

int main() {
    LoadingThread t;
    check(t.may_purge(kGame), "no loading screen: the game thread purges", t.may_purge(kGame), 1);
    t.enter(kLoading);
    check(!t.may_purge(kLoading), "the loading thread does not purge", t.may_purge(kLoading), 0);
    check(t.may_purge(kGame), "the game thread still purges", t.may_purge(kGame), 1);

    // The next loading screen starts before the last one has returned.
    t.enter(kNextLoading);
    t.leave(kLoading);
    check(!t.may_purge(kNextLoading), "the old thread's end keeps the new one out", t.may_purge(kNextLoading), 0);
    t.leave(kNextLoading);
    check(t.may_purge(kNextLoading), "after its end the id is free again", t.may_purge(kNextLoading), 1);

    // Negative control: without the gate the same steps delete one texture twice.
    const int ungated = deletes_after_overlap(false);
    check(ungated == 2, "without the gate the texture is deleted twice", ungated, 2);
    const int gated = deletes_after_overlap(true);
    check(gated == 1, "with the gate it is deleted once", gated, 1);

    if (g_failed) return 1;
    std::printf("swf-purge: all checks passed\n");
    return 0;
}
