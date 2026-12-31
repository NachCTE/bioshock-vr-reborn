// hand-loadout-tests.cpp - host tests for src/game/bioshock1r/hand_loadout.h, what each hand holds and which
// hand a trigger pull casts from (dual-wielded plasmids, the base of mix-and-match). Run
// `.\tools\host-test.ps1 hand-loadout`.
//
// What has to hold:
//   resolve - a plasmid goes to the left hand, a weapon to the right; dual puts the same plasmid in the right
//             hand too, and never a weapon
//   route   - no plasmid in either hand: the triggers pass unchanged; a plasmid in both hands: either trigger
//             drives the game's plasmid trigger and the weapon trigger stays quiet; a single plasmid hand leaves
//             the weapon hand's trigger on the weapon trigger
//   latch   - a RISING pull latches its hand, a held one does not latch again; the second hand's pull while the
//             first is down lets the plasmid trigger go for the gap so the game sees a press
//   take    - casts come from the hands that pulled, both together, consumed once; a stale pull is dropped; none
//             fresh falls back to the given hand; a latch on a hand that no longer holds a plasmid does not cast
//   aids    - no laser from an empty hand: none for an unknown item, none beside a gun without a plasmid, none in the
//             eye image while the aids are suppressed
#include "game/bioshock1r/hand_loadout.h"

#include <cstdio>

using namespace bvr::b1r::loadout;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.3f want %.3f\n", what, got, want);
    }
}

