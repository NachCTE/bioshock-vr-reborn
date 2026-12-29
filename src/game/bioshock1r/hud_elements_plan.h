#pragma once
// BS1 HUD elements: the PURE layout planner (no D3D calls, no engine, no
// globals), shared by the DLL and tools/tests. Given the element table's
// anchors, rectangles and placements, the HUD capture's size, the head and the
// grips, it writes the plan core/vr runs on the HUD swapchain image
// (HudElementPlan): which rectangles move into the strip below the capture,
// which places are cleared, what is put back or carved out where two pieces'
// rectangles overlap, and one quad per piece.
//
// OVERLAPS have one owner: the row with the lower `priority` number (the
// crosshair before the prompt before the subtitles ...). The owner's pixels
// go wherever the owner goes; the other row's copy has them carved out, and if
// the owner stays on the panel they are put back there. That is how Health
// keeps both hypo gauges (one bitmap in the game, HUD_HealthEve_Cover, whose
// rims interlock - no straight cut separates them) while EVE is the blue bar.
//
// Cost by construction: loops over at most kElementCount rows per present, no
// allocation, no search. With nothing moved or hidden the planner returns
// false and core takes the old single quad, unchanged.

#include "core/util/xr_math.h"
#include "core/vr/openxr_runtime.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bvr::b1r::hudel {

enum Anchor { kWindow = 0, kOff, kWorld, kHandL, kHandR, kThing, kAnchorCount };
constexpr int kMaxRows = 24;
constexpr int kMaxParts = 72;
constexpr int kMaxTrims = 24;

struct ElementCfg {
    int anchor = kWindow;
    float rect[4] = {};   // x0,y0,x1,y1, normalised to the capture, y down
    // A piece that is not a rectangle: the rectangles it is made of, as
    // columns sorted by x (a column may hold several runs, sorted by y, sharing
    // its exact x span), inside `rect`. Zero = the whole rect. The EVE piece is
    // its bar plus its hypo gauge traced at one-pixel columns, which interlocks
    // with the first-aid gauge in one bitmap.
    int nParts = 0;
    float parts[kMaxParts][4] = {};
    // Trimmed off when the piece moves: cut from its copy, and (inside its box)
    // cleared from the panel with the rest, so they show nowhere. Health trims
    // the two bits of its gauge that hang below the ring, to sit flush.
    int nTrims = 0;
    float trims[kMaxTrims][4] = {};
    // POSED: placed by the caller, not by its anchor - the wheel's ring and name at the
    // hand dial. XR LOCAL centre and orientation (+Z toward the viewer), and metres per
    // capture pixel across and down (they differ when the capture's pixels are not square).
    bool posed = false;
    float posePos[3] = {};
    float poseQuat[4] = {0, 0, 0, 1};
    float poseMPerPx = 0.0f;
    float poseMPerPxY = 0.0f;
    // SteamVR can show a quad's new rectangle and place before its new picture (seen in the headset): a piece that comes and goes
    // then shows, for a frame, what was there before it. A held piece keeps its place in the strip, empty while it is on the
    // panel, and two places in the list: first, for when it is `behind` the panel, and after what is on the panel.
    bool held = false;
    bool behind = false;
    float offX = 0.0f;    // metres: right on the panel/world plane or across the hand panel
    float offY = 0.0f;    // metres: up
    float scale = 1.0f;
    int priority = 0;     // lower owns an overlap
    bool active = true;   // false = the row does not exist this frame (game state)
    // What the piece draws, exactly, when that is known: what is copied and cleared. `rect` then only lays it out (a group's
    // size, so a panel on a hand keeps its scale). All zero = `rect`, and in a group a margin around it.
    float cut[4] = {};
    float room[4] = {};      // `cut` at its longest: what a group's place in the strip is sized by, as a live name changes `cut`
    float lift = 0.0f;       // the game draws it this much higher now (of the height); `rect` and `cut` are its resting place
    bool liftForRoom = false; // the lift is the mod's own, to clear pixels for another piece: a group shows it where it rests
    bool text = false;       // shown now and stays on the panel, `cut` exact: a piece it runs into stays with it
    bool overGroups = false; // owns its overlaps by priority even with a hand or edge group (#203)
};
struct HandCfg {
    float widthM = 0.22f; // Dishonored's tuned wrist panel
    int face = 0;         // 0 billboard (faces the head, never rolls), 1 watch on the back of the wrist,
                          // 2 watch on the inside of the wrist
    // The player's placement per hand (0 left, 1 right), in the panel's own frame: metres along
    // its right, up and out, then degrees of pitch (about its right), yaw (up) and roll (out).
    float off[2][3] = {};
    float rotDeg[2][3] = {};
    bool followHand = false; // watch only: true = the grip's own axes; false = the forearm (wrist flex ignored)
};
constexpr float kBillboardLiftM = 0.06f; // the billboard's base: above the grip
constexpr float kWatchOutM = 0.05f;      // the watch's base: out from the grip to the skin ...
constexpr float kWatchBackM = 0.07f;     // ... and up the forearm
struct WorldPark {
    bool valid = false;
    float pos[3] = {};            // the window's centre, XR LOCAL
    float quat[4] = {0, 0, 0, 1}; // yaw only: the window faces where the head faced
};
struct PlanStats {
    int moved = 0, hidden = 0, dropped = 0; // dropped = no quad or op left, or hand untracked
    int carved = 0, restored = 0;
};

