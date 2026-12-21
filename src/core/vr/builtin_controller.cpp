#include "core/vr/builtin_controller.h"

#include <cmath>
#include <utility>
#include <vector>

namespace bvr::vr::builtin_controller {
namespace {

struct V3 {
    float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 norm(V3 a) {
    const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return l > 0 ? a * (1.0f / l) : a;
}

// Where a part is built: `y` its axis, local z as close to `zHint` as y allows.
struct Frame {
    V3 at, x, y, z;
};
Frame frame(V3 at, V3 y, V3 zHint) {
    y = norm(y);
    const V3 x = norm(cross(y, zHint));
    return {at, x, y, cross(x, y)};
}

struct Ring {
    float y, s; // along the axis; the radii's scale (0 closes the end)
};

constexpr int kSegments = 28;

// A solid of revolution with an elliptical section (rx along the frame's x, rz along its z), into `node`.
// `side` -1 mirrors it in x (the left controller).
void lathe(glb::Model& m, int node, const Frame& f, float rx, float rz, std::vector<Ring> rings, const float color[3],
           float side) {
    glb::Primitive p;
    p.node = node;
    p.firstIndex = static_cast<uint32_t>(m.indices.size());
    for (int k = 0; k < 3; ++k) p.color[k] = color[k];
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    const float avg = (rx + rz) * 0.5f;
    auto put = [&](V3 local, V3 n) {
        V3 w = f.at + f.x * local.x + f.y * local.y + f.z * local.z;
        V3 wn = norm(f.x * n.x + f.y * n.y + f.z * n.z);
        glb::Vertex v{{w.x * side, w.y, w.z}, {wn.x * side, wn.y, wn.z}, {0, 0}};
        m.vertices.push_back(v);
    };
    const size_t n = rings.size();
    for (size_t r = 0; r < n; ++r) {
        const Ring& a = rings[r > 0 ? r - 1 : r];
        const Ring& b = rings[r + 1 < n ? r + 1 : r];
        const float slope = b.y != a.y ? (b.s - a.s) * avg / (b.y - a.y) : 0.0f; // the radius' change along the axis
        for (int i = 0; i < kSegments; ++i) {
            const float t = 6.2831853f * static_cast<float>(i) / kSegments, c = std::cos(t), s = std::sin(t);
            put({c * rx * rings[r].s, rings[r].y, s * rz * rings[r].s}, norm({c / rx * avg, -slope, s / rz * avg}));
        }
    }
    for (size_t r = 0; r + 1 < n; ++r)
        for (uint32_t i = 0; i < kSegments; ++i) {
            const uint32_t j = (i + 1) % kSegments, a = base + static_cast<uint32_t>(r) * kSegments;
            const uint32_t q[6] = {a + i, a + kSegments + i, a + j, a + j, a + kSegments + i, a + kSegments + j};
            m.indices.insert(m.indices.end(), q, q + 6);
        }
    // An open end is closed flat.
    for (int end = 0; end < 2; ++end) {
        const size_t r = end ? n - 1 : 0;
        if (rings[r].s <= 0.0f) continue;
        const uint32_t centre = static_cast<uint32_t>(m.vertices.size());
        put({0, rings[r].y, 0}, {0, end ? 1.0f : -1.0f, 0});
        const uint32_t a = base + static_cast<uint32_t>(r) * kSegments;
        for (uint32_t i = 0; i < kSegments; ++i) {
            const uint32_t q[3] = {centre, a + i, a + (i + 1) % kSegments};
            m.indices.insert(m.indices.end(), q, q + 3);
        }
    }
    p.indexCount = static_cast<uint32_t>(m.indices.size()) - p.firstIndex;
    m.primitives.push_back(p);
}

int add_node(glb::Model& m, const char* name) {
    glb::Node n;
    n.name = name;
    const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (int i = 0; i < 16; ++i) n.local[i] = one[i];
    m.nodes.push_back(n);
    return static_cast<int>(m.nodes.size()) - 1;
}

// Linear colours: dark plastic, the buttons a little lighter.
constexpr float kShell[3] = {0.012f, 0.012f, 0.014f};
constexpr float kButton[3] = {0.07f, 0.07f, 0.075f};
constexpr float kStick[3] = {0.030f, 0.030f, 0.033f};
constexpr float kShaft[3] = {0.015f, 0.015f, 0.016f};
constexpr float kTrigger[3] = {0.022f, 0.022f, 0.025f};
constexpr float kRest[3] = {0.035f, 0.035f, 0.038f};

} // namespace

glb::Model make(int hand) {
    glb::Model m;
    const float side = hand ? 1.0f : -1.0f;
    // Built as the right controller; lathe() mirrors the left one. The handle runs down and back from the fist.
    // On a Touch controller the grip pose runs along the handle: its axis lies along -Z, a little up (2026-12-21, headset report:
    // the old 60 degree lean drew the handle pointing up when the controller pointed forward).
    const V3 down = norm({0, -0.17f, 0.98f}), top = down * -0.035f;
    const V3 up = norm({0, 0.98f, 0.17f}), back = norm(cross({1, 0, 0}, up)), front = back * -1.0f;
    const V3 head = {0, 0.028f, -0.040f};

    const int body = add_node(m, "body");
    lathe(m, body, frame(top, down, {0, 1, 0}), 0.0165f, 0.021f,
          {{0, 0.7f}, {0.008f, 0.95f}, {0.02f, 1.0f}, {0.07f, 0.95f}, {0.095f, 0.85f}, {0.105f, 0.55f}, {0.108f, 0}}, kShell, side);
    lathe(m, body, frame(head - up * 0.011f, up, back), 0.034f, 0.031f,
          {{0, 0.85f}, {0.004f, 1.0f}, {0.016f, 1.0f}, {0.0215f, 0.93f}, {0.023f, 0}}, kShell, side);

    // The face: u to the right (the outside of the right hand), fr towards the front.
    const V3 face = head + up * 0.0115f;
    auto on_face = [&](float u, float fr) { return face + V3{u, 0, 0} + front * fr; };

    const int stick = add_node(m, "thumbstick");
    lathe(m, stick, frame(on_face(-0.011f, 0.006f), up, back), 0.0035f, 0.0035f, {{-0.001f, 1}, {0.007f, 1}}, kShaft, side);
    lathe(m, stick, frame(on_face(-0.011f, 0.006f), up, back), 0.009f, 0.009f,
          {{0.007f, 0.85f}, {0.0085f, 1.0f}, {0.0105f, 0.85f}, {0.0115f, 0}}, kStick, side);

    auto button = [&](const char* name, float u, float fr, float r, float h, const float* color) {
        lathe(m, add_node(m, name), frame(on_face(u, fr), up, back), r, r, {{-0.001f, 1}, {h * 0.7f, 1}, {h, 0.8f}, {h, 0}}, color,
              side);
    };
    button(hand ? "button_a" : "button_x", 0.012f, -0.003f, 0.0055f, 0.0028f, kButton);
    button(hand ? "button_b" : "button_y", 0.006f, 0.012f, 0.0055f, 0.0028f, kButton);
    button(hand ? "system" : "menu", -0.004f, -0.017f, 0.0035f, 0.0015f, kButton);
    lathe(m, add_node(m, "thumbrest"), frame(on_face(0.016f, -0.015f), up, back), 0.006f, 0.0045f,
          {{-0.0005f, 1}, {0.0008f, 1}, {0.0009f, 0}}, kRest, side);

    // The trigger under the front of the head, curving down; the grip button on the handle's inner side.
    lathe(m, add_node(m, "trigger"), frame(head + front * 0.022f - up * 0.014f, up * -1.0f + back * 0.3f, front), 0.0075f, 0.010f,
          {{0, 0.6f}, {0.004f, 1.0f}, {0.018f, 0.9f}, {0.024f, 0.5f}, {0.025f, 0}}, kTrigger, side);
    lathe(m, add_node(m, "grip"), frame(top + down * 0.04f + V3{-0.0145f, 0, 0}, {-1, 0, 0}, down), 0.007f, 0.017f,
          {{0, 1.0f}, {0.0045f, 0.95f}, {0.0055f, 0}}, kTrigger, side);
    return m;
}

} // namespace bvr::vr::builtin_controller