int main() {
    // resolve
    {
        Loadout a = resolve(true, "ElectricBolt", false, "", false);
        check(a.plasmid(0) && !a.plasmid(1) && !a.weapon(1), "a plasmid alone is the left hand's");
        Loadout b = resolve(true, "ElectricBolt", false, "", true);
        check(b.plasmid(0) && b.plasmid(1) && b.hand[0].same(b.hand[1]), "dual: the same plasmid in both hands");
        Loadout c = resolve(false, "", true, "Shotgun", true);
        check(c.weapon(1) && !c.plasmid(0) && !c.plasmid(1), "dual never duplicates a weapon");
        Loadout d = resolve(false, "", false, "", true);
        check(d.plasmid_hands() == 0 && !d.weapon(0) && !d.weapon(1), "empty hands hold nothing");
    }
    // aids
    {
        check(no_aim_item("") && no_aim_item(nullptr), "an item not known yet takes no aid");
        check(no_aim_item("Wrench") && no_aim_item("ResearchCamera"), "the wrench and the camera take no aid");
        check(!left_ray_beside_gun(true, false, false, true), "beside a gun, a left hand without a plasmid has no ray");
        check(!left_ray_beside_gun(true, true, true, true), "a hand that holds the gun with the other one has no ray");
        check(!aids_in_image(true, true, true, true), "suppressed: nothing is drawn into the eye image");
        // the end of a ray, from the head (forward, right, up), in a 100 x 100 degree view
        const float t = 1.1918f;
        const float ahead[3] = {300, 40, -60}, behind[3] = {-300, 10, 0}, left[3] = {100, -200, 0}, above[3] = {100, 0, 200};
        const float edge[3] = {100, 100 * t, 0}, past[3] = {100, 0, -103 * t}; // past: a gun at the floor
        auto solid = [&](const float* end) { return EndInView::opacity(end, t, t); };
        check(solid(behind) == 0.0f, "a ray that ends behind the player shows nothing");
        check(solid(left) == 0.0f && solid(above) == 0.0f, "nor one that ends beside or above the view");
        check(solid(edge) == 0.0f && solid(past) == 0.0f, "at the edge and past it nothing is left");
        check(solid(ahead) == 1.0f, "control: a ray that ends well in view is solid");
        // the end carried from the middle to the edge, half a degree at a time: it fades, it does not switch
        float last = 1.0f, step = 0.0f;
        bool falls = true;
        int part = 0;
        for (float deg = 0.0f; deg <= 51.0f; deg += 0.5f) {
            const float at[3] = {100, 0, 100 * tanf(deg * 3.14159265f / 180.0f)};
            const float o = solid(at);
            falls = falls && o <= last;
            step = last - o > step ? last - o : step;
            part += o > 0.0f && o < 1.0f;
            last = o;
        }
        check(falls && last == 0.0f && step < 0.12f && part >= 10, "nearing the edge it fades step by step", step, 0.12f);
        // a headset that sees 60 degrees to a side, over a picture drawn 50 to a side: the picture is the view
        const float wide = 1.7321f, between[3] = {100, 0, -100 * 1.4281f}; // 55 degrees down
        const float e = EndInView::edge_tan(wide, t);
        check(EndInView::opacity(between, e, e) == 0.0f, "an end past the drawn picture shows nothing, whatever the headset could see");
        check(EndInView::opacity(between, wide, wide) > 0.0f, "control: against the headset alone it would show");
        check(EndInView::edge_tan(t, wide) == t && EndInView::edge_tan(t, 0.0f) == t, "a wider picture, or none read, leaves the headset's edge");
        // NEGATIVE CONTROL: the same calls with something in the hand DO show the aids
        check(!no_aim_item("Pistol") && !no_aim_item("Plasmid"), "control: a gun and a plasmid take aids");
        check(left_ray_beside_gun(true, true, false, true), "control: beside a gun, a plasmid has its ray");
        check(aids_in_image(true, true, true, false), "control: not suppressed, the image gets the aids");
        check(!left_ray_beside_gun(false, true, false, true) && !left_ray_beside_gun(true, true, false, false),
              "no left ray without gun + plasmid, or without a valid ray");
        check(!aids_in_image(false, true, true, false) && !aids_in_image(true, false, true, false) &&
                  !aids_in_image(true, true, false, false),
              "nothing in the image when it is off, outside gameplay, or without a ray");
    }
    const Loadout dual = resolve(true, "Incineration", false, "", true);
    // Both hands' plasmids on the GAME's one input (no second hands actor): the router merges and latches.
    Loadout shared = dual;
    shared.hand[1].ownHands = false;
    // ownHands: the right hand's plasmid runs on its own hands actor - its trigger never reaches the game.
    {
        check(dual.hand[1].ownHands && !dual.hand[0].ownHands, "dual: the right hand's plasmid is its own");
        CastRouter r;
        const uint8_t right[2] = {0, 255}, left[2] = {255, 0};
        GameTriggers g = r.route(dual, right, 0);
        check(g.plasmid == 0 && g.weapon == 0 && g.own[1], "own hands: the right pull goes to its own hands only",
              g.plasmid, 0);
        g = r.route(dual, left, 10);
        check(g.plasmid == 255 && !g.own[1], "own hands: the left trigger is the game's plasmid trigger", g.plasmid, 255);
        CastPlan p = r.take(dual, 20, -1);
        check(!p.hand[1], "own hands: the game's cast is never the right hand's", p.count(), 1);
        // NEGATIVE CONTROL: the same pull on the shared loadout DOES feed the game
        CastRouter s;
        g = s.route(shared, right, 0);
        check(g.plasmid == 255, "control: shared, the right pull is the game's plasmid trigger", g.plasmid, 255);
    }
    const Loadout single = resolve(true, "Incineration", false, "", false);
    const Loadout gun = resolve(false, "", true, "Pistol", true);
    // route: pass-through
    {
        CastRouter r;
        const uint8_t t[2] = {200, 120};
        GameTriggers g = r.route(gun, t, 0);
        check(g.plasmid == 200 && g.weapon == 120, "no plasmid in hand: the triggers pass as composed", g.plasmid, 200);
        CastPlan p = r.take(gun, 10, -1);
        check(p.count() == 0, "no plasmid: nothing latched", p.count(), 0);
    }
    // route + take: both hands
    {
        CastRouter r;
        const uint8_t right[2] = {0, 255};
        GameTriggers g = r.route(shared, right, 100);
        check(g.plasmid == 255 && g.weapon == 0, "dual: the right trigger is the plasmid trigger", g.weapon, 0);
        g = r.route(shared, right, 110);
        CastPlan p = r.take(shared, 300, 0);
        check(p.hand[1] && !p.hand[0], "dual: a right pull casts from the right hand only");
        p = r.take(shared, 310, 0);
        check(p.hand[0] && !p.hand[1], "consumed: the next cast without a pull is the fallback hand");
        // left then right while the left is held: the right latches and the plasmid trigger gaps
        const uint8_t left[2] = {255, 0}, both[2] = {255, 255};
        r.route(shared, left, 400);
        g = r.route(shared, both, 410);
        check(g.plasmid == 0, "a second hand's pull lets the plasmid trigger go first", g.plasmid, 0);
        g = r.route(shared, both, 420);
        check(g.plasmid == 0, "for the whole gap", g.plasmid, 0);
        g = r.route(shared, both, 430);
        check(g.plasmid == 255, "then presses it again", g.plasmid, 255);
        p = r.take(shared, 500, 0);
        check(p.hand[0] && p.hand[1], "both pulls: the cast comes from both hands", p.count(), 2);
        // held: no second latch
        r.route(shared, both, 600);
        p = r.take(shared, 700, -1);
        check(p.count() == 0, "a held trigger does not latch again", p.count(), 0);
        // NEGATIVE CONTROL: the same sequence with the hand released in between DOES latch again
        const uint8_t none[2] = {0, 0};
        r.route(shared, none, 800);
        r.route(shared, right, 810);
        p = r.take(shared, 900, -1);
        check(p.hand[1], "control: released and pulled again latches", p.count(), 1);
    }
    // stale
    {
        CastRouter r;
        const uint8_t right[2] = {0, 255};
        r.route(shared, right, 0);
        CastPlan p = r.take(shared, CastRouter::kLatchMs + 1, 0);
        check(p.hand[0] && !p.hand[1], "a stale pull is dropped for the fallback");
    }
    // single plasmid: the right (weapon) hand keeps the weapon trigger
    {
        CastRouter r;
        const uint8_t t[2] = {30, 255};
        GameTriggers g = r.route(single, t, 0);
        check(g.plasmid == 30 && g.weapon == 0, "single: only the plasmid hand drives the plasmid trigger", g.plasmid, 30);
        CastPlan p = r.take(single, 10, 0);
        check(p.hand[0] && !p.hand[1], "single: the right pull is not a cast");
    }
    // gun + plasmid: the gun in the right hand, the plasmid on the left hand's own hands actor
    {
        const Loadout gp = resolve(false, "", true, "Pistol", false, true, true);
        check(gp.weapon(1) && gp.plasmid(0) && gp.hand[0].ownHands, "gun+plasmid: the left hand's own plasmid");
        CastRouter r;
        const uint8_t both[2] = {255, 200};
        GameTriggers g = r.route(gp, both, 0);
        check(g.plasmid == 0 && g.weapon == 200 && g.own[0] && !g.own[1],
              "gun+plasmid: the left pull never reaches the game, the right fires the gun", g.plasmid, 0);
        // NEGATIVE CONTROL: no gunPlasmid, the left trigger is the game's (it swaps to the plasmids)
        g = r.route(gun, both, 10);
        check(g.plasmid == 255 && !g.own[0], "control: without it the left pull is the game's", g.plasmid, 255);
        const Loadout bare = resolve(false, "", false, "", false, true, true);
        check(bare.plasmid_hands() == 0, "gun+plasmid needs a weapon in hand");
    }
    // a latch whose hand stopped holding a plasmid
    {
        CastRouter r;
        const uint8_t right[2] = {0, 255};
        r.route(shared, right, 0);
        CastPlan p = r.take(single, 10, -1);
        check(!p.hand[1], "the right hand let go of the plasmid: its latch does not cast", p.count(), 0);
    }
    // gun + plasmid: a new plasmid makes the game put the gun away (issue #363); it is asked back
    {
        GunKeep k;
        check(!k.ask(true, false, true, 0), "gun keep: no gun seen yet (a save in plasmid mode) asks nothing");
        check(!k.ask(true, true, false, 10), "gun keep: the gun out asks nothing");
        check(!k.ask(true, false, false, 20), "gun keep: not while the hands are busy or a screen is up");
        check(k.ask(true, false, true, 30), "gun keep: hands idle in plasmid mode - ask the gun back");
        check(!k.ask(true, false, true, 40), "gun keep: once, not every frame");
        check(k.ask(true, false, true, 30 + GunKeep::kRetryMs), "gun keep: asked again when it did not take");
        check(!k.ask(false, false, true, 2000), "gun keep: gun + plasmid off");
        check(!k.ask(true, false, true, 3000), "gun keep: off forgets the gun");
    }
    // the gun through an equip: the hands are empty for some frames and it still counts
    {
        WeaponLatch w;
        check(!w.step(false, false, 5), "weapon latch: empty hands with no gun seen are no gun");
        check(w.step(false, true, 10), "weapon latch: a gun in hand");
        check(w.step(false, false, 360), "weapon latch: kept across the equip's empty frames");
        check(!w.step(false, false, 10 + WeaponLatch::kGapMs), "weapon latch: hands left empty end it");
        check(w.step(false, true, 3000), "weapon latch: the gun again");
        check(!w.step(true, false, 3010), "weapon latch: plasmid mode ends it at once");
        check(!w.step(false, false, 3020), "weapon latch: nothing is kept from before the plasmid mode");
    }
    printf("hand-loadout: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
