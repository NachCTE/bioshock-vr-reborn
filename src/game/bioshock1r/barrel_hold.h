#pragma once
// Which barrel the aim ray uses this frame (issue #217). Pure, host-tested by tools\tests\barrel-hold-tests.cpp;
// aim.cpp's update_barrel feeds it. docs/bioshock1/engine/aim-and-fire.md "The barrel at rest".
//
// The barrel is kept in the gun hand's controller frame. That is right for a gun held in one hand: it is rigid with the
// controller. While the other hand turns the gun, the barrel moves in that frame, so a value measured then is only good
// for that frame. A hold (recoil, a reload, a clip) therefore never keeps the last measurement; it goes back to the
// barrel this gun had at rest in one hand.

#include <cstdint>

namespace bvr::b1r::barrel_hold {

struct Input {
    bool turned = false;     // the gun as last drawn was turned by the other hand, the ease-out after letting go included
    bool recoil = false;     // a clip's own motion of the gun plays on the controller
    bool reloading = false;  // a manual reload
    bool clipOwns = false;   // a clip places the hand, so the gun is not at the controller
    bool readable = false;   // the drawn gun's muzzle can be read
    bool haveRest = false;   // this gun's rest is known
    bool unusable = false;   // the barrel in use was measured on a turned gun, or there is none
};
enum class Use {
    Measure, // the drawn gun, now
    Rest,    // this gun's barrel at rest in one hand
    Keep,    // what is in use
};

inline Use choose(const Input& in) {
    const bool live = in.readable && !in.clipOwns;
    if (in.turned && live) return Use::Measure; // a kick included: the shot leaves along the drawn barrel
    if (!in.recoil && !in.reloading && live) return Use::Measure;
    if (in.haveRest) return Use::Rest;
    // Never seen at rest. A reload can last minutes, so follow the gun; a kick is short, so keep what came before it,
    // unless that is no use either.
    if (live && (!in.recoil || in.unusable)) return Use::Measure;
    return Use::Keep;
}

// When a measurement is the gun's rest: idle, in one hand. The first idle frames can still be the end of the equip's
// swing, so they only stand in until the idle has lasted kSettleMs.
constexpr uint64_t kSettleMs = 500;
class RestGate {
public:
    // `idle`: measured this frame, one-handed, in the idle state. `settled`: the known rest came from a settled idle.
    bool store(bool idle, bool settled, uint64_t nowMs) {
        if (!idle) {
            idle_ = false;
            return false;
        }
        if (!idle_) since_ = nowMs;
        idle_ = true;
        return this->settled(nowMs) || !settled;
    }
    bool settled(uint64_t nowMs) const { return idle_ && nowMs - since_ >= kSettleMs; }
    void reset() { idle_ = false; }

private:
    bool idle_ = false;
    uint64_t since_ = 0;
};

} // namespace bvr::b1r::barrel_hold
