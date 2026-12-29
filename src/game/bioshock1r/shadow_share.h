#pragma once
// The lamps' shadow maps, drawn once for both eyes (rendering-and-lenses.md "Shadow maps once for both eyes"). A shadow
// map is the scene as the lamp sees it, so the second eye can use the first one's. The engine draws them in batches, all
// into one atlas, and here each batch of the first eye keeps an atlas of its own.
// Host tests: tools/tests/shadow-share-tests.cpp.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bvr::b1r::shadow_share {

// The engine's record of one shadow.
inline constexpr int kInfoWords = 0xD0 / 4;

// Words that say nothing about the picture: the pointer to the casters, which are compared themselves, and the ones the
// constructor (0x690FE0) leaves as it finds them.
inline constexpr bool ignored(int word) { return word == 1 || word == 6 || word == 7 || word >= 0xBC / 4; }

using Key = std::vector<uintptr_t>;

inline void start_batch(Key& key, const int target[4]) { key.assign(target, target + 4); }

inline void add_shadow(Key& key, const uint32_t* info, uintptr_t caster, const uintptr_t* attached, int count) {
    for (int w = 0; w < kInfoWords; ++w)
        if (!ignored(w)) key.push_back(info[w]);
    key.push_back(static_cast<uintptr_t>(count));
    key.push_back(caster);
    key.insert(key.end(), attached, attached + count);
}

// The batches the first eye drew in this frame. A batch's index is the index of its atlas.
class Drawn {
public:
    static constexpr int kMax = 32;

    void clear() { count_ = 0; }
    int count() const { return count_; }

    int find(const Key& key) const {
        for (int i = 0; i < count_; ++i)
            if (keys_[i] == key) return i;
        return -1;
    }

    // -1 when every atlas is taken: that batch is drawn for each eye, as in the game.
    int add(const Key& key) {
        if (count_ == kMax) return -1;
        keys_[count_] = key;
        return count_++;
    }

private:
    Key keys_[kMax];
    int count_ = 0;
};

// Hooks the engine's shadow batches once; Stereo calls it when it starts.
void install();

// Before the first scene build of a frame. `stereo`: a second build follows.
void begin_frame(bool stereo);

} // namespace bvr::b1r::shadow_share