// The rotation whose +X, +Y, +Z are r, u, f (orthonormal, right-handed).
inline void basis_quat(const float r[3], const float u[3], const float f[3], float q[4]) {
    const float m00 = r[0], m01 = u[0], m02 = f[0], m10 = r[1], m11 = u[1], m12 = f[1],
                m20 = r[2], m21 = u[2], m22 = f[2];
    const float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        float s = std::sqrt(tr + 1.0f) * 2.0f;
        q[3] = 0.25f * s; q[0] = (m21 - m12) / s; q[1] = (m02 - m20) / s; q[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q[3] = (m21 - m12) / s; q[0] = 0.25f * s; q[1] = (m01 + m10) / s; q[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q[3] = (m02 - m20) / s; q[0] = (m01 + m10) / s; q[1] = 0.25f * s; q[2] = (m12 + m21) / s;
    } else {
        float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q[3] = (m10 - m01) / s; q[0] = (m02 + m20) / s; q[1] = (m12 + m21) / s; q[2] = 0.25f * s;
    }
}

// +Z of the result points along f (unit), zero roll - what a quad layer needs
// to face the eyes. Same construction as core's quat_facing.
inline void facing_quat(const float f[3], float q[4]) {
    float up[3] = {0.0f, 1.0f, 0.0f};
    if (std::fabs(f[1]) > 0.999f) { up[0] = 1.0f; up[1] = 0.0f; }
    float r[3] = {up[1] * f[2] - up[2] * f[1], up[2] * f[0] - up[0] * f[2], up[0] * f[1] - up[1] * f[0]};
    float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (rl < 1e-6f) rl = 1.0f;
    r[0] /= rl; r[1] /= rl; r[2] /= rl;
    const float u[3] = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
    basis_quat(r, u, f, q);
}

// The forearm's direction from the wrist toward the elbow, XR LOCAL: a two-bone arm from a
// shoulder set off the head (bones.cpp's measured offset: 11.8 cm back, 25 cm down, 15 cm out)
// to the grip, the elbow bent down, out and a little back (bones.cpp's pole). Not the drawn
// arm's own solve, which lives in the game's space on the game thread; close enough that a
// watch stops following the wrist's bend.
inline void forearm_axis(const vr::HudElementFrame& f, int h, float a[3]) {
    const float fwd0[3] = {0.0f, 0.0f, -1.0f};
    float fwd[3];
    xrmath::quat_rotate(f.headQ[0], f.headQ[1], f.headQ[2], f.headQ[3], fwd0, fwd);
    fwd[1] = 0.0f;
    float l = std::sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
    if (l < 1e-4f) { fwd[0] = 0.0f; fwd[2] = -1.0f; l = 1.0f; }
    fwd[0] /= l; fwd[2] /= l;
    const float side = h == 0 ? -1.0f : 1.0f;
    const float right[3] = {-fwd[2], 0.0f, fwd[0]};
    float sh[3], p[3], d[3];
    for (int k = 0; k < 3; ++k) {
        sh[k] = f.head[k] + right[k] * side * 0.15f - fwd[k] * 0.118f;
        p[k] = right[k] * side * 0.5f - fwd[k] * 0.3f;
        d[k] = f.hand[h][k] - sh[k];
    }
    sh[1] -= 0.25f;
    d[1] -= -0.25f;
    p[1] -= 1.0f;
    constexpr float kUpper = 0.29f, kFore = 0.27f;
    float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dl < 1e-3f) { for (int k = 0; k < 3; ++k) a[k] = -fwd[k]; return; }
    for (float& v : d) v /= dl;
    if (dl > kUpper + kFore - 1e-3f) dl = kUpper + kFore - 1e-3f;
    const float along = (kUpper * kUpper - kFore * kFore + dl * dl) / (2.0f * dl);
    const float out = std::sqrt(kUpper * kUpper - along * along > 0.0f ? kUpper * kUpper - along * along : 0.0f);
    const float pd = p[0] * d[0] + p[1] * d[1] + p[2] * d[2];
    for (int k = 0; k < 3; ++k) p[k] -= d[k] * pd;
    float pl = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (pl < 1e-4f) pl = 1.0f;
    float el[3];
    for (int k = 0; k < 3; ++k) el[k] = sh[k] + d[k] * along + p[k] / pl * out - f.hand[h][k];
    l = std::sqrt(el[0] * el[0] + el[1] * el[1] + el[2] * el[2]);
    for (int k = 0; k < 3; ++k) a[k] = l > 1e-4f ? el[k] / l : -d[k];
}

// The element's pixel rectangle in the capture; false = unset or degenerate.
inline bool pixel_rect(const ElementCfg& e, uint32_t w, uint32_t h, uint32_t out[4], uint32_t minPx = 2) {
    float r[4] = {e.rect[0], e.rect[1], e.rect[2], e.rect[3]};
    for (float& v : r) v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    out[0] = static_cast<uint32_t>(r[0] * w + 0.5f);
    out[1] = static_cast<uint32_t>(r[1] * h + 0.5f);
    out[2] = static_cast<uint32_t>(r[2] * w + 0.5f);
    out[3] = static_cast<uint32_t>(r[3] * h + 0.5f);
    return out[2] >= out[0] + minPx && out[3] >= out[1] + minPx;
}

inline bool intersect(const uint32_t a[4], const uint32_t b[4], uint32_t out[4]) {
    out[0] = a[0] > b[0] ? a[0] : b[0];
    out[1] = a[1] > b[1] ? a[1] : b[1];
    out[2] = a[2] < b[2] ? a[2] : b[2];
    out[3] = a[3] < b[3] ? a[3] : b[3];
    return out[2] > out[0] && out[3] > out[1];
}

// A row owns its overlap with another when its priority number is lower
// (ties: the earlier row).
inline bool owns(const ElementCfg* els, int a, int b) {
    return els[a].priority < els[b].priority || (els[a].priority == els[b].priority && a < b);
}

// Moved = it gets its own quad. On the panel with a placement of its own
// counts, since it no longer sits where the game drew it.
inline bool is_moved(const ElementCfg& e) {
    if (e.posed) return e.poseMPerPx > 0.0f;
    if (e.anchor == kWorld || e.anchor == kHandL || e.anchor == kHandR) return true;
    return e.anchor == kWindow && (e.offX != 0.0f || e.offY != 0.0f || e.scale != 1.0f);
}

// The HUD spread: a piece left on the panel where the game draws it, near the
// panel's left or right edge, joins that side's group. Each group is one quad,
// laid out as on the panel, pushed out by the spread and turned to face the eye.
// -1 left, +1 right, 0 neither. The prompt (centre 0.70) stays by the crosshair.
inline int edge_side(const ElementCfg& e) {
    if (e.posed || e.text || e.anchor != kWindow || is_moved(e)) return 0;
    const float cx = (e.rect[0] + e.rect[2]) * 0.5f;
    return cx < 0.30f ? -1 : cx > 0.75f ? 1 : 0;
}

