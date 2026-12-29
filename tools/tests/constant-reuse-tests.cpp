// constant-reuse-tests.cpp - host tests for src/game/bioshock1r/constant_reuse.h, which draws may keep the last draw's
// constant buffer. Run `.\tools\host-test.ps1 constant-reuse`.
#include "game/bioshock1r/constant_reuse.h"

#include <cstdio>
#include <memory>
#include <vector>

using namespace bvr::b1r::constant_reuse;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, int got, int want) {
    ++g_checks;
    if (got != want) {
        ++g_fails;
        printf("  FAIL %s: got %d want %d\n", what, got, want);
    }
}

// The engine's upload, with buffers that remember what was written to them.
struct Pool {
    struct Buffer { std::vector<float> data; };
    std::vector<Buffer> buffers;
    std::vector<void*> pointers;
    Ring rings[4]{};
    std::unique_ptr<Last> last = std::make_unique<Last>();
    int uploads = 0;

    Pool() : buffers(4 * kRingSize), pointers(4 * kRingSize) {
        for (size_t i = 0; i < buffers.size(); ++i) pointers[i] = &buffers[i];
        for (int r = 0; r < 4; ++r) rings[r].buffers = &pointers[r * kRingSize];
    }
    Buffer* engine(const std::vector<float>& c) {
        Ring& ring = rings[ring_of(static_cast<uint32_t>(c.size()))];
        auto* b = static_cast<Buffer*>(ring.buffers[ring.next]);
        if (++ring.next >= kRingSize) ring.next = 0;
        b->data = c;
        ++uploads;
        return b;
    }
    // What the detour does. The buffer it returns must hold the constants.
    bool draw(const std::vector<float>& c) {
        const auto n = static_cast<uint32_t>(c.size());
        auto* b = static_cast<Buffer*>(last->find(rings, c.data(), n));
        if (!b) {
            b = engine(c);
            last->store(c.data(), n, b);
        }
        return b->data.size() >= c.size() && equal(b->data.data(), c.data(), n * 4u);
    }
};

int main() {
    check("16 floats, first ring", ring_of(16), 0);
    check("17 floats, second ring", ring_of(17), 1);
    check("80 floats, third ring", ring_of(80), 2);

    const std::vector<float> a(100, 1.0f), shorter(90, 1.0f), longer(110, 1.0f), small(20, 1.0f);
    std::vector<float> tail = a;
    tail[99] = 2.0f;
    {
        Pool p;
        bool right = p.draw(a) && p.draw(a) && p.draw(a);
        check("the same constants: one upload", p.uploads, 1);
        right = p.draw(shorter) && right;
        check("the beginning of them: no upload", p.uploads, 1);
        right = p.draw(longer) && right;
        check("more of them: an upload", p.uploads, 2);
        right = p.draw(a) && p.draw(tail) && right;
        check("the last float differs: an upload", p.uploads, 3);
        right = p.draw(small) && right;
        check("another ring: an upload", p.uploads, 4);
        check("every draw gets its constants", right, 1);
    }
    {
        Pool p; // the newest buffer sits at the end of the ring, and `next` is back at 0
        for (uint32_t i = 0; i < kRingSize; ++i) p.draw(std::vector<float>(100, static_cast<float>(i)));
        check("the ring is around", p.rings[ring_of(100)].next, 0);
        check("still found", p.draw(std::vector<float>(100, 511.0f)) && p.uploads == 512, 1);
    }
    {
        Pool p; // an upload that did not come through us
        p.draw(a);
        p.engine(tail);
        check("someone else took a buffer: an upload", p.draw(a) && p.uploads == 3, 1);
    }
    {
        Pool p; // too many constants to remember
        Last& l = *p.last;
        std::vector<float> big(Last::kMaxFloats + 1, 1.0f);
        l.store(big.data(), static_cast<uint32_t>(big.size()), &p);
        check("too long to remember", l.find(p.rings, big.data(), 8) == nullptr, 1);
    }
    {
        Pool p; // negative control: a buffer with other contents is noticed
        p.draw(a);
        static_cast<Pool::Buffer*>(p.rings[ring_of(100)].buffers[0])->data = tail;
        check("control: a wrong buffer shows", p.draw(a), 0);
    }
    printf("constant-reuse: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
