#pragma once
// 2026-10-25: WHAT EACH HAND HOLDS, and which hand a trigger pull casts from - the base of the mix-and-match
// system (the owner's plan: any weapon or plasmid in either hand, the same or mixed, each hand with its own wheel).
// Pure logic, no engine reads: host suite tools\tests\hand-loadout-tests.cpp.
//
// The game itself has ONE hand item at a time: a holdable (drawn in the right hand) or an ability (the left hand,
// "plasmid mode"). This layer says what each PHYSICAL hand holds on top of that, and routes the triggers so every
// hand's pull is that hand's own:
//   - today's rules: the game's item in its own hand; with dual-wielded plasmids on and a plasmid in hand, the
//     right hand holds the SAME plasmid (resolve());
//   - the trigger router: a hand holding a plasmid feeds the game's plasmid trigger, and its pull is latched as a
//     cast from that hand (the engine's cast arrives after the trigger is let go, from an anim notify), so the cast
//     seam can run the cast once per hand that asked (take()).
// The mix-and-match work fills the slots from each hand's wheel instead of from these rules; the router and the
// per-hand cast need no change for a plasmid in either hand, and a weapon slot already routes to the game's
// weapon trigger.
#include <math.h>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::loadout {

enum class Kind : uint8_t { Empty, Weapon, Plasmid };

struct Slot {
    Kind kind = Kind::Empty;
    char key[48] = {}; // the item: the aim profile key ("ElectricBolt", "Shotgun", ...), "" when unknown
    // 2026-10-25: this hand's item runs on its OWN hands actor (second_hands.h) - its trigger goes to that actor,
    // never to the game's input; the game's single plasmid stays the other hand's.
    bool ownHands = false;
    bool same(const Slot& o) const { return kind == o.kind && strcmp(key, o.key) == 0; }
};

struct Loadout {
    Slot hand[2]; // 0 the left hand, 1 the right hand (physical)
    bool plasmid(int h) const { return hand[h & 1].kind == Kind::Plasmid; }
    bool weapon(int h) const { return hand[h & 1].kind == Kind::Weapon; }
    int plasmid_hands() const { return (plasmid(0) ? 1 : 0) + (plasmid(1) ? 1 : 0); }
};

inline void set_key(Slot& s, const char* key) {
    size_t i = 0;
    for (; key && key[i] && i + 1 < sizeof s.key; ++i) s.key[i] = key[i];
    s.key[i] = 0;
}

// Today's rules. The game's own item goes to its own hand (a weapon in the right, a plasmid in the left); with
// `dualPlasmids` the right hand holds the same plasmid while a plasmid is in hand - on its own hands actor when
// `rightOwnHands` (second_hands.h made one), else on the game's one input (the cast run once per hand that asked).
// 2026-12-11: with `gunPlasmid` and a weapon in hand, the LEFT hand holds the player's plasmid on its own hands
// actor (second_hands.h) beside the gun, so the game never swaps hands modes for it.
inline Loadout resolve(bool plasmidInHand, const char* plasmidKey, bool weaponInHand, const char* weaponKey,
                       bool dualPlasmids, bool rightOwnHands = true, bool gunPlasmid = false) {
    Loadout l;
    if (plasmidInHand) {
        l.hand[0].kind = Kind::Plasmid;
        set_key(l.hand[0], plasmidKey);
        if (dualPlasmids) {
            l.hand[1] = l.hand[0];
            l.hand[1].ownHands = rightOwnHands; // the right hand's plasmid is a second, independent one
        }
    } else if (weaponInHand) {
        l.hand[1].kind = Kind::Weapon;
        set_key(l.hand[1], weaponKey);
        if (gunPlasmid) {
            l.hand[0].kind = Kind::Plasmid;
            l.hand[0].ownHands = true;
        }
    }
    return l;
}

// The game's two fire triggers as they should reach it.
struct GameTriggers {
    uint8_t plasmid = 0; // the plasmid (ability) trigger
    uint8_t weapon = 0;  // the weapon trigger
    bool own[2] = {false, false}; // a hand whose item runs on its own hands actor: its trigger is pulled
};

// Which hands one cast comes from.
struct CastPlan {
    bool hand[2] = {false, false};
    int count() const { return (hand[0] ? 1 : 0) + (hand[1] ? 1 : 0); }
};

// Routes the physical triggers and latches each hand's cast. Not thread-safe: the owner serialises route() (the
// XInput thread) and take() (the game thread).
struct CastRouter {
    static constexpr uint8_t kPull = 64;          // a trigger past this is pulled
    static constexpr uint64_t kLatchMs = 2000;    // a pull older than this asked for a cast that never came
    static constexpr int kGapPolls = 2;           // the plasmid trigger let go this long before a second hand's pull
    bool latched[2] = {false, false};
    uint64_t latchMs[2] = {0, 0};
    bool was[2] = {false, false};
    int gap = 0;