// Park a world window where the head is looking now (yaw only).
inline void park_world(const vr::HudElementFrame& f, WorldPark* park) {
    const float fwd0[3] = {0.0f, 0.0f, -1.0f};
    float fwd[3];
    xrmath::quat_rotate(f.headQ[0], f.headQ[1], f.headQ[2], f.headQ[3], fwd0, fwd);
    fwd[1] = 0.0f;
    float l = std::sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
    if (l < 1e-4f) { fwd[0] = 0.0f; fwd[2] = -1.0f; l = 1.0f; }
    fwd[0] /= l; fwd[2] /= l;
    park->pos[0] = f.head[0] + fwd[0] * f.winDist;
    park->pos[1] = f.head[1] + f.winUp;
    park->pos[2] = f.head[2] + fwd[2] * f.winDist;
    const float back[3] = {-fwd[0], 0.0f, -fwd[2]}; // the quad's +Z faces the viewer
    facing_quat(back, park->quat);
    park->valid = true;
}

// Pose a piece at the hand dial, keeping where the game draws it relative to a
// reference rectangle (the wheel's ring): the ring's centre lands on `centre`, the
// ring is `widthM` wide, and the piece sits at its own offset from the ring on the
// dial's plane (so the item name stays above the ring). Rectangles normalised.
// `pxAspect` is how much taller than wide one capture pixel is in the art: the HUD is
// stretched onto a capture of another shape, and at the hand the wheel is drawn as the
// art was made (round), so heights are divided by it. 1 = square pixels.
inline void dial_pose(const float ring[4], const float piece[4], uint32_t texW, uint32_t texH,
                      const float centre[3], const float q[4], float widthM, float pxAspect,
                      ElementCfg* e) {
    const float ringPx = (ring[2] - ring[0]) * static_cast<float>(texW);
    if (ringPx < 1.0f || widthM <= 0.0f || !(pxAspect > 0.1f)) { e->posed = false; return; }
    const float m = widthM / ringPx;
    const float my = m / pxAspect;
    const float dx = ((piece[0] + piece[2]) - (ring[0] + ring[2])) * 0.5f * static_cast<float>(texW) * m;
    const float dy = -((piece[1] + piece[3]) - (ring[1] + ring[3])) * 0.5f * static_cast<float>(texH) * my;
    const float r0[3] = {1, 0, 0}, u0[3] = {0, 1, 0};
    float right[3], up[3];
    xrmath::quat_rotate(q[0], q[1], q[2], q[3], r0, right);
    xrmath::quat_rotate(q[0], q[1], q[2], q[3], u0, up);
    for (int k = 0; k < 3; ++k) e->posePos[k] = centre[k] + right[k] * dx + up[k] * dy;
    for (int k = 0; k < 4; ++k) e->poseQuat[k] = q[k];
    e->poseMPerPx = m;
    e->poseMPerPxY = my;
    e->posed = true;
}

// The prompt beside the thing it names: the piece's `at` (normalised, left of its text) on the thing's edge, facing the
// head and as large to the eye as on the panel. False = no pose: it stays on the panel.
constexpr float kPromptAt[2] = {0.512f, 0.380f}; // the text starts at x 0.530; the name and the first button are 0.342..0.415
constexpr float kThingNearM = 0.35f; // nearer than this the eyes would cross to read it
inline bool thing_pose(const float at01[2], const float piece[4], const vr::HudElementFrame& f,
                       const float thing[3], float scale, ElementCfg* e) {
    if (!f.headValid || !f.texW || !f.texH || !(f.winDist > 0.0f) || !(f.winHeight > 0.0f)) return false;
    float z[3], right[3], up[3], at[3];
    float d = 0.0f;
    for (int k = 0; k < 3; ++k) { z[k] = f.head[k] - thing[k]; d += z[k] * z[k]; }
    d = std::sqrt(d);
    if (!(d > 0.01f)) return false;
    for (int k = 0; k < 3; ++k) z[k] /= d;
    if (d < kThingNearM) d = kThingNearM;
    for (int k = 0; k < 3; ++k) at[k] = f.head[k] - z[k] * d;
    // Upright to the head, as on the panel: level in the room would look tilted on a thing the eyes went to.
    const float r0[3] = {1, 0, 0};
    xrmath::quat_rotate(f.headQ[0], f.headQ[1], f.headQ[2], f.headQ[3], r0, right);
    const float along = right[0] * z[0] + right[1] * z[1] + right[2] * z[2];
    for (int k = 0; k < 3; ++k) right[k] -= z[k] * along;
    const float len = std::sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (!(len > 0.001f)) return false;
    for (int k = 0; k < 3; ++k) right[k] /= len;
    up[0] = z[1] * right[2] - z[2] * right[1];
    up[1] = z[2] * right[0] - z[0] * right[2];
    up[2] = z[0] * right[1] - z[1] * right[0];
    float q[4];
    basis_quat(right, up, z, q);
    const float pxAspect = (f.winWidth / static_cast<float>(f.texW)) / (f.winHeight / static_cast<float>(f.texH));
    const float ring[4] = {at01[0] - 0.05f, at01[1], at01[0] + 0.05f, at01[1]};
    dial_pose(ring, piece, f.texW, f.texH, at, q, 0.1f * f.winWidth * d / f.winDist * scale, pxAspect, e);
    return e->posed;
}

