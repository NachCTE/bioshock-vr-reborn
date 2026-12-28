#pragma once
// BS1: when the mod itself holds the game paused (the F10 menu, the headset's own menu), and when it lets go. A pause
// somebody else holds (a wheel, the pause menu) stays theirs. Pure: tools/tests/pause-hold-tests.cpp.

#include <cstdint>

namespace bvr::b1r {

struct PauseHold {
    enum class Act { None, Pause, Resume };
    static constexpr uint64_t kRetryMs = 250; // the game refuses while the player dies or teleports

    bool ours = false; // the caller sets it when the game accepted Act::Pause
    uint64_t nextMs = 0;

    // paused: the level's Pauser is set, by anyone. screenUp: a menu, a machine or a wheel is open. It stops the world
    // without us, and ends or keeps its own pause, so nothing is taken or given back under it.
    Act step(bool wanted, bool paused, bool gameplay, bool screenUp, uint64_t now) {
        if (!paused) ours = false; // resumed by the game, or a new level
        if (wanted) {
            if (paused || !gameplay || screenUp || now < nextMs) return Act::None;
            nextMs = now + kRetryMs;
            return Act::Pause;
        }
        if (!ours || screenUp) return Act::None;
        ours = false;
        return Act::Resume;
    }
};

} // namespace bvr::b1r
