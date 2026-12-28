// The turn axis above full tilt (src/core/input/turn_curve.h): below it the stick is untouched, above it the turn
// rate goes on rising without a jump.
#include "core/input/turn_curve.h"

#include <cstdio>
#include <initializer_list>

using bvr::input::turn_drive;

static int g_failed = 0;
static void check(bool ok, const char* what, float got, float want) {
    if (ok) return;
    ++g_failed;
    printf("FAIL %s: got %.4f, want %.4f\n", what, got, want);
}

// The game's own answer to a stick value (its dead zone, then squared), in units of its top rate. `jump` adds the
// faster turn it switches to past 0.94, which is what the gain replaces.
static float game_rate(float stick, float gain, bool jump) {
    const float n = (stick - bvr::input::kTurnDeadZone) / (1.0f - bvr::input::kTurnDeadZone);
    if (n <= 0.0f) return 0.0f;
    return n * n * (jump && n > 0.94f ? 2.5f : gain);
}

// The largest change of rate for a hundredth of tilt, at this turn speed.
static float worst_step(float speed, bool jump) {
    float worst = 0.0f, last = 0.0f;
    for (int i = 0; i <= 100; ++i) {
        const auto t = turn_drive(static_cast<float>(i) / 100.0f, speed);
        const float rate = game_rate(t.stick, t.gain, jump);
        if (rate - last > worst) worst = rate - last;
        if (rate < last - 1e-5f) check(false, "the rate falls as the stick tilts further", rate, last);
        last = rate;
    }
    return worst;
}

int main() {
    for (float v : {-1.0f, -0.4f, 0.0f, 0.3f, 1.0f}) {
        check(turn_drive(v, 1.0f).stick == v, "stick at speed 1", turn_drive(v, 1.0f).stick, v);
        check(turn_drive(v, 1.0f).gain == 1.0f, "gain at speed 1", turn_drive(v, 1.0f).gain, 1.0f);
    }
    check(turn_drive(0.5f, 1.4f).stick == 0.7f, "part tilt is scaled", turn_drive(0.5f, 1.4f).stick, 0.7f);
    check(turn_drive(-0.9f, 1.4f).stick == -1.0f, "left stays left", turn_drive(-0.9f, 1.4f).stick, -1.0f);
    check(turn_drive(-0.9f, 1.4f).gain == turn_drive(0.9f, 1.4f).gain, "left as fast as right",
          turn_drive(-0.9f, 1.4f).gain, turn_drive(0.9f, 1.4f).gain);
    for (float speed : {1.2f, 1.4f, 2.0f, 3.0f}) {
        const float full = turn_drive(1.0f, speed).gain;
        check(full > 2.499f && full <= bvr::input::kTurnMaxGain, "full tilt is the game's fast turn", full, 2.5f);
        check(worst_step(speed, false) < 0.2f, "a jump in the turn rate", worst_step(speed, false), 0.2f);
    }
    for (int i = 0; i <= 100; ++i) { // a higher speed never turns slower
        const float tilt = static_cast<float>(i) / 100.0f;
        const auto a = turn_drive(tilt, 1.4f), b = turn_drive(tilt, 2.0f);
        const float ra = game_rate(a.stick, a.gain, false), rb = game_rate(b.stick, b.gain, false);
        if (rb < ra - 1e-5f) check(false, "2.0x slower than 1.4x", rb, ra);
    }
    // Negative control: the cut stick with the game's faster turn does jump.
    check(worst_step(1.4f, true) > 1.0f, "control: the old turn jumps", worst_step(1.4f, true), 1.0f);
    if (!g_failed) printf("turn-curve: ok\n");
    return g_failed != 0;
}
