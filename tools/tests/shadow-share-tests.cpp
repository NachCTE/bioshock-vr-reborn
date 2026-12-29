// shadow-share-tests.cpp - host tests for src/game/bioshock1r/shadow_share.h, which shadow maps the second eye may take
// from the first. Run `.\tools\host-test.ps1 shadow-share`.
#include "game/bioshock1r/shadow_share.h"

#include <cstdio>
#include <memory>

using namespace bvr::b1r::shadow_share;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, int got, int want) {
    ++g_checks;
    if (got != want) {
        ++g_fails;
        printf("  FAIL %s: got %d want %d\n", what, got, want);
    }
}

struct Shadow {
    uint32_t info[kInfoWords] = {};
    uintptr_t caster = 0;
    std::vector<uintptr_t> attached;
};
struct Batch {
    int target[4] = {0, 0, 1024, 1024};
    std::vector<Shadow> shadows;
};

static Batch batch(uint32_t seed) {
    Batch b;
    for (uint32_t s = 0; s < 3; ++s) {
        Shadow shadow;
        for (uint32_t w = 0; w < kInfoWords; ++w) shadow.info[w] = seed + s * 1000 + w;
        shadow.caster = seed + s;
        shadow.attached.assign(s, seed + 77);
        b.shadows.push_back(shadow);
    }
    return b;
}

static Key key(const Batch& b) {
    Key k;
    start_batch(k, b.target);
    for (const Shadow& s : b.shadows)
        add_shadow(k, s.info, s.caster, s.attached.data(), static_cast<int>(s.attached.size()));
    return k;
}

int main() {
    auto drawn = std::make_unique<Drawn>();
    const Batch a = batch(1), b = batch(50000);
    check("first batch takes atlas 0", drawn->add(key(a)), 0);
    check("second batch takes atlas 1", drawn->add(key(b)), 1);
    check("the second eye finds the first batch", drawn->find(key(a)), 0);
    check("and the second", drawn->find(key(b)), 1);

    // Every word of the record: either it changes the answer, or it is one of those that say nothing.
    int ignoredWords = 0;
    for (int w = 0; w < kInfoWords; ++w) {
        Batch c = a;
        c.shadows[1].info[w] ^= 1;
        const bool same = drawn->find(key(c)) == 0;
        if (ignored(w)) ++ignoredWords;
        check("a changed word is a different shadow, unless it is ignored", same, ignored(w));
    }
    check("ignored: the caster pointer and the 7 words the constructor leaves", ignoredWords, 8);

    Batch c = a;
    c.shadows[2].caster += 4;
    check("another caster", drawn->find(key(c)), -1);
    c = a;
    c.shadows[2].attached[1] += 4;
    check("another attached part", drawn->find(key(c)), -1);
    c = a;
    c.shadows[2].attached.pop_back();
    check("one attached part fewer", drawn->find(key(c)), -1);
    c = a;
    c.shadows.pop_back();
    check("one shadow fewer", drawn->find(key(c)), -1);
    c = a;
    c.target[2] = 1008;
    check("another atlas size", drawn->find(key(c)), -1);

    drawn->clear();
    check("nothing survives the frame", drawn->find(key(a)), -1);
    for (int i = 0; i < Drawn::kMax; ++i) check("an atlas for each", drawn->add(key(batch(i * 100000 + 1))), i);
    check("none left", drawn->add(key(batch(99))), -1);
    check("and that batch is not found", drawn->find(key(batch(99))), -1);
    check("the last one is", drawn->find(key(batch((Drawn::kMax - 1) * 100000 + 1))), Drawn::kMax - 1);

    printf("shadow-share: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
