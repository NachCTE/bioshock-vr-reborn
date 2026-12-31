#pragma once
// The "your hand can grab here" cue of the hand-over, the two-handed grip and the manual reload: one short knock as the
// hand enters the reach (the default), or the steady buzz of BioShock Remastered VR (F10, Haptics.Reach).

#include <atomic>
#include <cstdint>

namespace bvr::b1r {

inline std::atomic<bool> g_reachBuzzContinuous{false};

struct ReachBuzz {
    static constexpr uint64_t kOutMs = 200; // not asked this long: the hand had left the reach
    static constexpr float kTapAmp = 0.6f;
    static constexpr int kTapMs = 40;
    uint64_t seenMs = 0, sentMs = 0;

    // Call only while the hand is in reach. True: send a pulse of `amp` for `ms`, which the caller passes as the
    // continuous buzz's and gets back as the knock's in tap mode.
    bool step(uint64_t now, uint64_t everyMs, float& amp, int& ms) {
        const bool entered = now - seenMs >= kOutMs;
        seenMs = now;
        if (g_reachBuzzContinuous.load(std::memory_order_relaxed)) {
            if (now - sentMs < everyMs) return false;
        } else {
            if (!entered) return false;
            amp = kTapAmp;
            ms = kTapMs;
        }
        sentMs = now;
        return true;
    }
};

} // namespace bvr::b1r
