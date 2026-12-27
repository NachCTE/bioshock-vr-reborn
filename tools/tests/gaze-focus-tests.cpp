// gaze-focus-tests.cpp - host tests for src/game/bioshock1r/gaze_focus.h: which ray the game looks along for the thing
// to use, and how it stays on what the eyes found. Run `.\tools\host-test.ps1 gaze-focus`.
#include "game/bioshock1r/gaze_focus.h"

#include <cstdio>

using namespace bvr::b1r::gaze_focus;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got, double want) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.4f want %.4f\n", what, got, want);
    }
}

static void look(float yawDeg, float pitchDeg, float out[3]) {
    const float y = yawDeg / 57.29578f, p = pitchDeg / 57.29578f;
    out[0] = cosf(y) * cosf(p);
    out[1] = sinf(y) * cosf(p);
    out[2] = sinf(p);
}

// Things to use as balls 200 units away, and the game: a look every 125 ms along the ray the logic hands out.
struct Thing { float yaw, pitch, radius; };
struct World {
    State s;
    Thing things[2];
    float headYaw = 40.0f; // where the head points: at nothing
    float eye[3] = {0, 0, 0};
    uint64_t now = 1000;
    int focus = -1;
    int asked = 0;
    Output out;

    int hit(const float from[3], const float dir[3], float* dist = nullptr) const {
        for (int i = 0; i < 2; ++i) {
            float c[3];
            look(things[i].yaw, things[i].pitch, c);
            for (int k = 0; k < 3; ++k) c[k] = c[k] * 200.0f - from[k];
            const float along = c[0] * dir[0] + c[1] * dir[1] + c[2] * dir[2];
            const float d2 = c[0] * c[0] + c[1] * c[1] + c[2] * c[2] - along * along;
            if (along > 0 && d2 <= things[i].radius * things[i].radius) {
                if (dist) *dist = along - sqrtf(things[i].radius * things[i].radius - d2);
                return i;
            }
        }
        return -1;
    }
    int poll(bool valid, float yaw, float pitch) {
        now += 125;
        Input in;
        in.nowMs = now;
        in.gazeValid = valid;
        for (int i = 0; i < 3; ++i) in.eye[i] = eye[i];
        look(yaw, pitch, in.gaze);
        in.found = focus >= 0;
        out = step(s, in, [&](const float* from, const float* dir) {
            ++asked;
            float d = -1.0f;
            hit(from, dir, &d);
            return d;
        });
        float ray[3];
        if (out.source == Source::Head) look(headYaw, 0, ray);
        else for (int i = 0; i < 3; ++i) ray[i] = out.dir[i];
        return focus = hit(eye, ray);
    }
};

// An eye resting on a spot: a repeatable tremble of up to `amp` degrees.
static float tremble(int i, float amp) {
    static const float k[] = {0.1f, -0.8f, 0.9f, 0.3f, -1.0f, 0.6f, -0.2f, 1.0f, -0.6f, 0.0f, 0.8f, -0.9f};
    return k[i % 12] * amp;
}
static World world() {
    World w;
    w.things[0] = {0.0f, 0.0f, 2.8f};  // a small pickup: 0.8 degrees to its edge
    w.things[1] = {12.0f, 0.0f, 6.0f}; // another one beside it
    return w;
}

int main() {
    { // The eyes choose while the head points at nothing; with no eyes the head does.
        World w = world();
        check(w.poll(false, 0, 0) == -1 && w.out.source == Source::Head, "no eyes: the head's ray", w.focus, -1);
        check(w.poll(true, 0, 0) == 0, "the eyes choose, not the head", w.focus, 0);
        w.headYaw = 12.0f;
        check(w.poll(true, 0, 0) == 0, "the head's thing does not take over", w.focus, 0);
    }
    { // A trembling eye keeps a small thing; the raw direction loses it (the negative control).
        World w = world();
        int lost = 0, rawLost = 0;
        w.poll(true, 0, 0);
        for (int i = 0; i < 80; ++i) {
            const float y = tremble(i, 1.2f), p = tremble(i * 5 + 3, 0.8f);
            lost += w.poll(true, y, p) != 0;
            float raw[3];
            look(y, p, raw);
            rawLost += w.hit(w.eye, raw) != 0;
        }
        check(lost == 0, "a trembling eye never loses it", lost, 0);
        check(rawLost > 20, "without the hold it would (control)", rawLost, 40);
        check(w.asked == 1, "one distance check for one thing", w.asked, 1);
        check(w.out.source == Source::Held && w.out.offDeg >= 0, "held, and it says how far the eyes are", w.out.offDeg, 1);
    }
    { // Walking past: the ray follows the spot, not the first direction.
        World w = world();
        w.poll(true, 0, 0);
        int lost = 0;
        for (int i = 0; i < 20; ++i) {
            w.eye[1] += 3.0f;
            const float yaw = atan2f(-w.eye[1], 200.0f) * 57.29578f;
            lost += w.poll(true, yaw + tremble(i, 1.0f), 0) != 0;
        }
        check(lost == 0, "kept while walking past it", lost, 0);
    }
    { // One wild sample and a blink keep it; closed eyes give it back to the head.
        World w = world();
        w.poll(true, 0, 0);
        w.poll(true, 0.2f, 0);
        check(w.poll(true, 9, -20) == 0, "one wild sample", w.focus, 0);
        w.poll(true, 0.1f, 0);
        for (int i = 0; i < 3; ++i) check(w.poll(false, 0, 0) == 0, "a blink", w.focus, 0);
        w.poll(false, 0, 0);
        check(w.poll(false, 0, 0) == -1 && w.out.source == Source::Head, "eyes shut for long: the head", w.focus, -1);
        w.headYaw = 0.0f;
        check(w.poll(false, 0, 0) == 0 && w.poll(false, 0, 0) == 0 && w.out.source == Source::Head,
              "what the head found is not held", static_cast<int>(w.out.source), 0);
    }
    { // Looking away: at another thing within two looks, just beside it within half a second.
        World w = world();
        w.poll(true, 0, 0);
        w.poll(true, 0, 0);
        w.poll(true, 12, 0);
        check(w.poll(true, 12, 0) == 1, "the next thing by the second look", w.focus, 1);
        w = world();
        w.poll(true, 0, 0);
        w.poll(true, 0, 0);
        int looks = 0;
        while (looks < 20 && w.poll(true, 3, 0) == 0) ++looks;
        check(looks >= 2 && looks <= 4, "beside it: let go in 0.25-0.5 s (looks)", looks, 3);
    }
    { // The thing is taken: the ray is the eyes' again at once.
        World w = world();
        w.poll(true, 0, 0);
        w.poll(true, 0.5f, 0);
        w.things[0].yaw = 90.0f;
        w.poll(true, 1, 0);
        w.poll(true, 1, 0);
        check(w.out.source == Source::Gaze, "gone: no hold left", static_cast<int>(w.out.source), 1);
    }
    printf("gaze-focus: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
