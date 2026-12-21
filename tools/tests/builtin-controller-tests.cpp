// builtin-controller-tests.cpp - host tests for src/core/vr/builtin_controller, the controller drawn when the runtime
// offers no model. Run `.\tools\host-test.ps1 builtin-controller`.
//
// What has to hold:
//   controls - every control the F10 preview points at has its own node with triangles, by the names it matches
//   size     - hand-sized: within 20 cm of the grip origin, the handle round the origin
//   mirror   - the left controller is the right one mirrored in x
#include "core/gfx/glb.cpp"
#include "core/vr/builtin_controller.cpp"

#include <cmath>
#include <cstdio>
#include <cstring>

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

static bool has_part(const bvr::glb::Model& m, const char* name) {
    for (const auto& p : m.primitives)
        if (p.indexCount && m.nodes[p.node].name == name) return true;
    return false;
}

int main() {
    using bvr::vr::builtin_controller::make;
    const bvr::glb::Model left = make(0), right = make(1);
    for (const char* n : {"body", "thumbstick", "button_a", "button_b", "system", "thumbrest", "trigger", "grip"})
        check(has_part(right, n), n);
    for (const char* n : {"body", "thumbstick", "button_x", "button_y", "menu", "thumbrest", "trigger", "grip"})
        check(has_part(left, n), n);
    check(!has_part(left, "button_a") && !has_part(right, "button_x"), "each hand has its own face buttons");

    float far = 0;
    bool valid = true;
    for (uint32_t i : right.indices) valid = valid && i < right.vertices.size();
    for (const auto& v : right.vertices) far = std::fmax(far, std::sqrt(v.pos[0] * v.pos[0] + v.pos[1] * v.pos[1] + v.pos[2] * v.pos[2]));
    check(valid, "indices inside the mesh");
    check(far > 0.05f && far < 0.2f, "hand-sized");

    bool mirrored = left.vertices.size() == right.vertices.size() && left.indices == right.indices;
    for (size_t i = 0; mirrored && i < left.vertices.size(); ++i)
        mirrored = left.vertices[i].pos[0] == -right.vertices[i].pos[0] && left.vertices[i].pos[1] == right.vertices[i].pos[1] &&
                   left.vertices[i].pos[2] == right.vertices[i].pos[2];
    check(mirrored, "left mirrors right");

    printf("builtin-controller: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
