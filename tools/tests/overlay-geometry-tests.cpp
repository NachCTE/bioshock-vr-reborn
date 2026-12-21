// overlay-geometry-tests.cpp - host tests for src/core/ui/overlay_geometry.h, the F10 panel's
// shape: the flat quad and the curved cylinder the pointer intersects. Run
// `.\tools\host-test.ps1 overlay-geometry`.
//
// What has to hold for the cylinder (radius 1.3 m, the arc of a flat 2.6 m panel, a 1000x500 image):
//   - a ray from the centre straight down -Z lands on the image's centre pixel
//   - a ray at the arc's edge angle lands on the image's left/right edge
//   - a ray at the arc's top lands on the image's top edge
//   - a ray from off the centre (a hand) still lands where its far hit is
//   - a ray from outside that passes the cylinder, and a vertical ray, are misses (controls)
#include "core/ui/overlay_geometry.h"

#include <cmath>
#include <cstdio>

using namespace bvr::overlay;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.6f want %.6f\n", what, got, want);
    }
}
static void near(double got, double want, double tol, const char* what) {
    check(std::fabs(got - want) <= tol, what, got, want);
}

int main() {
    const float r = 1.3f;
    const CylinderGeometry c{r, cylinder_central_angle(2.6f, r), 2.0f};
    near(c.centralAngle, 2 * std::atan(1.0), 1e-6, "central angle of a 2r-wide panel is 90 deg");
    const uint32_t W = 1000, H = 500;
    const float o[3] = {0, 0, 0};
    float px = 0, py = 0;

    const float fwd[3] = {0, 0, -1};
    check(cylinder_pixel(o, fwd, c, W, H, &px, &py), "centre hit");
    near(px, 500, 1e-3, "centre px");
    near(py, 250, 1e-3, "centre py");

    const float half = c.centralAngle * .5f;
    const float right[3] = {std::sin(half), 0, -std::cos(half)};
    check(cylinder_pixel(o, right, c, W, H, &px, &py), "right edge hit");
    near(px, 1000, 1e-2, "right edge px");
    const float left[3] = {-std::sin(half), 0, -std::cos(half)};
    check(cylinder_pixel(o, left, c, W, H, &px, &py), "left edge hit");
    near(px, 0, 1e-2, "left edge px");

    const float height = r * c.centralAngle / c.aspectRatio;
    const float up[3] = {0, height * .5f, -r};
    check(cylinder_pixel(o, up, c, W, H, &px, &py), "top edge hit");
    near(px, 500, 1e-3, "top edge px");
    near(py, 0, 1e-2, "top edge py");

    // A hand low and to the right, aiming at the panel's centre point.
    const float hand[3] = {0.3f, -0.4f, -0.2f};
    const float toCentre[3] = {-0.3f, 0.4f, -1.1f};
    check(cylinder_pixel(hand, toCentre, c, W, H, &px, &py), "hand hit");
    near(px, 500, 1e-2, "hand px");
    near(py, 250, 1e-2, "hand py");

    // Controls: these MUST fail.
    const float outside[3] = {3, 0, 0}, away[3] = {1, 0, 0};
    check(!cylinder_pixel(outside, away, c, W, H, &px, &py), "ray outside going away misses");
    const float past[3] = {0, 0, -1};
    check(!cylinder_pixel(outside, past, c, W, H, &px, &py), "ray outside passing by misses");
    const float vertical[3] = {0, 1, 0};
    check(!cylinder_pixel(o, vertical, c, W, H, &px, &py), "vertical ray misses");
    check(!cylinder_pixel(o, fwd, CylinderGeometry{}, W, H, &px, &py), "empty cylinder misses");

    // The flat quad's contract stays as it was.
    check(quad_pixel(o, fwd, QuadGeometry{1, 2, 1}, W, H, &px, &py), "quad centre hit");
    near(px, 500, 1e-3, "quad centre px");

    printf("overlay-geometry: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
