// recenter-tests.cpp - host tests for core/vr/local_moves and bioshock1r/recenter_plan: the camera's height and place when
// the runtime moves the LOCAL space under them. Run `.\tools\host-test.ps1 recenter`.
//
// Each case plays frames the way the mod does: the runtime's poses in LOCAL, the change event, the reference the camera
// keeps. What is checked is the camera's offset from the game's eye height, which is the head minus the reference.
//
//   late     - the session starts during play: LOCAL jumps from the floor to the head after the first recenter
//   normal   - LOCAL has moved before play starts: one recenter, no second one
//   system   - the runtime's own recenter during play, seated and standing
//   mod      - the mod's recenter keeps the standing height and takes the seated one
//   restart  - a second session starts with LOCAL on the floor again
//   event    - a change time in the future waits for the first pose at or after it
//   recorded - poses that are not live never count as a move
//   control  - without the space number the late start stays 1.6 m off, so the suite can fail
#include "core/vr/local_moves.h"
#include "game/bioshock1r/recenter_plan.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {

int g_failed = 0;
int g_checks = 0;

void near_m(const char* what, float got, float want) {
    ++g_checks;
    if (std::fabs(got - want) > 1e-4f) {
        ++g_failed;
        printf("FAIL %s: got %.3f m, want %.3f m\n", what, got, want);
    }
}

void equal(const char* what, int got, int want) {
    ++g_checks;
    if (got != want) {
        ++g_failed;
        printf("FAIL %s: got %d, want %d\n", what, got, want);
    }
}

struct Rig {
    bvr::vr::LocalMoves moves;
    bvr::b1r::camera::RecenterPlanner planner;
    bool useSpace = true;
    bool standing = false;
    bool have = false;
    int taken = 0;
    long long now = 0;
    float originX = 0.0f, originY = 0.0f; // LOCAL's origin in the room; y = 0 is the floor
    float headX = 0.0f, headY = 1.6f;     // the head in the room
    float refX = 0.0f, refY = 0.0f;
    float up = 0.0f, side = 0.0f; // the camera's offset on the last play frame

    void move_local_to_head() {
        originX = headX;
        originY = headY;
        moves.pending(now);
    }

    void frame(bool play, bool requested = false, bool heightPending = false) {
        ++now;
        const uint32_t space = moves.locate(now);
        if (!play) return;
        const float x = headX - originX, y = headY - originY;
        const auto p = planner.plan(useSpace ? space : 0, requested, have, standing, heightPending);
        if (p.take) {
            refX = x;
            if (p.height) refY = y;
            have = true;
            ++taken;
        }
        side = x - refX;
        up = y - refY;
    }
};

void late() {
    for (bool standing : {false, true}) {
        Rig r;
        r.standing = standing;
        r.frame(true);
        near_m("late: height before the move", r.up, 0.0f);
        r.move_local_to_head();
        r.frame(true);
        near_m(standing ? "late: standing height after the move" : "late: seated height after the move", r.up, 0.0f);
        r.frame(true);
        equal("late: recenters", r.taken, 2);
    }
}

void normal() {
    Rig r;
    r.frame(false);
    r.move_local_to_head();
    for (int i = 0; i < 5; ++i) r.frame(false);
    for (int i = 0; i < 5; ++i) r.frame(true);
    equal("normal: recenters", r.taken, 1);
    r.headY = 1.1f;
    r.frame(true);
    near_m("normal: a crouch lowers the camera", r.up, -0.5f);
}

void system_recenter() {
    for (bool standing : {false, true}) {
        Rig r;
        r.standing = standing;
        r.frame(true);
        r.headX = 0.8f;
        r.frame(true);
        near_m("system: a step moves the camera", r.side, 0.8f);
        r.move_local_to_head();
        r.frame(true);
        near_m("system: place", r.side, 0.0f);
        near_m("system: height", r.up, 0.0f);
    }
}

void mod_recenter() {
    Rig r;
    r.standing = true;
    r.frame(true);
    r.headY = 1.0f;
    r.headX = 0.5f;
    r.frame(true, true);
    near_m("mod: a standing recenter keeps the height", r.up, -0.6f);
    near_m("mod: and takes the place", r.side, 0.0f);
    r.frame(true, true, true);
    near_m("mod: the first one after seated takes the height", r.up, 0.0f);
    r.standing = false;
    r.headY = 1.2f;
    r.frame(true, true);
    near_m("mod: a seated recenter takes the height", r.up, 0.0f);
}

void restart() {
    for (bool standing : {false, true}) {
        Rig r;
        r.standing = standing;
        r.move_local_to_head();
        r.frame(true);
        r.originX = r.originY = 0.0f; // the new session's LOCAL, on the floor
        r.frame(true);
        r.move_local_to_head();
        r.frame(true);
        near_m("restart: height", r.up, 0.0f);
    }
}

void event_time() {
    bvr::vr::LocalMoves m;
    equal("event: the first space", static_cast<int>(m.locate(100)), 1);
    m.pending(200);
    equal("event: before the change time", static_cast<int>(m.locate(199)), 1);
    equal("event: at the change time", static_cast<int>(m.locate(200)), 2);
    equal("event: once", static_cast<int>(m.locate(300)), 2);
}

void recorded() {
    bvr::b1r::camera::RecenterPlanner p;
    p.plan(1, false, false, false, false);
    equal("recorded: a replayed pose", p.plan(0, false, true, false, false).take, 0);
    equal("recorded: back to the same space", p.plan(1, false, true, false, false).take, 0);
    equal("recorded: a move made meanwhile", p.plan(2, false, true, true, false).height, 1);
}

void control() {
    Rig r;
    r.useSpace = false;
    r.frame(true);
    r.move_local_to_head();
    r.frame(true);
    near_m("control: the camera drops without the space number", r.up, -1.6f);
}

} // namespace

int main() {
    late();
    normal();
    system_recenter();
    mod_recenter();
    restart();
    event_time();
    recorded();
    control();
    printf("recenter: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
