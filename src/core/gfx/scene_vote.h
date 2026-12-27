#pragma once
// Which render target is the world: the one that takes the most depth-tested draws of an interval. Pure logic, no D3D11,
// so tools/tests/scene-vote-tests.cpp can run it. hud_capture.cpp owns the state and the thresholds.

struct ID3D11Resource;

namespace bvr::hud {

struct SceneVote {
    ID3D11Resource* res; // identity only
    unsigned n;
};

// A water reflection is drawn at half size, and looking down it takes more draws than the view itself.
// frameWidth 0 = the back buffer is not known yet, everything counts.
inline bool never_world(bool halfSizeNotWorld, unsigned targetWidth, unsigned frameWidth) {
    return halfSizeNotWorld && frameWidth && targetWidth * 2 <= frameWidth;
}

template <int N>
void count_draw(SceneVote (&votes)[N], ID3D11Resource* res) {
    for (SceneVote& v : votes) {
        if (v.res && v.res != res) continue;
        v.res = res;
        ++v.n;
        return;
    }
}

// The first of equals wins; nullptr when nothing was drawn.
template <int N>
SceneVote* busiest(SceneVote (&votes)[N]) {
    SceneVote* best = nullptr;
    for (SceneVote& v : votes)
        if (v.res && (!best || v.n > best->n)) best = &v;
    return best;
}

} // namespace bvr::hud
