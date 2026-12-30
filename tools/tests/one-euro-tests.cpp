// The controller pose filter (src/core/util/one_euro.h).
#include "core/util/one_euro.h"

#include <cmath>
#include <cstdio>

namespace {
int g_failed = 0;
void check(bool ok, const char* what, float got, float limit) {
    if (ok) return;
    ++g_failed;
    printf("FAIL %s: got %f, limit %f\n", what, got, limit);
}
constexpr float kDt = 1.0f / 90.0f;

// Peak output swing for a 10 Hz, +-2 mm tremor, after it settles.
float tremor_out(float intensity) {
    bvr::OneEuroVec3 f;
    const bvr::OneEuroTuning t{bvr::one_euro_cutoff(intensity), 30.0f};
    float peak = 0.0f;
    for (int i = 0; i < 270; ++i) {
        float p[3] = {0.002f * std::sin(6.2831853f * 10.0f * i * kDt), 0, 0};
        f.apply(p, kDt, t);
        if (i > 90 && std::fabs(p[0]) > peak) peak = std::fabs(p[0]);
    }
    return peak;
}

// How far behind a hand moving at 2 m/s the output ends up.
float fast_lag(float intensity) {
    bvr::OneEuroVec3 f;
    const bvr::OneEuroTuning t{bvr::one_euro_cutoff(intensity), 30.0f};
    float raw = 0.0f, out = 0.0f;
    for (int i = 0; i < 45; ++i) {
        float p[3] = {raw = 2.0f * i * kDt, 0, 0};
        f.apply(p, kDt, t);
        out = p[0];
    }
    return raw - out;
}
} // namespace

int main() {
    check(tremor_out(0.5f) < 0.001f, "tremor halved at 0.5", tremor_out(0.5f), 0.001f);
    check(tremor_out(1.0f) < tremor_out(0.0f), "more intensity, less tremor", tremor_out(1.0f), tremor_out(0.0f));
    check(tremor_out(0.0f) > 0.001f, "control: intensity 0 lets most tremor through", tremor_out(0.0f), 0.001f);
    check(fast_lag(0.5f) < 0.01f, "fast move lags under 1 cm", fast_lag(0.5f), 0.01f);

    // A rotation: the same quaternion with the other sign is no motion, and dt 0 repeats the output.
    bvr::OneEuroQuat q;
    const bvr::OneEuroTuning t{2.0f, 4.0f};
    float a[4] = {0, 0, 0, 1};
    q.apply(a, kDt, t);
    float b[4] = {0, 0, 0, -1};
    q.apply(b, kDt, t);
    check(std::fabs(b[3] - 1.0f) < 1e-5f, "sign flip is no motion", b[3], 1.0f);
    float c[4] = {0, std::sin(0.5f), 0, std::cos(0.5f)}; // 1 rad about y
    q.apply(c, 0.0f, t);
    check(std::fabs(c[1]) < 1e-5f, "dt 0 repeats", c[1], 0.0f);
    float d[4];
    for (int i = 0; i < 180; ++i) {
        d[0] = 0; d[1] = std::sin(0.5f); d[2] = 0; d[3] = std::cos(0.5f);
        q.apply(d, kDt, t);
    }
    check(std::fabs(d[1] - std::sin(0.5f)) < 1e-3f, "rotation settles", d[1], std::sin(0.5f));

    if (g_failed) return 1;
    printf("one-euro: ok\n");
    return 0;
}
