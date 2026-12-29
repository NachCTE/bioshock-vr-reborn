// shadow-pack-tests.cpp - host tests for src/game/bioshock1r/shadow_pack.h: the quick search ends at the same node as a
// plain walk of the tree. Run `.\tools\host-test.ps1 shadow-pack`.
#include "game/bioshock1r/shadow_pack.h"

#include <cstdio>
#include <random>

using namespace bvr::b1r::shadow_pack;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, int got, int want) {
    ++g_checks;
    if (got != want) {
        if (++g_fails <= 20) printf("  FAIL %s: got %d want %d\n", what, got, want);
    }
}

struct Atlas {
    std::vector<Node> nodes;
    Layout layout{};
    explicit Atlas(uint16_t side) {
        nodes.push_back({{-1, -1}, 0, 0, side, side, 0, {}});
        layout.w = layout.h = 1;
        sync();
    }
    void sync() {
        layout.nodes = nodes.data();
        layout.count = static_cast<int32_t>(nodes.size());
    }
    // The rule itself: the first free node in order that is large enough.
    int plain(int i, uint32_t w, uint32_t h, bool grow) const {
        const Node& n = nodes[i];
        if (n.child[0] != -1) {
            const int found = plain(n.child[0], w, h, grow);
            return found != -1 ? found : plain(n.child[1], w, h, grow);
        }
        if (n.used || n.w < w || n.h < h) return -1;
        return grow || (n.x + w <= layout.w && n.y + h <= layout.h) ? i : -1;
    }
    // Cuts the node down to the size, along the longer rest first, and takes it.
    void take(int i, uint16_t w, uint16_t h) {
        while (nodes[i].w != w || nodes[i].h != h) {
            const Node n = nodes[i];
            Node a = n, b = n;
            if (n.w - w > n.h - h) {
                a.w = w;
                b.x = static_cast<uint16_t>(n.x + w);
                b.w = static_cast<uint16_t>(n.w - w);
            } else {
                a.h = h;
                b.y = static_cast<uint16_t>(n.y + h);
                b.h = static_cast<uint16_t>(n.h - h);
            }
            nodes[i].child[0] = static_cast<int32_t>(nodes.size());
            nodes[i].child[1] = nodes[i].child[0] + 1;
            i = nodes[i].child[0];
            nodes.push_back(a);
            nodes.push_back(b);
        }
        nodes[i].used = 1;
        layout.w = std::max<uint32_t>(layout.w, nodes[i].x + w);
        layout.h = std::max<uint32_t>(layout.h, nodes[i].y + h);
        sync();
    }
};

// Fills atlases until nothing fits, as the engine does: first without growing, then with.
static int fill(Finder& finder, std::mt19937& rng, bool squares) {
    int placed = 0;
    Atlas atlas(1024);
    for (int i = 0; i < 400; ++i) {
        const uint16_t w = static_cast<uint16_t>((rng() % 20 + 1) * 16);
        const uint16_t h = squares ? w : static_cast<uint16_t>((rng() % 20 + 1) * 16);
        int at = -1;
        for (int grow = 0; grow < 2 && at == -1; ++grow) {
            at = atlas.plain(0, w, h, grow != 0);
            check("the same node", finder.find(atlas.layout, w, h, grow != 0), at);
        }
        if (at == -1) continue;
        atlas.take(at, w, h);
        ++placed;
    }
    return placed;
}

int main() {
    std::mt19937 rng(7);
    Finder finder;
    int placed = 0;
    for (int i = 0; i < 40; ++i) placed += fill(finder, rng, i % 4 != 0);
    check("the atlases took maps", placed > 1000, 1);

    // Another layout at another address starts afresh, even when it is half full.
    Atlas full(64), other(1024);
    full.take(0, 64, 64);
    other.take(0, 512, 512);
    check("a full atlas has no room", finder.find(full.layout, 16, 16, true), -1);
    check("another one has", finder.find(other.layout, 16, 16, true), other.plain(0, 16, 16, true));

    // The suite can fail: a search that remembers across layouts would miss the room of a new one.
    Atlas again(64);
    const int before = finder.find(again.layout, 64, 64, true);
    again.take(0, 64, 64);
    const int full2 = finder.find(again.layout, 64, 64, true);
    again.nodes.assign(1, Node{{-1, -1}, 0, 0, 64, 64, 0, {}});
    again.sync();
    check("room, no room, and room again in a new layout at the same address",
          before == 0 && full2 == -1 && finder.find(again.layout, 64, 64, true) == 0, 1);

    printf("shadow-pack: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
