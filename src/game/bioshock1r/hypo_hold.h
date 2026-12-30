#pragma once
// BS1, with a gun out: the reload button (X) held injects an EVE hypo, a short press stays the game's. Reload acts on the
// press, so while a hypo could be used the press is kept back until it is known which of the two it is: let go early, the
// game gets the press then; held, the game never sees it. With nothing to inject the press goes straight through.
// Pure: tools/tests/hypo-hold-tests.cpp.

#include <cstdint>

namespace bvr::b1r {

struct HypoHold {
    static constexpr uint64_t kHoldMs = 500; // as long as the game's own hold for the map
    static constexpr uint64_t kTapMs = 100;  // a short press handed on late: down for several frames of a slow game

    enum class St { Up, Pass, Wait, Tap, Taken };
    St st = St::Up;
    uint64_t since = 0;

    struct Out {
        bool x;      // the button as the game gets it
        bool inject; // once per hold
    };

    // down: the button. ready: an EVE hypo could be injected now (one owned, the bar not full, the plasmid hand idle and
    // free, no hackable machine in view).
    Out step(bool down, bool ready, uint64_t now) {
        if (st == St::Tap && now - since >= kTapMs) st = St::Up;
        if (st == St::Up && down) {
            st = ready ? St::Wait : St::Pass;
            since = now;
        }
        switch (st) {
            case St::Wait:
                if (!down) {
                    st = St::Tap;
                    since = now;
                } else if (!ready) {
                    st = St::Pass; // a machine came into view, the hand took the gun: the press is the game's after all
                } else if (now - since >= kHoldMs) {
                    st = St::Taken;
                    return {false, true};
                }
                break;
            case St::Pass:
            case St::Taken:
                if (!down) st = St::Up;
                break;
            default: break;
        }
        return {st == St::Pass || st == St::Tap, false};
    }
};

// Without gun + plasmid the game's own hands inject, and they can only with a plasmid up: they switch to the plasmids, use
// the hypo and take the gun back.
struct HypoSwap {
    static constexpr uint64_t kStepMs = 3000;   // a switch or an injection that has not finished by then is given up
    static constexpr uint64_t kRefusedMs = 700; // no injection began by then: the game did not take the hypo

    enum class Act { None, Plasmids, Use, Weapons };
    enum class St { Off, Switch, Inject };
    St st = St::Off;
    uint64_t since = 0;
    bool began = false;

    // ask: the button was held. plasmidIdle: the game's hands idle with a plasmid up.
    Act step(bool ask, bool plasmidIdle, uint64_t now) {
        const uint64_t t = now - since;
        if (st == St::Off) {
            if (!ask) return Act::None;
            st = St::Switch;
            since = now;
            return Act::Plasmids;
        }
        if (st == St::Switch && plasmidIdle) {
            st = St::Inject;
            since = now;
            began = false;
            return Act::Use;
        }
        if (st == St::Inject && !plasmidIdle) began = true;
        if (t < kStepMs && !(st == St::Inject && plasmidIdle && (began || t >= kRefusedMs))) return Act::None;
        st = St::Off;
        return Act::Weapons;
    }
};

} // namespace bvr::b1r
