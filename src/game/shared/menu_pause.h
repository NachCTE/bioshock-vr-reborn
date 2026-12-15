#pragma once

#include <cstdint>

namespace bvr::game {

// Pauses the game while the F10 menu is open. A pause somebody else holds stays theirs. Each game says how it reads and
// changes its own pause. Game thread only.
class MenuPause {
public:
    virtual ~MenuPause() = default;
    // `allowed`: the player is in a level, so a pause makes sense.
    void tick(bool allowed);

protected:
    enum class State { Unknown, Running, Paused };
    virtual State state() = 0;
    // False when the game refused.
    virtual bool set_paused(bool on) = 0;
    // True when a menu of the game's own is up by now and will end the pause itself.
    virtual bool handed_over() { return false; }

private:
    bool ours_ = false;
    uint64_t nextTryMs_ = 0;
};

} // namespace bvr::game
