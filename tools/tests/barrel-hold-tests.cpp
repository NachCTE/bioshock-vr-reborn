// barrel-hold-tests.cpp - host tests for src/game/bioshock1r/barrel_hold.h, which barrel the BS1 aim ray uses (#217).
// Run `.\tools\host-test.ps1 barrel-hold`.
//
// Each case plays a gun frame by frame: the other hand turns it 40 degrees while it holds, and 150 ms after letting go it
// is back. The ray's error is the barrel in use against the drawn one. The rule before the fix runs beside it and must
// fail the release cases (the negative control).
#include "game/bioshock1r/barrel_hold.h"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace bvr::b1r::barrel_hold;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.3f want %.3f\n", what, got, want);
    }
}

struct Frame {
    bool held = false, recoil = false, reload = false, clip = false, idle = true, readable = true;
    float equipDeg = 0; // the equip's swing
};
struct Result {
    float worst = 0; // degrees between the ray and the gun without its kick, over the frames asked for
    int rests = 0;
};

// `script` gives each frame's state; the error counts from `fromMs`.
static Result play(const std::function<Frame(int)>& script, int endMs, int fromMs, bool fixed) {
    constexpr float kTurn = 40.0f;
    RestGate gate;
    float used = 0, rest = 0, weight = 0;
    bool haveRest = false, settled = false, lastTurned = false, held = false, valid = false;
    int letGo = -1000;
    Result r;
    for (int t = 0; t < endMs; t += 11) {
        const Frame f = script(t);
        if (f.held) letGo = t, weight = 1;
        else weight = std::fmax(0.0f, 1.0f - (t - letGo) / 150.0f);
        const float drawn = kTurn * weight + f.equipDeg;
        if (fixed) {
            Input in;
            in.turned = weight > 0;
            in.recoil = f.recoil;
            in.reloading = f.reload;
            in.clipOwns = f.clip;
            in.readable = f.readable;
            in.haveRest = haveRest;
            in.unusable = lastTurned || !held;
            if (f.reload) settled = false; // as update_barrel does
            const Use use = choose(in);
            if (use == Use::Rest) used = rest, lastTurned = false, held = true;
            if (use == Use::Measure) {
                used = drawn;
                lastTurned = in.turned;
                held = true;
                const bool idle = f.idle && !in.turned && !f.recoil && !f.reload;
                if (gate.store(idle, settled, static_cast<uint64_t>(t))) {
                    rest = drawn;
                    haveRest = true;
                    settled = gate.settled(static_cast<uint64_t>(t));
                    ++r.rests;
                }
            } else {
                gate.reset();
            }
        } else if (!((!f.held && f.recoil && valid) || (f.reload && valid)) && f.readable && !f.clip) {
            used = drawn; // the rule before: a hold keeps the last one measured, and looks at the grip only
            valid = true;
        }
        if (t >= fromMs) r.worst = std::fmax(r.worst, std::fabs(used - drawn));
    }
    return r;
}

static void both(const char* what, const std::function<Frame(int)>& script, int endMs, int fromMs, bool oldFails) {
    const float now = play(script, endMs, fromMs, true).worst, before = play(script, endMs, fromMs, false).worst;
    check(now < 0.5f, what, now, 0);
    if (oldFails) check(before > 10.0f, "  control: the rule before the fix is off there", before, 40);
}

int main() {
    both("let go while shooting", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        f.recoil = t > 1500 && t < 5000;
        f.idle = !f.recoil;
        return f;
    }, 6000, 1000, true);
    both("let go, then shoot 50 ms later", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        f.recoil = t > 2050 && t < 3000;
        f.idle = !f.recoil;
        return f;
    }, 4000, 1000, true);
    both("let go, then reload 50 ms later", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        f.reload = t > 2050 && t < 9000;
        f.idle = !f.reload;
        return f;
    }, 9500, 1000, true);
    both("let go while shooting, then reload", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        f.recoil = t > 1500 && t < 2600;
        f.reload = t >= 2600 && t < 9000;
        f.idle = !f.recoil && !f.reload;
        return f;
    }, 9500, 1000, true);
    both("quick grabs during a reload", [](int t) {
        Frame f;
        f.reload = t > 1000 && t < 6000;
        f.held = (t > 2000 && t < 2300) || (t > 3000 && t < 3200);
        f.idle = !f.reload;
        return f;
    }, 6500, 1000, true);
    both("reload straight after the equip's swing", [](int t) {
        Frame f;
        f.equipDeg = t < 300 ? 30.0f * (300 - t) / 300 : 0.0f;
        f.reload = t > 200 && t < 9000;
        f.idle = false;
        return f;
    }, 9500, 400, true);
    both("grabbed and let go under fire before it ever idled", [](int t) {
        Frame f;
        f.held = t < 1000;
        f.recoil = t > 500 && t < 3000;
        f.idle = false;
        return f;
    }, 3500, 0, true);
    both("a gun left open by a cancelled reload, reloaded, then quick shots", [](int t) {
        Frame f;
        f.equipDeg = t < 2000 ? 90.0f : 0.0f; // idle and open until the reload closes it
        f.reload = t > 1500 && t < 3000;
        f.recoil = t > 3100 && (t - 3100) % 700 < 600;
        f.idle = !f.reload && !f.recoil;
        return f;
    }, 6000, 3000, false);
    both("the first thing a new gun does is shoot", [](int) {
        Frame f;
        f.equipDeg = 25.0f; // anything but the controller's own direction
        f.recoil = true;
        f.idle = false;
        return f;
    }, 1000, 0, false);
    both("a clip owns the hand after letting go", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        f.clip = t > 2000 && t < 4000;
        f.idle = !f.clip;
        return f;
    }, 5000, 2200, true);
    both("let go and nothing else", [](int t) {
        Frame f;
        f.held = t > 1000 && t < 2000;
        return f;
    }, 3000, 1000, false);

    {
        // One hand: a shot's kick must not move the ray. The kick is drawn as a swing of the gun the ray may not follow.
        Input in;
        in.readable = in.recoil = in.haveRest = true;
        check(choose(in) == Use::Rest, "a one-handed shot leaves along the barrel at rest");
        in.haveRest = false;
        check(choose(in) == Use::Keep, "a one-handed shot with no rest known keeps the barrel before the kick");
        in.haveRest = in.turned = true;
        check(choose(in) == Use::Measure, "a two-handed burst follows the drawn barrel, the kick included");
        in.clipOwns = true;
        check(choose(in) == Use::Rest, "a clip that owns the hand: the rest");
        in.haveRest = false;
        check(choose(in) == Use::Keep, "a clip that owns the hand, no rest: what is in use");
        in = Input{};
        in.haveRest = true;
        check(choose(in) == Use::Rest, "an unreadable muzzle: the rest");
        in = Input{};
        in.readable = true;
        check(choose(in) == Use::Measure, "an idle gun is measured");
    }
    {
        RestGate g;
        check(g.store(true, false, 1000), "the first idle frame stands in when nothing is known");
        check(!g.store(true, true, 1100), "a fresh idle does not replace a settled rest");
        check(!g.settled(1499) && g.settled(1500), "settled after 500 ms");
        check(g.store(true, true, 1600), "a settled idle does replace it");
        check(!g.store(false, true, 1700) && !g.store(true, true, 1800), "any break starts the wait again");
    }

    printf("barrel-hold: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
