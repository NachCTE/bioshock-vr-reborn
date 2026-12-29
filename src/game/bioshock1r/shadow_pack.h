#pragma once
// A quicker search for room in the shadow atlas (rendering-and-lenses.md "Room in the shadow atlas"). The engine asks
// for a place for every shadow that is left, once per batch, and each time walks the whole tree of a full atlas. Here a
// node remembers the largest square that still fits below it, so a part without room is passed over; the place found is
// the engine's own. Host tests: tools/tests/shadow-pack-tests.cpp.
#include <algorithm>
#include <cstdint>
#include <vector>

namespace bvr::b1r::shadow_pack {

// The engine's atlas layout and its tree. A node without children is free room, or one map when `used`.
struct Node {
    int32_t child[2]; // -1: none
    uint16_t x, y, w, h;
    uint8_t used, pad[3];
};
static_assert(sizeof(Node) == 0x14);

struct Layout {
    uint32_t w, h; // what the maps take so far
    uint32_t powerOfTwo;
    Node* nodes;
    int32_t count, capacity;
};

class Finder {
public:
    // The free node that the engine's search from the root ends at, or -1. `grow`: the maps may take more of the atlas
    // than so far. The engine then splits the node down to the size.
    int find(const Layout& layout, uint32_t w, uint32_t h, bool grow) {
        // Room only shrinks while a layout is being filled, so what is remembered never hides any. A layout begins with
        // one node.
        if (&layout != layout_ || layout.count == 1) {
            layout_ = &layout;
            room_.clear();
        }
        room_.resize(static_cast<size_t>(layout.count), 0xFFFF);
        return visit(layout, 0, w, h, grow);
    }

private:
    int visit(const Layout& layout, int i, uint32_t w, uint32_t h, bool grow) {
        if (std::min(w, h) > room_[i]) return -1;
        const Node& n = layout.nodes[i];
        if (n.child[0] == -1) {
            room_[i] = n.used ? uint16_t{0} : std::min(n.w, n.h);
            const bool fits = !n.used && n.w >= w && n.h >= h && (grow || (n.x + w <= layout.w && n.y + h <= layout.h));
            return fits ? i : -1;
        }
        int found = visit(layout, n.child[0], w, h, grow);
        if (found == -1) found = visit(layout, n.child[1], w, h, grow);
        room_[i] = std::max(room_[n.child[0]], room_[n.child[1]]);
        return found;
    }

    const Layout* layout_ = nullptr;
    std::vector<uint16_t> room_; // by node: no larger square fits below it
};

// Hooks the engine's search once; Stereo calls it when it starts.
void install();

} // namespace bvr::b1r::shadow_pack
