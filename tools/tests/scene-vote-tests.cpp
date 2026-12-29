// Host tests for core/gfx/scene_vote.h - which render target the HUD capture takes for the world.
//
//   ahead     - looking ahead the view takes the most draws, with the rule or without it
//   down      - looking down at water the half-size reflection takes more (434 against 406 in Welcome): the view still
//               wins with the rule, and loses without it (control)
//   lights    - by the windows of Fisheries the light mask takes more (286 against 252): the view still wins when the
//               mask is known, and loses when it is not (control); a mask alone still counts
//   sizes     - the world has the back buffer's size in every DLSS mode, so the rule never drops it
//   table     - draws are counted per target, a full table drops newcomers and keeps its counts
#include "core/gfx/scene_vote.h"

#include <cstdint>
#include <cstdio>
#include <initializer_list>

using namespace bvr::hud;

static int g_checks = 0, g_fails = 0;

static ID3D11Resource* target(uintptr_t id) { return reinterpret_cast<ID3D11Resource*>(id * 16); }

static void check_u(uintptr_t got, uintptr_t want, const char* what) {
    ++g_checks;
    if (got == want) return;
    ++g_fails;
    printf("FAIL %s: got %llu, want %llu\n", what, static_cast<unsigned long long>(got), static_cast<unsigned long long>(want));
}

struct Pass {
    uintptr_t id;
    unsigned width, draws;
};

// The interval's passes in draw order; returns the winner's id, 0 for none.
template <int P>
static uintptr_t winner(const Pass (&passes)[P], unsigned frameWidth, bool rule) {
    SceneVote votes[4] = {};
    for (const Pass& p : passes)
        for (unsigned i = 0; i < p.draws; ++i)
            if (!never_world(rule, p.width, frameWidth)) count_draw(votes, target(p.id));
    const SceneVote* best = busiest(votes);
    return best ? reinterpret_cast<uintptr_t>(best->res) / 16 : 0;
}

int main() {
    enum : uintptr_t { kReflection = 1, kView = 2, kHands = 3, kLightMask = 4, kShadowMap = 5 };

    // ---- ahead ----
    const Pass ahead[] = {{kReflection, 1024, 420}, {kView, 2048, 618}, {kHands, 2048, 8}};
    check_u(winner(ahead, 2048, true), kView, "looking ahead, with the rule");
    check_u(winner(ahead, 2048, false), kView, "looking ahead, without it");

    // ---- down ----
    const Pass down[] = {{kReflection, 1024, 434}, {kView, 2048, 406}, {kHands, 2048, 8}};
    check_u(winner(down, 2048, true), kView, "looking down at water, with the rule");
    check_u(winner(down, 2048, false), kReflection, "looking down at water, without it (control)");
    const Pass odd[] = {{kReflection, 1032, 434}, {kView, 2065, 406}};
    check_u(winner(odd, 2065, true), kView, "half of an odd width, rounded down");

    // ---- lights ----
    for (bool known : {true, false}) {
        SceneVote lights[4] = {};
        for (int i = 0; i < 149; ++i) count_draw(lights, target(kView));
        for (int i = 0; i < 286; ++i) count_draw(lights, target(kLightMask), known);
        for (int i = 0; i < 144; ++i) count_draw(lights, target(kShadowMap));
        for (int i = 0; i < 103; ++i) count_draw(lights, target(kView));
        check_u(reinterpret_cast<uintptr_t>(busiest(lights)->res) / 16, known ? kView : kLightMask,
                known ? "many lights, the mask known" : "many lights, the mask not known (control)");
    }
    SceneVote maskFirst[4] = {};
    for (int i = 0; i < 40; ++i) count_draw(maskFirst, target(kLightMask), true);
    check_u(reinterpret_cast<uintptr_t>(busiest(maskFirst)->res) / 16, kLightMask, "a mask alone still counts");
    count_draw(maskFirst, target(kView));
    check_u(reinterpret_cast<uintptr_t>(busiest(maskFirst)->res) / 16, kView, "a thin view after the mask wins");

    // ---- sizes ----
    for (unsigned w : {688u, 1024u, 1384u, 2064u, 3024u}) check_u(never_world(true, w, w), 0, "a target of the back buffer's size counts");
    check_u(never_world(true, 1025, 2048), 0, "just over half counts");
    check_u(never_world(true, 1024, 0), 0, "nothing is dropped before the back buffer's size is known");
    check_u(never_world(false, 512, 2048), 0, "nothing is dropped for a game that did not ask");

    // ---- table ----
    const Pass none[] = {{kReflection, 1024, 50}};
    check_u(winner(none, 2048, true), 0, "a reflection alone is no world");
    SceneVote votes[4] = {};
    for (int id : {1, 2, 3, 4, 2, 5, 5, 5, 2}) count_draw(votes, target(id));
    check_u(votes[1].n, 3, "draws of one target add up");
    check_u(reinterpret_cast<uintptr_t>(busiest(votes)->res) / 16, 2, "a fifth target finds no slot");
    SceneVote tie[4] = {};
    for (int id : {7, 8}) count_draw(tie, target(id));
    check_u(reinterpret_cast<uintptr_t>(busiest(tie)->res) / 16, 7, "the first of equals wins");

    printf("scene-vote: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