// SteamVR tests quads for depth, also where they are empty: one behind a quad drawn earlier is hidden, and two in one place
// flicker. So the prompt must lie wholly before or behind the panel: one that would cut through it comes nearer along the
// same lines of sight, which keeps its size to the eye. `behind` is where it was last, so it does not go back and forth.
inline void clear_of_panel(const float piece[4], const vr::HudElementFrame& f, ElementCfg* e, bool* behind) {
    const float axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
    float right[3], up[3], fwd[3], c = 0.0f, r = 0.0f, u = 0.0f;
    xrmath::quat_rotate(e->poseQuat[0], e->poseQuat[1], e->poseQuat[2], e->poseQuat[3], axis[0], right);
    xrmath::quat_rotate(e->poseQuat[0], e->poseQuat[1], e->poseQuat[2], e->poseQuat[3], axis[1], up);
    xrmath::quat_rotate(f.headQ[0], f.headQ[1], f.headQ[2], f.headQ[3], axis[2], fwd);
    for (int k = 0; k < 3; ++k) {
        c += fwd[k] * (e->posePos[k] - f.head[k]);
        r += fwd[k] * right[k];
        u += fwd[k] * up[k];
    }
    const float half = std::fabs(r) * (piece[2] - piece[0]) * 0.5f * f.texW * e->poseMPerPx +
                       std::fabs(u) * (piece[3] - piece[1]) * 0.5f * f.texH * e->poseMPerPxY;
    *behind = e->behind = c - half > f.winDist + (*behind ? 0.01f : 0.08f);
    const float most = f.winDist - 0.01f;
    if (*behind || c + half <= most) return;
    const float s = most / (c + half);
    for (int k = 0; k < 3; ++k) e->posePos[k] = f.head[k] + (e->posePos[k] - f.head[k]) * s;
    e->poseMPerPx *= s;
    e->poseMPerPxY *= s;
}

// A riding screen (pause menu, map, a machine) shown in the world: the whole
// capture as one quad, parked where the head looked when it opened.
inline bool build_screen_plan(WorldPark* park, const vr::HudElementFrame& f, vr::HudElementPlan* out) {
    *out = vr::HudElementPlan{};
    if (!f.texW || !f.texH) return false;
    if (!park->valid) {
        if (!f.headValid) return false;
        park_world(f, park);
    }
    vr::HudElementQuad& q = out->quad[out->quads++];
    q.rect[0] = 0; q.rect[1] = 0; q.rect[2] = f.texW; q.rect[3] = f.texH;
    q.local = true;
    for (int k = 0; k < 3; ++k) q.pos[k] = park->pos[k];
    for (int k = 0; k < 4; ++k) q.quat[k] = park->quat[k];
    q.widthM = f.winWidth;
    q.heightM = f.winHeight;
    return true;
}