    // `trig` the physical triggers (0 left, 1 right). Only meaningful while some hand holds a plasmid; with none
    // the triggers pass as the game composed them and nothing is latched.
    GameTriggers route(const Loadout& l, const uint8_t trig[2], uint64_t nowMs) {
        GameTriggers out;
        if (l.plasmid_hands() == 0) {
            was[0] = was[1] = false;
            gap = 0;
            out.plasmid = trig[0];
            out.weapon = trig[1];
            return out;
        }
        uint8_t plasmidLevel = 0;
        for (int h = 0; h < 2; ++h) {
            const bool down = trig[h] > kPull;
            if (l.hand[h].ownHands) {
                // Its own hands actor takes the pull; the game's input never sees it.
                out.own[h] = down;
                was[h] = false;
                continue;
            }
            if (l.plasmid(h)) {
                if (down && !was[h]) {
                    latched[h] = true;
                    latchMs[h] = nowMs;
                    // another plasmid hand already holding the game's trigger down: let it go first, so the game
                    // sees a fresh press for this one
                    if (was[1 - h] && l.plasmid(1 - h)) gap = kGapPolls;
                }
                if (trig[h] > plasmidLevel) plasmidLevel = trig[h];
            } else if (l.weapon(h)) {
                if (trig[h] > out.weapon) out.weapon = trig[h];
            }
            was[h] = down;
        }
        if (gap > 0) {
            --gap;
            out.plasmid = 0;
        } else {
            out.plasmid = plasmidLevel;
        }
        return out;
    }

    // At the engine's cast: the hands whose pulls asked for it (consumed). None fresh: `fallbackHand` (the game's
    // own cast - a scripted one, or a pull this router never saw).
    CastPlan take(const Loadout& l, uint64_t nowMs, int fallbackHand) {
        CastPlan p;
        for (int h = 0; h < 2; ++h) {
            if (latched[h] && l.plasmid(h) && !l.hand[h].ownHands && nowMs - latchMs[h] <= kLatchMs) p.hand[h] = true;
            latched[h] = false;
        }
        if (p.count() == 0 && fallbackHand >= 0) p.hand[fallbackHand & 1] = true;
        return p;
    }
};

// ---- gun + plasmid: the gun stays out ------------------------------------------------------------------------------
// A new plasmid makes the game switch to it and put the gun away (ShockPlayer.AddAvailableAbilityClass, issue #363).
// With gun + plasmid on the player never asks for plasmid mode, so once the game's hands idle there after a gun, the
// gun is asked back; the new plasmid stays in the other hand. A save made in plasmid mode shows no gun first.
struct GunKeep {
    static constexpr uint64_t kRetryMs = 700; // an equip that did not take is asked again
    bool hadGun = false;
    uint64_t askedMs = 0;
    bool ask(bool enabled, bool weaponMode, bool abilityIdle, uint64_t nowMs) {
        if (!enabled || weaponMode) {
            hadGun = enabled;
            askedMs = 0;
            return false;
        }
        if (!hadGun || !abilityIdle || (askedMs && nowMs - askedMs < kRetryMs)) return false;
        askedMs = nowMs;
        return true;
    }
};

// ---- a weapon in hand, across an equip -----------------------------------------------------------------------------
// An equip leaves the hands empty for some frames (the gun asked back after a plasmid change, a weapon change). Read as
// "no gun", that destroyed the second hands and let a wheel's held hand swap reach the game, which puts the gun away.
struct WeaponLatch {
    static constexpr uint64_t kGapMs = 1000; // the simulator's re-equip gap is about 350 ms
    uint64_t seenMs = 0;
    // `plasmidInHand`: the game's hands are in plasmid mode, which ends it at once. `known`: the held item is read.
    bool step(bool plasmidInHand, bool known, uint64_t nowMs) {
        if (plasmidInHand) seenMs = 0;
        else if (known) seenMs = nowMs;
        return seenMs && nowMs - seenMs < kGapMs;
    }
};

// ---- the aim aids (laser, reticle) --------------------------------------------------------------------------------
// 2026-12-16: the wrench and the research camera do not shoot along a ray: no aid while one is in hand. Nor before
// the item is known (an empty key): a wrench just picked up showed the laser until its name was read.
inline bool no_aim_item(const char* key) {
    return !key || !key[0] || !strcmp(key, "Wrench") || !strcmp(key, "ResearchCamera");
}
// The left hand's ray beside a gun: before the first plasmid that hand is empty, so there is no ray to show. Nor while it
// holds the gun with the other hand (`holdsGun`): it casts nothing then.
inline bool left_ray_beside_gun(bool gunPlasmid, bool holdsPlasmid, bool holdsGun, bool rayValid) {
    return gunPlasmid && holdsPlasmid && !holdsGun && rayValid;
}
// The aids drawn into the eye image. `suppressed`: nothing in the hands, or a scene owns the view - core hides only
// its own quads for that.
inline bool aids_in_image(bool on, bool gameplayView, bool rayValid, bool suppressed) {
    return on && gameplayView && rayValid && !suppressed;
}
// How solid a ray's aids are drawn, by where the ray ends in the view: a beam to a place the player cannot see tells
// nothing. `end` is that point from the head (forward, right, up; any unit), the tangents are the view's half angles, the
// wider of the two eyes. Solid up to kFadeFrom of the edge, fading from there, gone at the edge and past it.
struct EndInView {
    static constexpr float kFadeFrom = 0.75f; // of the edge's tangent: the last 8 degrees of a 50-degree half view
    // The edge: the headset's, or the game image's when that is narrower (F10 FOV; 0 = not read yet).
    static constexpr float edge_tan(float headset, float image) { return image > 0.0f && image < headset ? image : headset; }
    static float opacity(const float end[3], float tanH, float tanV) {
        if (end[0] <= 0.0f || tanH <= 0.0f || tanV <= 0.0f) return 0.0f;
        const float h = fabsf(end[1]) / (end[0] * tanH), v = fabsf(end[2]) / (end[0] * tanV);
        const float t = (1.0f - (h > v ? h : v)) / (1.0f - kFadeFrom);
        if (t <= 0.0f) return 0.0f;
        return t >= 1.0f ? 1.0f : t * t * (3.0f - 2.0f * t);
    }
};

} // namespace bvr::b1r::loadout
