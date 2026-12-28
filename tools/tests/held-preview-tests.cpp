// The F10 picture of the hands and the held gun: its camera stands by the hand, whatever the hand does.
#include "game/bioshock1r/held_preview_math.h"
#include <cmath>
#include <cstdio>
using namespace bvr::b1r;
using arm_ik::Vec;
using held_preview::Subject;
static int checks = 0, failed = 0;
static void check(bool ok, const char* what, float got, float want) {
    ++checks;
    if (!ok) {
        ++failed;
        printf("FAIL %s: %.5f, expected %.5f\n", what, got, want);
    }
}
struct Px { float x, y, z, w; };
// Where a point given in the hand's grip frame lands in the picture.
static Px at(const float rows[4][4], const mirror::Aff& grip, Vec inGrip) {
    const Vec p = mirror::apply(grip, inGrip);
    float c[4];
    for (int i = 0; i < 4; ++i) c[i] = rows[i][0] * p.x + rows[i][1] * p.y + rows[i][2] * p.z + rows[i][3];
    return {c[0] / c[3], c[1] / c[3], c[2] / c[3], c[3]};
}
static mirror::Aff pose(float ax, float ay, float az, float tx, float ty, float tz, float scale) {
    mirror::Aff out;
    const float a[3] = {ax, ay, az};
    for (int k = 0; k < 3; ++k) {
        mirror::Aff q;
        const int i = (k + 1) % 3, j = (k + 2) % 3;
        q.R[i * 3 + i] = q.R[j * 3 + j] = std::cos(a[k]);
        q.R[i * 3 + j] = -std::sin(a[k]);
        q.R[j * 3 + i] = std::sin(a[k]);
        out = mirror::mul(q, out);
    }
    for (float& r : out.R) r *= scale;
    out.t[0] = tx, out.t[1] = ty, out.t[2] = tz;
    return out;
}
int main() {
    const held_preview::View view;
    const mirror::Aff still, moved = pose(0.7f, -1.2f, 2.1f, 40, -15, 8, 1), big = pose(0.7f, -1.2f, 2.1f, 40, -15, 8, 1.5f);
    float a[4][4], b[4][4];

    const wchar_t* guns[] = {L"Pistol", L"ChemicalThrower", L"Crossbow", L"GrenadeLauncher", L"MachineGun", L"Shotgun"};
    for (const wchar_t* g : guns) {
        const Subject s = held_preview::gun_subject(g);
        check(held_preview::picture_rows(moved, s, view, a), "a frame for the gun", 0, 1);
        const Px c = at(a, moved, s.centre);
        check(std::fabs(c.x) < 1e-3f && std::fabs(c.y) < 1e-3f, "the gun's middle is the picture's", c.x, 0);
        const gun_geometry::Bounds* box = gun_geometry::find_bounds(g);
        const Vec half = (box->hi - box->lo) * 0.5f;
        for (int i = 0; i < 8; ++i) {
            const Px p = at(a, moved, s.centre + Vec{i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z});
            check(std::fabs(p.x) <= 1 && std::fabs(p.y) <= 1 && p.z > 0 && p.z < 1, "the whole gun is in the picture", p.x, 1);
        }
    }

    // Moving the hand does not move the picture; a bigger hand is a bigger picture.
    const Subject hand = held_preview::kHand;
    held_preview::picture_rows(still, hand, view, a);
    held_preview::picture_rows(moved, hand, view, b);
    const Vec finger{6, 3, 2};
    const Px p0 = at(a, still, finger), p1 = at(b, moved, finger);
    check(std::fabs(p0.x - p1.x) < 1e-3f && std::fabs(p0.y - p1.y) < 1e-3f, "the picture stands still", p1.x, p0.x);
    // Negative control: the first camera without the hand's move does lose it.
    const Px lost = at(a, moved, finger);
    check(std::fabs(lost.x - p0.x) > 0.1f || std::fabs(lost.y - p0.y) > 0.1f, "control: a camera left behind", lost.x, p0.x);
    held_preview::picture_rows(big, hand, view, b);
    const Px o0 = at(b, big, Vec{0, 0, 0}), f1 = at(b, big, finger), o1 = at(a, still, Vec{0, 0, 0});
    check(std::hypot(f1.x - o0.x, f1.y - o0.y) > 1.3f * std::hypot(p0.x - o1.x, p0.y - o1.y), "a bigger hand looks bigger", f1.x, p0.x);

    // The left hand's grip is the right's reflected: the same view, mirrored.
    mirror::Aff flip;
    flip.R[4] = -1;
    const mirror::Aff left = mirror::mul(flip, moved);
    held_preview::picture_rows(left, hand, view, b);
    const Px l = at(b, left, finger);
    check(std::fabs(l.x + p0.x) < 1e-3f && std::fabs(l.y - p0.y) < 1e-3f, "the left hand is the mirror image", l.x, -p0.x);

    // The Y side is seen from the Y side: a point nearer the camera is nearer in depth, and up is up.
    held_preview::picture_rows(still, hand, {90, 0}, a);
    const Vec c = hand.centre;
    check(at(a, still, c + Vec{0, 5, 0}).w < at(a, still, c).w, "the camera is on the Y side", 0, 0);
    check(at(a, still, c + Vec{0, 0, 5}).y > 0.1f, "up is up", at(a, still, c + Vec{0, 0, 5}).y, 0.1f);

    mirror::Aff flat;
    flat.R[0] = 0;
    check(!held_preview::picture_rows(flat, hand, view, a), "no picture of a flattened hand", 1, 0);
    check(held_preview::gun_subject(L"Wrench").radius == held_preview::kSmallGun.radius, "a gun with no box", 0, 0);
    printf("held-preview: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