// Writes the plan. False = nothing is moved or hidden: take the single quad.
// spreadM / spreadYM > 0 move the edge groups (edge_side, split at the panel's middle row into
// four corners) that far out across / up and down, each turned to the eye.
inline bool build_plan(const ElementCfg* els, int count, const HandCfg& hand, WorldPark* park,
                       const vr::HudElementFrame& f, int maxQuads, vr::HudElementPlan* out,
                       PlanStats* stats, float spreadM = 0.0f, float spreadYM = 0.0f) {
    *out = vr::HudElementPlan{};
    *stats = PlanStats{};
    const uint32_t W = f.texW, H = f.texH;
    if (!W || !H || maxQuads < 1 || count > kMaxRows) return false;
    constexpr int kOps = vr::kMaxHudElementOps;

    // Each row: its bounding box (what is copied and what the quad shows) and
    // its region (the rectangles it owns: the box itself, or its columns).
    uint32_t px[kMaxRows][4];
    uint32_t reg[kMaxRows][kMaxParts][4];
    int nReg[kMaxRows];
    bool valid[kMaxRows], moved[kMaxRows], gone[kMaxRows]; // gone = moved or hidden
    uint32_t dst[kMaxRows][2];                              // strip position of a moved piece
    for (int i = 0; i < count; ++i) {
        moved[i] = gone[i] = false;
        nReg[i] = 0;
        if (els[i].cut[2] > els[i].cut[0]) {
            ElementCfg drawn;
            for (int k = 0; k < 4; ++k) drawn.rect[k] = els[i].cut[k] - (k % 2 ? els[i].lift : 0.0f);
            valid[i] = els[i].active && pixel_rect(drawn, W, H, px[i]);
        } else {
            valid[i] = els[i].active && pixel_rect(els[i], W, H, px[i]);
        }
        if (!valid[i]) continue;
        const int parts = els[i].nParts < kMaxParts ? els[i].nParts : kMaxParts;
        if (parts <= 0) {
            for (int k = 0; k < 4; ++k) reg[i][0][k] = px[i][k];
            nReg[i] = 1;
            continue;
        }
        for (int j = 0; j < parts; ++j) {
            ElementCfg part;
            for (int k = 0; k < 4; ++k) part.rect[k] = els[i].parts[j][k];
            uint32_t r[4];
            if (pixel_rect(part, W, H, r, 1) && intersect(r, px[i], reg[i][nReg[i]])) ++nReg[i];
        }
        valid[i] = nReg[i] > 0;
    }
    // The groups: side[i] is 0, or 1 + the group (0 top left, 1 bottom left, 2 top right,
    // 3 bottom right - the spread; 4 left hand, 5 right hand). A group is one quad laid out as
    // on the panel, so pieces that interlock (health and EVE) travel whole.
    constexpr int kGroups = 6;
    int side[kMaxRows];
    uint32_t rest[kMaxRows] = {}; // rows a piece off the panel goes back down: the game's lift is for the panel
    uint32_t gbox[kGroups][4], gdst[kGroups][2] = {};
    // An edge group's place in the strip: room for every row set to it, shown now or not, at its longest. Sized by the rows
    // shown now, a starting audio diary moved the groups, made the strip taller and with it recreated the HUD's swapchain;
    // sized by the ammo's name now, choosing a weapon moved the open wheel's discs in the picture.
    uint32_t gfull[4][4];
    bool gUsed[kGroups] = {};
    for (auto& b : gbox) { b[0] = W; b[1] = H; b[2] = 0; b[3] = 0; }
    for (auto& b : gfull) { b[0] = W; b[1] = H; b[2] = 0; b[3] = 0; }
    auto join = [](uint32_t b[4], const uint32_t a[4]) {
        for (int k = 0; k < 4; ++k)
            if (k < 2 ? a[k] < b[k] : a[k] > b[k]) b[k] = a[k];
    };
    const bool spread = spreadM > 0.0f || spreadYM > 0.0f;
    for (int i = 0; i < count; ++i) {
        const int s = spread ? edge_side(els[i]) : 0;
        const int low = (els[i].rect[1] + els[i].rect[3]) * 0.5f >= 0.5f ? 1 : 0;
        side[i] = s < 0 ? 1 + low : s > 0 ? 3 + low : 0;
        if (valid[i] && !els[i].posed && (els[i].anchor == kHandL || els[i].anchor == kHandR))
            side[i] = els[i].anchor == kHandL ? 5 : 6;
        if (!side[i]) continue;
        // A margin: the art runs a little past the rectangles (the health cog's teeth, the money
        // counter's left end; a 2026-12-14 headset dump), and on the panel nothing showed it.
        // Not for the needle meter: measured whole, and its margin would reach into the target's box.
        const uint32_t mx = els[i].overGroups ? 0 : static_cast<uint32_t>(W * 0.03f);
        const uint32_t my = els[i].overGroups ? 0 : static_cast<uint32_t>(H * 0.025f);
        // A row with its own cut box takes that and no more: the margin is where its neighbours lost an edge.
        const bool exact = els[i].cut[2] > els[i].cut[0];
        uint32_t home[4];
        if (!pixel_rect(els[i], W, H, home)) {
            if (!valid[i]) { side[i] = 0; continue; }
            for (int k = 0; k < 4; ++k) home[k] = px[i][k];
        }
        home[0] = home[0] > mx ? home[0] - mx : 0;
        home[1] = home[1] > my ? home[1] - my : 0;
        home[2] = home[2] + mx < W ? home[2] + mx : W;
        home[3] = home[3] + my < H ? home[3] + my : H;
        if (side[i] <= 4) {
            join(gfull[side[i] - 1], home);
            for (const float* box : {els[i].cut, els[i].room}) {
                ElementCfg rests;
                uint32_t c[4];
                for (int k = 0; k < 4; ++k) rests.rect[k] = box[k];
                if (exact && pixel_rect(rests, W, H, c)) join(gfull[side[i] - 1], c);
            }
        }
        if (!valid[i]) { side[i] = 0; continue; }
        if (exact) {
            const uint32_t up = static_cast<uint32_t>(els[i].lift * H + 0.5f);
            if (side[i] > 4 || els[i].liftForRoom) {
                rest[i] = up;
            } else {
                home[1] = home[1] > up ? home[1] - up : 0;
                home[3] = home[3] > up ? home[3] - up : 0;
            }
            for (int k = 0; k < 4; ++k) {
                const uint32_t v = px[i][k] + (k % 2 ? rest[i] : 0);
                if (k < 2 ? v < home[k] : v > home[k]) home[k] = v;
            }
        } else {
            for (int k = 0; k < 4; ++k) px[i][k] = home[k];
        }
        // The whole box, columns or not: EVE's columns end at its gauge, and its cog's spikes
        // run past them (left on the panel in the 2026-12-14 headset run).
        // One with its own cut box is measured, columns too.
        if (!exact || nReg[i] < 2) {
            for (int k = 0; k < 4; ++k) reg[i][0][k] = px[i][k];
            nReg[i] = 1;
        }
        join(gbox[side[i] - 1], home);
        if (side[i] <= 4) join(gfull[side[i] - 1], home); // raised for subtitles
    }
    for (int i = 0; i < count; ++i)
        if (valid[i] && !side[i] && is_moved(els[i])) rest[i] = static_cast<uint32_t>(els[i].lift * H + 0.5f);
    // Two pictures drawn over each other cannot be told apart: no line between them leaves both whole. A piece that a
    // `text` row runs into stays on the panel, as the game draws the two, until that one is gone.
    bool stay[kMaxRows] = {};
    for (int i = 0; i < count; ++i) {
        if (!valid[i] || els[i].posed || els[i].anchor == kOff || (!side[i] && !is_moved(els[i]))) continue;
        for (int j = 0; j < count; ++j) {
            uint32_t r[4];
            if (j != i && valid[j] && els[j].text && !side[j] && els[j].anchor == kWindow && !is_moved(els[j]) &&
                intersect(px[i], px[j], r))
                for (int k = 0; k < nReg[i]; ++k) stay[i] |= intersect(reg[i][k], px[j], r);
        }
    }
    for (int i = 0; i < count; ++i)
        if (stay[i]) side[i] = 0;
    bool raised[kGroups] = {}; // the game made room below for subtitles: the spread must not push the group back into it
    for (int i = 0; i < count; ++i)
        if (side[i] && els[i].lift > 0.0f && !els[i].liftForRoom) raised[side[i] - 1] = true;
    auto add = [&](uint32_t (*list)[4], int* n, const uint32_t r[4]) {
        if (*n >= kOps) { ++stats->dropped; return false; }
        for (int k = 0; k < 4; ++k) list[*n][k] = r[k];
        ++*n;
        return true;
    };
    // A rectangle of row p's copy, at its place in the strip.
    auto in_strip = [&](int p, const uint32_t r[4], uint32_t o[4]) {
        o[0] = dst[p][0] + (r[0] - px[p][0]);
        o[1] = dst[p][1] + (r[1] - px[p][1]);
        o[2] = dst[p][0] + (r[2] - px[p][0]);
        o[3] = dst[p][1] + (r[3] - px[p][1]);
    };

    // Pass 1: hide and move, shelf-packing the moved pieces into a strip below
    // the capture, in table order. Ops stay reserved for the strip clear.
    uint32_t shelfX = 0, shelfY = 0, shelfH = 0;
    const uint32_t kPad = 2; // keeps bilinear sampling inside each piece
    int nQuads = 0; // moved pieces' quads plus the edge groups'
    auto shelf = [&](uint32_t pw, uint32_t ph, uint32_t d[2]) {
        if (shelfX + pw > W) { shelfY += shelfH + kPad; shelfX = 0; shelfH = 0; }
        d[0] = shelfX;
        d[1] = H + kPad + shelfY;
        shelfX += pw + kPad;
        if (ph > shelfH) shelfH = ph;
    };
    int held = -1;
    for (int i = 0; i < count && held < 0; ++i)
        if (valid[i] && els[i].held && !side[i] && maxQuads > 2) held = i;
    if (held >= 0) {
        shelf(px[held][2] - px[held][0], px[held][3] - px[held][1], dst[held]);
        nQuads = 2;
    }
    for (int g : {1, 3, 0, 2}) { // the tall ones side by side
        if (gfull[g][2] <= gfull[g][0]) continue;
        shelf(gfull[g][2] - gfull[g][0], gfull[g][3] - gfull[g][1], gdst[g]);
        if (gbox[g][2] <= gbox[g][0]) for (int k = 0; k < 4; ++k) gbox[g][k] = gfull[g][k]; // none of its rows shown now
        for (int k = 0; k < 2; ++k) gdst[g][k] += gbox[g][k] - gfull[g][k];
    }
    for (int i = 0; i < count; ++i) {
        if (!valid[i]) continue;
        const ElementCfg& e = els[i];
        const bool hide = e.anchor == kOff && !e.posed;
        if (stay[i] || (!hide && !is_moved(e) && !side[i])) continue;
        const bool newQuad = !hide && i != held && (!side[i] || !gUsed[side[i] - 1]);
        // One quad stays for the window itself; the clears must fit whole.
        if (out->clears + nReg[i] + 1 >= kOps || (newQuad && nQuads + 1 >= maxQuads) ||
            (!hide && out->copies >= kOps)) {
            ++stats->dropped;
            continue;
        }
        for (int j = 0; j < nReg[i]; ++j) add(out->clear, &out->clears, reg[i][j]);
        gone[i] = true;
        if (hide) { ++stats->hidden; continue; }
        if (newQuad) ++nQuads;
        if (side[i]) {
            // Its group's block keeps the panel's layout, so overlapping pieces copy the same pixels.
            const int g = side[i] - 1;
            if (g >= 4 && !gUsed[g]) shelf(gbox[g][2] - gbox[g][0], gbox[g][3] - gbox[g][1], gdst[g]);
            gUsed[g] = true;
            dst[i][0] = gdst[g][0] + (px[i][0] - gbox[g][0]);
            dst[i][1] = gdst[g][1] + (px[i][1] + rest[i] - gbox[g][1]);
        } else if (i != held) {
            shelf(px[i][2] - px[i][0], px[i][3] - px[i][1], dst[i]);
        }
        vr::HudElementCopy& c = out->copy[out->copies++];
        for (int k = 0; k < 4; ++k) c.src[k] = px[i][k];
        c.dstX = dst[i][0];
        c.dstY = dst[i][1];
        moved[i] = true;
    }
    if (!out->clears && held < 0) return false;
    if (shelfH) {
        // Rounded up so small layout edits do not recreate the swapchain.
        const uint32_t need = kPad + shelfY + shelfH + kPad;
        out->stripH = (need + 63u) & ~63u;
        const uint32_t strip[4] = {0, H, W, H + out->stripH};
        add(out->clear, &out->clears, strip);
    }

    // Pass 2: a moved piece's copy is its bounding box; carve out of it
    // whatever is not its own region. Parts come as columns sorted by x, a
    // column possibly holding several runs sorted by y: carve the gaps between
    // columns, and above, between and below the runs of each column.
    for (int p = 0; p < count; ++p) {
        // A group keeps the panel's pixels, but for a piece with its own cut box.
        if (!moved[p] || els[p].nParts <= 0 || (side[p] && els[p].cut[2] <= els[p].cut[0])) continue;
        uint32_t x = px[p][0], r[4], o[4];
        auto carve = [&](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
            if (x1 <= x0 || y1 <= y0) return;
            r[0] = x0; r[1] = y0; r[2] = x1; r[3] = y1;
            in_strip(p, r, o);
            add(out->postClear, &out->postClears, o);
        };
        int j = 0;
        while (j < nReg[p]) {
            const uint32_t cx0 = reg[p][j][0], cx1 = reg[p][j][2];
            carve(x, px[p][1], cx0, px[p][3]); // the gap before this column
            uint32_t y = px[p][1];
            for (; j < nReg[p] && reg[p][j][0] == cx0 && reg[p][j][2] == cx1; ++j) {
                carve(cx0, y, cx1, reg[p][j][1]);
                y = reg[p][j][3];
            }
            carve(cx0, y, cx1, px[p][3]);
            x = cx1;
        }
        carve(x, px[p][1], px[p][2], px[p][3]);
    }

    // Trims: cut out of a moved piece's copy.
    for (int p = 0; p < count; ++p) {
        if (!moved[p] || side[p]) continue;
        for (int j = 0; j < els[p].nTrims && j < kMaxTrims; ++j) {
            ElementCfg t;
            for (int k = 0; k < 4; ++k) t.rect[k] = els[p].trims[j][k];
            uint32_t r[4], c[4], o[4];
            if (!pixel_rect(t, W, H, r, 1) || !intersect(r, px[p], c)) continue;
            in_strip(p, c, o);
            add(out->postClear, &out->postClears, o);
        }
    }

    // Pass 3: overlaps. Where a gone piece P's region overlaps the region of a
    // row Q that owns the overlap: carve it out of P's copy, and put it back on
    // the panel if Q stays there.
    for (int p = 0; p < count; ++p) {
        if (!gone[p]) continue;
        for (int q = 0; q < count; ++q) {
            if (q == p || !valid[q] || !owns(els, q, p)) continue;
            if (side[p] && side[q] == side[p] && gone[q]) continue; // same block, same pixels
            // An edge group owns what it overlaps of the centre: the ammo or plasmid name runs into
            // the subtitles' box, and a name cut in two reads worse than a rare long subtitle.
            // A row with overGroups set still owns by priority: the boss fight's needles sit inside the EVE box, and
            // its margin, so EVE on a hand took the meter's top to the watch and cut it out of the panel (#203).
            if (side[p] && !side[q] && !els[q].overGroups) continue;
            bool any = false;
            for (int a = 0; a < nReg[p]; ++a)
                for (int b = 0; b < nReg[q]; ++b) {
                    uint32_t r[4];
                    if (!intersect(reg[p][a], reg[q][b], r)) continue;
                    any = true;
                    if (!gone[q]) {
                        if (out->copies >= kOps) { ++stats->dropped; continue; }
                        vr::HudElementCopy& c = out->copy[out->copies++];
                        for (int k = 0; k < 4; ++k) c.src[k] = r[k];
                        c.dstX = r[0];
                        c.dstY = r[1];
                    }
                    if (moved[p]) {
                        uint32_t o[4];
                        in_strip(p, r, o);
                        add(out->postClear, &out->postClears, o);
                    }
                }
            if (any) {
                if (!gone[q]) ++stats->restored;
                if (moved[p]) ++stats->carved;
            }
        }
    }

    // The window: the capture minus what moved or hid, exactly where it was.
    const float winH = f.winHeight;
    const float mPerPx = f.winWidth / static_cast<float>(W), mPerPxY = winH / static_cast<float>(H);
    // A moved piece's quad, in the strip and in the room.
    auto place = [&](int i, vr::HudElementQuad& q) {
        const ElementCfg& e = els[i];
        const uint32_t pw = px[i][2] - px[i][0], ph = px[i][3] - px[i][1];
        q.rect[0] = dst[i][0]; q.rect[1] = dst[i][1]; q.rect[2] = dst[i][0] + pw; q.rect[3] = dst[i][1] + ph;
        const float scale = e.scale > 0.05f ? e.scale : 0.05f;
        if (e.posed) {
            q.local = true;
            for (int k = 0; k < 3; ++k) q.pos[k] = e.posePos[k];
            for (int k = 0; k < 4; ++k) q.quat[k] = e.poseQuat[k];
            q.widthM = pw * e.poseMPerPx;
            q.heightM = ph * (e.poseMPerPxY > 0.0f ? e.poseMPerPxY : e.poseMPerPx);
        } else if (e.anchor == kWindow || e.anchor == kWorld) {
            // Its own place on the panel, plus its own offset, at its own scale.
            const float cx = (static_cast<float>(px[i][0] + px[i][2]) * 0.5f / W - 0.5f) * f.winWidth + e.offX;
            const float cy = -((static_cast<float>(px[i][1] + px[i][3]) * 0.5f + rest[i]) / H - 0.5f) * winH + e.offY;
            q.widthM = pw * mPerPx * scale;
            q.heightM = ph * mPerPxY * scale;
            if (e.anchor == kWindow) {
                q.local = false;
                q.pos[0] = cx; q.pos[1] = f.winUp + cy; q.pos[2] = -f.winDist;
            } else {
                if (!park->valid) {
                    if (!f.headValid) return false;
                    park_world(f, park);
                }
                const float off[3] = {cx, cy, 0.0f};
                float o[3];
                xrmath::quat_rotate(park->quat[0], park->quat[1], park->quat[2], park->quat[3], off, o);
                q.local = true;
                for (int k = 0; k < 3; ++k) q.pos[k] = park->pos[k] + o[k];
                for (int k = 0; k < 4; ++k) q.quat[k] = park->quat[k];
            }
        }
        return true;
    };
    auto put_held = [&](bool behind) {
        if (held < 0) return;
        vr::HudElementQuad& q = out->quad[out->quads++];
        const bool placed = place(held, q);
        if (moved[held] && placed && els[held].behind == behind) {
            ++stats->moved;
            return;
        }
        q.local = false; // not in use: behind the head, as large to the eye as the panel (the runtime smooths by the first quad)
        q.pos[0] = 0.0f; q.pos[1] = f.winUp; q.pos[2] = f.winDist;
        for (int k = 0; k < 4; ++k) q.quat[k] = k == 3 ? 1.0f : 0.0f;
        q.widthM = (q.rect[2] - q.rect[0]) * mPerPx;
        q.heightM = (q.rect[3] - q.rect[1]) * mPerPxY;
    };
    put_held(true);
    vr::HudElementQuad& win = out->quad[out->quads++];
    win.rect[0] = 0; win.rect[1] = 0; win.rect[2] = W; win.rect[3] = H;
    win.local = false;
    win.pos[0] = 0.0f; win.pos[1] = f.winUp; win.pos[2] = -f.winDist;
    win.widthM = f.winWidth;
    win.heightM = winH;

    // The edge groups: laid out as on the panel, pushed out, turned to face the eye.
    // One with nothing to show keeps its place in the list too, while the quads last: the ones after it do not change places.
    int spare = maxQuads - 1 - nQuads;
    for (int g = 0; g < 4; ++g) {
        if (!gUsed[g] && (gfull[g][2] <= gfull[g][0] || spare-- <= 0)) continue;
        vr::HudElementQuad& q = out->quad[out->quads++];
        const uint32_t gw = gbox[g][2] - gbox[g][0], gh = gbox[g][3] - gbox[g][1];
        q.rect[0] = gdst[g][0]; q.rect[1] = gdst[g][1]; q.rect[2] = gdst[g][0] + gw; q.rect[3] = gdst[g][1] + gh;
        q.local = false;
        q.pos[0] = (static_cast<float>(gbox[g][0] + gbox[g][2]) * 0.5f / W - 0.5f) * f.winWidth +
                   (g >= 2 ? spreadM : -spreadM);
        q.pos[1] = f.winUp - (static_cast<float>(gbox[g][1] + gbox[g][3]) * 0.5f / H - 0.5f) * winH +
                   ((g & 1) ? (raised[g] ? 0.0f : -spreadYM) : spreadYM);
        q.pos[2] = -f.winDist;
        q.widthM = gw * mPerPx;
        q.heightM = gh * mPerPxY;
        float toEye[3] = {-q.pos[0], -q.pos[1], f.winDist};
        const float l = std::sqrt(toEye[0] * toEye[0] + toEye[1] * toEye[1] + toEye[2] * toEye[2]);
        for (float& v : toEye) v /= l;
        facing_quat(toEye, q.quat);
        if (gUsed[g]) ++stats->moved;
    }
    // The hand groups. Billboard: above the grip, facing the head. Watch: on the wrist, the
    // panel's width along the forearm, seen only from its own side.
    const int hands = out->quads;
    for (int g = 4; g < kGroups; ++g) {
        if (!gUsed[g]) continue;
        const int h = g - 4;
        if (!f.handValid[h] || !f.headValid) { ++stats->dropped; continue; } // no stale panel
        vr::HudElementQuad& q = out->quad[out->quads];
        const uint32_t gw = gbox[g][2] - gbox[g][0], gh = gbox[g][3] - gbox[g][1];
        q.rect[0] = gdst[g][0]; q.rect[1] = gdst[g][1]; q.rect[2] = gdst[g][0] + gw; q.rect[3] = gdst[g][1] + gh;
        q.local = true;
        q.widthM = hand.widthM;
        q.heightM = q.widthM * (gh * mPerPxY) / (gw * mPerPx);
        const float* hq = f.handQ[h];
        auto axis = [&](float x, float y, float z, float o[3]) {
            const float v[3] = {x, y, z};
            xrmath::quat_rotate(hq[0], hq[1], hq[2], hq[3], v, o);
        };
        float qb[4];
        if (hand.face == 0) {
            for (int k = 0; k < 3; ++k) q.pos[k] = f.hand[h][k];
            q.pos[1] += kBillboardLiftM;
            float toHead[3] = {f.head[0] - q.pos[0], f.head[1] - q.pos[1], f.head[2] - q.pos[2]};
            const float l = std::sqrt(toHead[0] * toHead[0] + toHead[1] * toHead[1] + toHead[2] * toHead[2]);
            if (l < 0.02f) { ++stats->dropped; continue; } // inside the head
            for (float& v : toHead) v /= l;
            facing_quat(toHead, qb);
        } else {
            // Grip space (OpenXR): +X out of the left palm and into the right one, so the back
            // of the hand is -X on the left and +X on the right; +Z toward the elbow. Following
            // the forearm, its axis comes from forearm_axis and the back of the hand only rolls
            // the watch around it. The forearm reads left to right across the view when the wrist
            // is raised: the left wrist toward the fingers, the right one toward the elbow. The
            // inside of the wrist is turned palm up to read, so it reads the other way.
            float n[3], r[3], back[3], u[3];
            const float out = (h == 0 ? -1.0f : 1.0f) * (hand.face == 1 ? 1.0f : -1.0f);
            axis(out, 0.0f, 0.0f, n);
            if (hand.followHand) axis(0.0f, 0.0f, 1.0f, back);
            else forearm_axis(f, h, back);
            const float nb = n[0] * back[0] + n[1] * back[1] + n[2] * back[2];
            for (int k = 0; k < 3; ++k) n[k] -= back[k] * nb;
            const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (nl < 1e-3f) { ++stats->dropped; continue; } // the palm along the forearm: no face
            for (float& v : n) v /= nl;
            const float read = (h == 0 ? -1.0f : 1.0f) * (hand.face == 1 ? 1.0f : -1.0f);
            for (int k = 0; k < 3; ++k) r[k] = back[k] * read;
            for (int k = 0; k < 3; ++k) q.pos[k] = f.hand[h][k] + n[k] * kWatchOutM + back[k] * kWatchBackM;
            u[0] = n[1] * r[2] - n[2] * r[1]; u[1] = n[2] * r[0] - n[0] * r[2]; u[2] = n[0] * r[1] - n[1] * r[0];
            basis_quat(r, u, n, qb);
        }
        // The player's placement, in the panel's own frame: moved, then turned.
        const float x0[3] = {1, 0, 0}, y0[3] = {0, 1, 0}, z0[3] = {0, 0, 1};
        float px3[3], py3[3], pz3[3];
        xrmath::quat_rotate(qb[0], qb[1], qb[2], qb[3], x0, px3);
        xrmath::quat_rotate(qb[0], qb[1], qb[2], qb[3], y0, py3);
        xrmath::quat_rotate(qb[0], qb[1], qb[2], qb[3], z0, pz3);
        const float* o = hand.off[h];
        for (int k = 0; k < 3; ++k) q.pos[k] += px3[k] * o[0] + py3[k] * o[1] + pz3[k] * o[2];
        const float* d = hand.rotDeg[h];
        constexpr float kRad = 0.01745329f;
        float qy[4], qp[4], qr[4], t[4];
        xrmath::quat_axis_angle(0.0f, 1.0f, 0.0f, d[1] * kRad, qy);
        xrmath::quat_axis_angle(1.0f, 0.0f, 0.0f, d[0] * kRad, qp);
        xrmath::quat_axis_angle(0.0f, 0.0f, 1.0f, d[2] * kRad, qr);
        xrmath::quat_mul(qb, qy, t);
        xrmath::quat_mul(t, qp, qb);
        xrmath::quat_mul(qb, qr, q.quat);
        if (hand.face != 0) {
            float nt[3];
            xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], z0, nt);
            float toHead[3] = {f.head[0] - q.pos[0], f.head[1] - q.pos[1], f.head[2] - q.pos[2]};
            const float l = std::sqrt(toHead[0] * toHead[0] + toHead[1] * toHead[1] + toHead[2] * toHead[2]);
            if (l < 0.02f || (toHead[0] * nt[0] + toHead[1] * nt[1] + toHead[2] * nt[2]) < 0.2f * l) {
                ++stats->dropped; // seen edge-on or from the other side of the wrist
                continue;
            }
        }
        ++out->quads;
        ++stats->moved;
    }
    const int handsEnd = out->quads;
    for (int i = 0; i < count; ++i) {
        if (!moved[i] || side[i] || i == held) continue;
        vr::HudElementQuad& q = out->quad[out->quads];
        if (!place(i, q)) { ++stats->dropped; continue; }
        ++out->quads;
        ++stats->moved;
    }
    if (held >= 0) {
        put_held(false);
        std::rotate(out->quad + hands, out->quad + handsEnd, out->quad + out->quads); // the hands' panels are nearer still
    }
    return true;
}

} // namespace bvr::b1r::hudel
