// skin-kernel-tests.cpp - host tests for src/game/bioshock1r/skin_kernel.h: the skinned vertices are the ones the
// engine's own loop makes. Run `.\tools\host-test.ps1 skin-kernel`.
#include "game/bioshock1r/skin_kernel.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace bvr::b1r;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, double got, double limit) {
    ++g_checks;
    if (!(got <= limit)) {
        ++g_fails;
        printf("  FAIL %s: %g, limit %g\n", what, got, limit);
    }
}

constexpr int kBones = 47;
struct Scene {
    std::vector<uint8_t> rigid, skinned, palette;
};

static float f(const uint8_t* p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}

static Scene make(int rigid, int skinned) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> pos(-200.0f, 200.0f), unit(-1.0f, 1.0f);
    Scene s;
    const auto put = [](uint8_t* p, float v) { memcpy(p, &v, 4); };
    s.palette.resize(64 * kBones);
    for (int i = 0; i < 16 * kBones; ++i) put(&s.palette[4 * i], (i & 15) < 12 ? unit(rng) : pos(rng));
    const auto vertex = [&](uint8_t* v) {
        for (int i = 0; i < 14; ++i) put(v + 4 * i, i < 3 ? pos(rng) : unit(rng));
    };
    s.rigid.resize(skin_kernel::kRigidStride * rigid);
    for (int i = 0; i < rigid; ++i) {
        uint8_t* v = &s.rigid[skin_kernel::kRigidStride * i];
        vertex(v);
        v[56] = static_cast<uint8_t>(rng() % kBones);
    }
    s.skinned.resize(skin_kernel::kSkinnedStride * skinned);
    for (int i = 0; i < skinned; ++i) {
        uint8_t* v = &s.skinned[skin_kernel::kSkinnedStride * i];
        vertex(v);
        int left = 255;
        for (int b = 0; b < 4; ++b) {
            v[56 + b] = static_cast<uint8_t>(rng() % kBones);
            const int w = b == 3 ? left : static_cast<int>(rng() % (left + 1));
            v[60 + b] = static_cast<uint8_t>(w);
            left -= w;
        }
    }
    return s;
}

// The engine's way, in doubles: every vector through every bone, then weighted.
static void reference(const uint8_t* v, bool skinned, const uint8_t* palette, double (&out)[14]) {
    for (double& o : out) o = 0;
    for (int b = 0; b < (skinned ? 4 : 1); ++b) {
        const double w = skinned ? v[60 + b] / 255.0 : 1.0;
        const uint8_t* m = palette + 64 * v[56 + b];
        for (int i = 0; i < 4; ++i)
            for (int c = 0; c < 3; ++c) {
                double sum = i == 0 ? f(m + 4 * (12 + c)) : 0.0;
                for (int r = 0; r < 3; ++r) sum += double(f(v + 12 * i + 4 * r)) * f(m + 4 * (4 * r + c));
                out[3 * i + c] += w * sum;
            }
    }
    out[12] = f(v + 48);
    out[13] = f(v + 52);
}

// The worst difference over all vertices: positions, basis vectors, uv.
static void compare(const Scene& s, int rigid, int skinned, const uint8_t* out, double (&worst)[3]) {
    for (double& w : worst) w = 0;
    for (int i = 0; i < rigid + skinned; ++i) {
        const bool sk = i >= rigid;
        double want[14];
        reference(sk ? &s.skinned[64 * (i - rigid)] : &s.rigid[60 * i], sk, s.palette.data(), want);
        for (int k = 0; k < 14; ++k) {
            double& w = worst[k < 3 ? 0 : k < 12 ? 1 : 2];
            const double d = std::fabs(f(out + 56 * i + 4 * k) - want[k]);
            if (!(d <= w)) w = d;
        }
    }
}

int main() {
    const int counts[][2] = {{0, 0}, {5, 0}, {0, 7}, {33, 500}};
    for (const auto& c : counts) {
        const Scene s = make(c[0], c[1]);
        const size_t size = 56u * (c[0] + c[1]);
        std::vector<uint8_t> out(size + 64, 0xCD);
        skin_kernel::run(s.rigid.data(), c[0], s.skinned.data(), c[1], s.palette.data(), out.data());
        double worst[3];
        compare(s, c[0], c[1], out.data(), worst);
        char what[80];
        const char* part[] = {"positions", "basis vectors", "uv"};
        const double limit[] = {2e-4, 2e-6, 0};
        for (int k = 0; k < 3; ++k) {
            snprintf(what, sizeof what, "%d rigid, %d skinned, %s", c[0], c[1], part[k]);
            check(what, worst[k], limit[k]);
        }
        int touched = 0;
        for (size_t i = size; i < out.size(); ++i) touched += out[i] != 0xCD;
        check("bytes written past the end", touched, 0);

        // Negative control: another bone in one vertex has to show.
        if (c[1] == 500) {
            Scene t = s;
            t.skinned[64 * 499 + 56] = static_cast<uint8_t>((t.skinned[64 * 499 + 56] + 1) % kBones);
            t.skinned[64 * 499 + 60] = 255;
            skin_kernel::run(t.rigid.data(), c[0], t.skinned.data(), c[1], t.palette.data(), out.data());
            compare(s, c[0], c[1], out.data(), worst);
            ++g_checks;
            if (worst[0] <= limit[0]) { ++g_fails; printf("  FAIL control: a wrong bone passed\n"); }
        }
    }
    printf("skin-kernel: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
