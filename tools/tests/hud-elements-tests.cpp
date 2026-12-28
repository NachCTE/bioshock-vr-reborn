// hud-elements-tests.cpp - host tests for src/game/bioshock1r/hud_elements_plan.h, the BS1 HUD
// split into pieces on their own anchors. Run `.\tools\host-test.ps1 hud-elements`.
//
// What has to hold:
//   - every piece on the window = no plan (core keeps the single quad, unchanged)
//   - a hidden piece is one clear and no strip, no copy, one quad (the window)
//   - a moved piece: its place cleared, copied once into a strip below the capture that stays
//     inside the image, its quad samples exactly the copied pixels, the strip itself cleared
//   - the window quad keeps the capture's whole rectangle and the old placement
//   - hands: a piece fills the panel width at the grip plus the lift, faces the head (billboard),
//     two pieces on one hand stack upward without overlapping; an untracked hand shows nothing
//   - world: parked once in front of the head, stays put when the head turns, re-parks on request
//   - the layer budget: pieces beyond it stay on the window (not cleared, not lost)
//   - whatever the movie draws ends up whole, in one place: every element of it, alone and with each other one it can
//     share the screen with, on the shipped table (hud_elements_rows.h)
#include "game/bioshock1r/hud_elements_rows.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace bvr::b1r::hudel;
namespace vr = bvr::vr;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got = 0, double want = 0) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.6f want %.6f\n", what, got, want);
    }
}

static vr::HudElementFrame frame() {
    vr::HudElementFrame f;
    f.texW = 2000;
    f.texH = 2000;
    f.headValid = true;
    f.head[1] = 1.6f;
    f.handValid[0] = f.handValid[1] = true;
    f.hand[0][0] = -0.2f; f.hand[0][1] = 1.1f; f.hand[0][2] = -0.3f;
    f.hand[1][0] = 0.2f;  f.hand[1][1] = 1.1f; f.hand[1][2] = -0.3f;
    return f;
}

static void table(ElementCfg* e, int n) {
    for (int i = 0; i < n; ++i) {
        e[i] = ElementCfg{};
        e[i].rect[0] = 0.05f * i; e[i].rect[1] = 0.05f * i;
        e[i].rect[2] = 0.05f * i + 0.04f; e[i].rect[3] = 0.05f * i + 0.02f;
    }
}

// ---- Every element of the movie, by what it draws -------------------------------------------------------------------
// Measured in HUD dumps from the simulator (the 4:3 layout), at the resting place. `slot`: elements of one slot replace
// each other. `raised`: goes up with subtitles and with the area name.
struct Art { const char* name; float box[4]; int slot; bool raised; };
static const Art kArt[] = {
    {"first aid and EVE gauges", {0.048f, 0.063f, 0.120f, 0.190f}, 0, false},
    {"health and EVE bars", {0.120f, 0.080f, 0.229f, 0.168f}, 0, false},
    {"Little Sister",      {0.065f, 0.228f, 0.412f, 0.308f}, 1, false},
    {"ADAM meter's title", {0.223f, 0.176f, 0.372f, 0.196f}, 1, false},
    {"ADAM meter's vials", {0.111f, 0.196f, 0.490f, 0.280f}, 1, false},
    {"challenge timer",    {0.093f, 0.154f, 0.390f, 0.222f}, 1, false},
    {"alarm timer",        {0.051f, 0.439f, 0.194f, 0.532f}, 2, false},
    {"goal",               {0.564f, 0.008f, 0.989f, 0.153f}, 3, false},
    {"pickup line",        {0.485f, 0.187f, 0.938f, 0.229f}, 4, false},
    {"dollars",            {0.832f, 0.437f, 0.939f, 0.549f}, 5, false},
    {"ADAM count",         {0.798f, 0.451f, 0.935f, 0.549f}, 5, false},
    {"new diary",          {0.771f, 0.305f, 0.933f, 0.442f}, 6, false},
    {"use prompt",         {0.531f, 0.344f, 0.839f, 0.417f}, 7, false},
    {"harvest prompt",     {0.361f, 0.572f, 0.437f, 0.651f}, 7, false},
    {"rescue prompt",      {0.570f, 0.572f, 0.646f, 0.653f}, 7, false},
    {"search again",       {0.584f, 0.582f, 0.803f, 0.616f}, 7, false},
    {"short hint",         {0.427f, 0.658f, 0.570f, 0.685f}, 8, false},
    {"long hint",          {0.158f, 0.658f, 0.845f, 0.713f}, 8, false},
    {"short subtitle",     {0.455f, 0.786f, 0.542f, 0.805f}, 9, false},
    {"long subtitle",      {0.155f, 0.786f, 0.842f, 0.833f}, 9, false},
    {"area name, backing", {0.171f, 0.806f, 0.801f, 0.995f}, 9, false},
    {"ammo, one kind",     {0.042f, 0.807f, 0.253f, 0.904f}, 10, true},
    {"ammo, upper kind",   {0.052f, 0.757f, 0.303f, 0.938f}, 10, true},
    {"ammo, middle kind",  {0.042f, 0.776f, 0.303f, 0.938f}, 10, true},
    {"ammo, lower kind",   {0.052f, 0.776f, 0.303f, 0.951f}, 10, true},
    {"ammo's long name",   {0.159f, 0.863f, 0.446f, 0.886f}, 10, true}, // "Armor-piercing Auto Rounds"
    {"plasmid",            {0.083f, 0.851f, 0.350f, 0.934f}, 10, true},
    {"radio",              {0.801f, 0.726f, 1.000f, 0.923f}, 11, true},
    {"diary",              {0.760f, 0.781f, 1.000f, 0.945f}, 11, true},
};
constexpr int kArtCount = static_cast<int>(sizeof kArt / sizeof kArt[0]);
static bool is(int a, const char* name) { return !strncmp(kArt[a].name, name, strlen(name)); }

// The scene's pixels, drawn, planned and put together again. An element is whole if its pixels lie at one offset from
// where the movie drew them. -1: both are; else the one that was cut. `follow` false: the table alone, as before the
// pieces knew what the movie shows.
static int cut_element(int a, int b, bool onHands, bool follow) {
    constexpr int N = 500;
    const int in[2] = {a, b};
    Live m;
    m.known = true;
    for (int e : in) (is(e, "area name") ? m.areaName : m.subtitles) |= kArt[e].slot == 9;
    m.liftForArea = m.areaName;
    m.lift = m.subtitles || m.areaName ? 120.0f / kStageH : 0.0f;
    std::vector<int> cap(N * N, 0); // bit per element: two may be drawn over each other
    for (int n = 0; n < 2; ++n) {
        const Art& t = kArt[in[n]];
        const float up = t.raised ? m.lift : 0.0f, w = (t.box[2] - t.box[0]) * kStageW;
        if (t.slot == 8) { m.hint = true; m.hintW = w; }
        if (t.slot == 9) m.subtitleW = w;
        m.radio |= t.slot == 11;
        m.timer |= t.slot == 2;
        m.newDiary |= t.slot == 6;
        m.escort |= is(in[n], "Little Sister");
        m.challengeTimer |= is(in[n], "challenge timer");
        m.pickups |= t.slot == 4;
        m.ammo |= is(in[n], "ammo");
        if (is(in[n], "ammo")) m.ammoW = is(in[n], "ammo's long name") ? w : 0.043f * kStageW; // "Film"
        if (is(in[n], "plasmid")) m.plasmidW = 0.203f * kStageW; // "Hypnotize Big Daddy", by its letters
        for (int y = static_cast<int>((t.box[1] - up) * N); y < static_cast<int>((t.box[3] - up) * N); ++y)
            for (int x = static_cast<int>(t.box[0] * N); x < static_cast<int>(t.box[2] * N); ++x) cap[y * N + x] |= 1 << n;
    }
    const bool needles = is(a, "ADAM meter") || is(b, "ADAM meter"), plasmid = is(a, "plasmid") || is(b, "plasmid");
    static ElementCfg cfg[kPlanned];
    for (ElementCfg& c : cfg) c = ElementCfg{};
    for (int i = 0; i < kCount; ++i) {
        const Row& row = kRows[i];
        for (int k = 0; k < 4; ++k) cfg[i].rect[k] = row.rect[k];
        cfg[i].priority = row.priority;
        cfg[i].nParts = row.nParts;
        for (int j = 0; j < row.nParts; ++j) for (int k = 0; k < 4; ++k) cfg[i].parts[j][k] = row.parts[j][k];
        cfg[i].active = row.state == kWeaponInHand ? !plasmid : row.state == kPlasmidInHand ? plasmid
                      : row.state == kNeedleMeter  ? needles  : row.state != kWheelOpen;
        cfg[i].overGroups = row.state == kNeedleMeter;
        if (onHands && row.priority >= 5 && row.priority <= 7) cfg[i].anchor = kHandL;      // health, EVE, ammo, plasmid
        if (onHands && (row.priority == 10 || row.priority == 11)) cfg[i].anchor = kHandR;  // money, radio
        if (follow) apply_live(m, i, &cfg[i]);
    }
    for (int x = 0; x < kExtras && follow; ++x) extra_row(m, x, &cfg[kCount + x]);
    if (onHands && follow) cfg[kCount + kChallengeTimer].anchor = kHandL;
    vr::HudElementFrame f = frame();
    f.texW = f.texH = N;
    static vr::HudElementPlan plan;
    PlanStats st;
    WorldPark park;
    if (!build_plan(cfg, follow ? kPlanned : kCount, HandCfg{}, &park, f, 8, &plan, &st, onHands ? 0.0f : 0.3f)) return -1;
    // What core does with the plan: the capture, the clears, the copies from the capture, the clears after them. Each
    // pixel keeps where it was drawn.
    const int H = N + static_cast<int>(plan.stripH);
    std::vector<int> from(N * H, -1);
    for (int i = 0; i < N * N; ++i) from[i] = i;
    auto clear = [&](const uint32_t (*r)[4], int n) {
        for (int i = 0; i < n; ++i)
            for (uint32_t y = r[i][1]; y < r[i][3]; ++y) for (uint32_t x = r[i][0]; x < r[i][2]; ++x) from[y * N + x] = -1;
    };
    clear(plan.clear, plan.clears);
    for (int i = 0; i < plan.copies; ++i) {
        const auto& c = plan.copy[i];
        for (uint32_t y = c.src[1]; y < c.src[3]; ++y)
            for (uint32_t x = c.src[0]; x < c.src[2]; ++x)
                from[(c.dstY + y - c.src[1]) * N + c.dstX + x - c.src[0]] = static_cast<int>(y * N + x);
    }
    clear(plan.postClear, plan.postClears);
    for (int n = 0; n < 2; ++n) {
        int want = 0, first = -1;
        for (int v : cap) want += v >> n & 1;
        // Shown whole somewhere: one offset at which every pixel of it is.
        bool whole = false;
        std::vector<int> seen(N * H, 0);
        for (int i = 0; i < N * H; ++i)
            if (from[i] >= 0 && (cap[from[i]] >> n & 1)) { if (first < 0) first = i - from[i]; ++seen[i - from[i]]; }
        for (int v : seen) whole |= v == want;
        // And no part of it a second time elsewhere.
        int places = 0;
        for (int v : seen) places += v > 0;
        if (!whole || places != 1) return in[n];
    }
    return -1;
}

int main() {
    const HandCfg hand;
    vr::HudElementPlan plan;
    PlanStats st;
    ElementCfg els[10];

    {   // all on the window: no plan
        table(els, 10);
        WorldPark park;
        check(!build_plan(els, 10, hand, &park, frame(), 8, &plan, &st), "all-window returns false");
    }
    {   // hidden: one clear, no strip
        table(els, 10);
        els[3].anchor = kOff;
        WorldPark park;
        check(build_plan(els, 10, hand, &park, frame(), 8, &plan, &st), "hidden builds a plan");
        check(plan.clears == 1 && plan.copies == 0 && plan.stripH == 0 && plan.quads == 1, "hidden ops",
              plan.clears * 100 + plan.copies * 10 + plan.quads, 101);
        check(plan.clear[0][0] == 300 && plan.clear[0][1] == 300 && plan.clear[0][2] == 380 &&
              plan.clear[0][3] == 340, "hidden clears its own pixels", plan.clear[0][2], 380);
        check(plan.quad[0].rect[2] == 2000 && plan.quad[0].rect[3] == 2000 && !plan.quad[0].local,
              "window quad keeps the whole capture, head-locked");
    }
    {   // one piece to the left hand
        table(els, 10);
        els[2].anchor = kHandL;
        WorldPark park;
        const auto f = frame();
        check(build_plan(els, 10, hand, &park, f, 8, &plan, &st), "hand builds a plan");
        check(plan.copies == 1 && plan.quads == 2 && plan.clears == 2, "hand ops",
              plan.copies * 100 + plan.quads * 10 + plan.clears, 122);
        const auto& c = plan.copy[0];
        check(c.dstY >= f.texH, "copy lands below the capture", c.dstY, f.texH);
        const uint32_t pw = c.src[2] - c.src[0], ph = c.src[3] - c.src[1];
        check(c.dstX + pw <= f.texW && c.dstY + ph <= f.texH + plan.stripH, "copy inside the image");
        const auto& q = plan.quad[1];
        check(q.rect[0] == c.dstX && q.rect[1] == c.dstY && q.rect[2] == c.dstX + pw && q.rect[3] == c.dstY + ph,
              "quad samples exactly the copy");
        check(plan.clear[1][1] == f.texH && plan.clear[1][3] == f.texH + plan.stripH, "the strip is cleared");
        check(std::fabs(q.widthM - hand.widthM) < 1e-6f, "fills the hand panel width", q.widthM, hand.widthM);
        check(std::fabs(q.heightM - hand.widthM * ph / pw) < 1e-5f, "keeps the piece's aspect", q.heightM,
              hand.widthM * ph / pw);
        // Billboard: the quad's +Z points at the head.
        const float z0[3] = {0, 0, 1};
        float z[3];
        bvr::xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], z0, z);
        float to[3] = {f.head[0] - q.pos[0], f.head[1] - q.pos[1], f.head[2] - q.pos[2]};
        const float l = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        const float dot = (z[0] * to[0] + z[1] * to[1] + z[2] * to[2]) / l;
        check(dot > 0.99f, "billboard faces the head", dot, 1);
        check(q.pos[1] > f.hand[0][1] + kBillboardLiftM - 0.001f, "sits above the grip by the lift", q.pos[1],
              f.hand[0][1] + kBillboardLiftM);
        // Untracked: nothing shown, nothing stale.
        auto g = f;
        g.handValid[0] = false;
        build_plan(els, 10, hand, &park, g, 8, &plan, &st);
        check(plan.quads == 1 && st.dropped == 1, "untracked hand shows nothing", plan.quads, 1);
    }
    {   // two pieces on one hand travel as one panel, laid out as on the HUD
        table(els, 10);
        els[1].anchor = kHandR;
        els[4].anchor = kHandR;
        WorldPark park;
        build_plan(els, 10, hand, &park, frame(), 8, &plan, &st);
        check(plan.quads == 2 && plan.copies == 2, "one quad for the hand's pieces", plan.quads, 2);
        const auto& a = plan.copy[0];
        const auto& b = plan.copy[1];
        check(b.dstX - a.dstX == b.src[0] - a.src[0] && b.dstY - a.dstY == b.src[1] - a.src[1],
              "the pieces keep their layout in the block", b.dstX - a.dstX, b.src[0] - a.src[0]);
    }
    {   // a watch: on the wrist, along the forearm, seen only from its own side
        table(els, 10);
        els[1].anchor = kHandL;
        HandCfg w;
        w.face = 1;
        w.followHand = true;
        auto f = frame();
        f.hand[0][0] = 0.0f; f.hand[0][1] = 1.2f; f.hand[0][2] = -0.3f; // identity grip: back of the left hand -X
        f.head[0] = -0.8f; f.head[1] = 1.2f; f.head[2] = -0.3f;
        WorldPark park;
        build_plan(els, 10, w, &park, f, 8, &plan, &st);
        check(plan.quads == 2, "the head off the back of the wrist sees the watch", plan.quads, 2);
        const auto& q = plan.quad[1];
        const float z0[3] = {0, 0, 1}, x0[3] = {1, 0, 0};
        float n[3], rr[3];
        bvr::xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], z0, n);
        bvr::xrmath::quat_rotate(q.quat[0], q.quat[1], q.quat[2], q.quat[3], x0, rr);
        check(n[0] < -0.99f, "faces out of the back of the left hand", n[0], -1);
        check(rr[2] < -0.99f, "the left watch reads toward the fingers", rr[2], -1);
        check(std::fabs(q.pos[0] + kWatchOutM) < 1e-4f && std::fabs(q.pos[2] - (-0.3f + kWatchBackM)) < 1e-4f,
              "out by the lift, back by the forearm offset", q.pos[2], -0.3f + kWatchBackM);
        w.face = 2;
        build_plan(els, 10, w, &park, f, 8, &plan, &st);
        check(plan.quads == 1 && st.dropped == 1, "the inside of the wrist is hidden from the back", plan.quads, 1);
        f.head[0] = 0.8f;
        build_plan(els, 10, w, &park, f, 8, &plan, &st);
        check(plan.quads == 2, "and shows from the palm's side", plan.quads, 2);
        {
            const auto& qi = plan.quad[1];
            float ri[3];
            bvr::xrmath::quat_rotate(qi.quat[0], qi.quat[1], qi.quat[2], qi.quat[3], x0, ri);
            check(ri[2] > 0.99f, "the inside reads the other way (palm up)", ri[2], 1);
            // The placement: moved along the panel's own right, then turned.
            const float p0 = qi.pos[2];
            w.off[0][0] = 0.05f;
            w.rotDeg[0][1] = 45.0f;
            build_plan(els, 10, w, &park, f, 8, &plan, &st);
            const auto& qm = plan.quad[1];
            check(plan.quads == 2 && std::fabs(qm.pos[2] - (p0 + 0.05f)) < 1e-4f, "moved along its right",
                  qm.pos[2], p0 + 0.05f);
            float nm[3];
            bvr::xrmath::quat_rotate(qm.quat[0], qm.quat[1], qm.quat[2], qm.quat[3], z0, nm);
            check(std::fabs(nm[0] - 0.70711f) < 1e-3f, "turned 45 degrees", nm[0], 0.70711);
            w.off[0][0] = 0.0f;
            w.rotDeg[0][1] = 0.0f;
        }
        // Following the forearm, bending the wrist (about the grip's X) leaves the watch where it is.
        w.face = 1;
        w.followHand = false;
        f = frame();
        w.face = 2; // the inside of the left wrist faces the head in this pose
        build_plan(els, 10, w, &park, f, 8, &plan, &st);
        const auto a = plan.quad[1];
        bvr::xrmath::quat_axis_angle(1, 0, 0, 0.5f, f.handQ[0]);
        build_plan(els, 10, w, &park, f, 8, &plan, &st);
        const auto& b = plan.quad[1];
        float dq = 0;
        for (int k = 0; k < 4; ++k) dq += std::fabs(a.quat[k] - b.quat[k]);
        check(plan.quads == 2, "the forearm watch shows", plan.quads, 2);
        check(dq < 1e-4f, "a bent wrist does not move the watch", dq, 0);
    }
    {   // world: parked in front, stays when the head turns, re-parks on request
        table(els, 10);
        els[5].anchor = kWorld;
        WorldPark park;
        auto f = frame();
        build_plan(els, 10, hand, &park, f, 8, &plan, &st);
        check(park.valid, "world parks");
        const float z = plan.quad[1].pos[2];
        check(z < f.head[2] - 0.5f, "parked in front of the head", z, f.head[2] - f.winDist);
        bvr::xrmath::quat_axis_angle(0, 1, 0, 1.2f, f.headQ); // turn the head
        build_plan(els, 10, hand, &park, f, 8, &plan, &st);
        check(std::fabs(plan.quad[1].pos[2] - z) < 1e-5f, "stays when the head turns", plan.quad[1].pos[2], z);
        park.valid = false;
        build_plan(els, 10, hand, &park, f, 8, &plan, &st);
        check(std::fabs(plan.quad[1].pos[2] - z) > 0.1f, "re-parks where the head looks", plan.quad[1].pos[2], z);
    }
    {   // the layer budget: three quads allowed -> the window and two pieces
        table(els, 10);
        for (int i = 0; i < 5; ++i) els[i].anchor = kWorld;
        WorldPark park;
        build_plan(els, 10, hand, &park, frame(), 3, &plan, &st);
        check(plan.quads == 3 && st.dropped == 3, "budget caps the pieces", plan.quads, 3);
        check(plan.clears == 3, "dropped pieces are not cleared from the window", plan.clears, 3);
        for (int i = 0; i < 5; ++i) els[i].anchor = kHandL;
        build_plan(els, 10, hand, &park, frame(), 3, &plan, &st);
        check(plan.quads == 2 && st.dropped == 0, "a hand's pieces take one quad", plan.quads, 2);
    }

    {   // ownership: Health (big, low priority) moved, EVE (inside it, owns) stays on the panel
        ElementCfg e[2];
        e[0].rect[0] = 0.04f; e[0].rect[1] = 0.05f; e[0].rect[2] = 0.32f; e[0].rect[3] = 0.20f;
        e[0].priority = 6; e[0].anchor = kWorld;
        e[1].rect[0] = 0.10f; e[1].rect[1] = 0.13f; e[1].rect[2] = 0.31f; e[1].rect[3] = 0.17f;
        e[1].priority = 5;
        WorldPark park;
        build_plan(e, 2, hand, &park, frame(), 8, &plan, &st);
        // The panel: Health's place cleared, EVE's pixels put back exactly where they were.
        bool restored = false;
        for (int i = 0; i < plan.copies; ++i)
            restored |= plan.copy[i].src[0] == 200 && plan.copy[i].src[1] == 260 && plan.copy[i].dstX == 200 &&
                        plan.copy[i].dstY == 260 && plan.copy[i].src[2] == 620 && plan.copy[i].src[3] == 340;
        check(restored && st.restored == 1, "the owner's pixels go back on the panel", st.restored, 1);
        // Health's copy: EVE's rectangle carved out at the same offset inside the strip copy.
        const auto& c = plan.copy[0];
        check(plan.postClears == 1 && st.carved == 1, "the owner is carved out of the moved copy", plan.postClears, 1);
        check(plan.postClear[0][0] == c.dstX + (200 - 80) && plan.postClear[0][1] == c.dstY + (260 - 100) &&
              plan.postClear[0][2] == c.dstX + (620 - 80) && plan.postClear[0][3] == c.dstY + (340 - 100),
              "carve lands on the owner's pixels in the copy", plan.postClear[0][0], c.dstX + 120);
        // Reverse: EVE moved, Health on the panel - nothing restored, nothing carved.
        e[0].anchor = kWindow; e[1].anchor = kWorld;
        build_plan(e, 2, hand, &park, frame(), 8, &plan, &st);
        check(st.restored == 0 && st.carved == 0 && plan.postClears == 0, "the owner moving needs no carve",
              st.carved + st.restored, 0);
    }
    {   // a piece on the panel with its own offset and scale gets its own quad, head-locked
        table(els, 10);
        els[6].offX = 0.1f; els[6].offY = -0.05f; els[6].scale = 2.0f;
        WorldPark park;
        auto f = frame();
        check(build_plan(els, 10, hand, &park, f, 8, &plan, &st), "placed piece builds a plan");
        const auto& q = plan.quad[1];
        const float mPerPx = f.winWidth / f.texW;
        const float cx = ((0.30f + 0.34f) * 0.5f - 0.5f) * f.winWidth + 0.1f;
        check(!q.local && std::fabs(q.pos[0] - cx) < 1e-3f, "offset on the panel plane", q.pos[0], cx);
        check(std::fabs(q.pos[2] + f.winDist) < 1e-6f, "at the panel's distance", q.pos[2], -f.winDist);
        check(std::fabs(q.widthM - 80 * mPerPx * 2.0f) < 1e-4f, "scaled", q.widthM, 80 * mPerPx * 2.0f);
    }
    {   // the HUD stretched over a taller capture: the panel and its pieces take the panel's own shape
        table(els, 10);
        els[6].scale = 2.0f;
        els[7].anchor = kWorld;
        WorldPark park;
        auto f = frame();
        f.winHeight = f.winWidth * 0.75f;
        build_plan(els, 10, hand, &park, f, 8, &plan, &st);
        check(std::fabs(plan.quad[0].heightM - f.winHeight) < 1e-6f, "the panel's height", plan.quad[0].heightM, f.winHeight);
        const auto& onPanel = plan.quad[1];
        const auto& onHand = plan.quad[2];
        check(std::fabs(onPanel.heightM / onPanel.widthM - 0.5f * 0.75f) < 1e-4f, "a placed piece", onPanel.heightM / onPanel.widthM, 0.375);
        check(std::fabs(onHand.heightM / onHand.widthM - 0.5f * 0.75f) < 1e-4f, "a piece in the world", onHand.heightM / onHand.widthM, 0.375);
        const float cy = -((0.30f + 0.32f) * 0.5f - 0.5f) * f.winHeight + f.winUp;
        check(std::fabs(onPanel.pos[1] - cy) < 1e-3f, "its place on the shorter panel", onPanel.pos[1], cy);
        check(build_screen_plan(&park, f, &plan) && std::fabs(plan.quad[0].heightM - f.winHeight) < 1e-6f, "a riding menu");
    }
    {   // state rows: an inactive row is neither moved nor carves anything
        table(els, 10);
        els[2].anchor = kWorld;
        els[2].active = false;
        WorldPark park;
        check(!build_plan(els, 10, hand, &park, frame(), 8, &plan, &st), "an inactive moved row is no plan");
        els[2].active = true;
        els[3].active = false;
        els[3].rect[0] = 0.0f; els[3].rect[1] = 0.0f; els[3].rect[2] = 1.0f; els[3].rect[3] = 1.0f;
        els[3].priority = -1; // the wheel: owns everything while it is open
        build_plan(els, 10, hand, &park, frame(), 8, &plan, &st);
        check(st.carved == 0, "a closed wheel carves nothing", st.carved, 0);
        els[3].active = true;
        build_plan(els, 10, hand, &park, frame(), 8, &plan, &st);
        check(st.carved == 1, "an open wheel owns what it covers", st.carved, 1);
    }
    {   // a piece made of columns (EVE: bar + gauge staircase): its own pixels only, both ways
        ElementCfg e[2];
        e[0].rect[0] = 0.10f; e[0].rect[1] = 0.10f; e[0].rect[2] = 0.30f; e[0].rect[3] = 0.20f;
        e[0].priority = 6;                                  // Health: a plain box
        e[1].rect[0] = 0.10f; e[1].rect[1] = 0.15f; e[1].rect[2] = 0.30f; e[1].rect[3] = 0.25f;
        e[1].priority = 5;                                  // EVE: two columns inside its box
        e[1].nParts = 2;
        const float p0[4] = {0.10f, 0.18f, 0.15f, 0.25f}, p1[4] = {0.15f, 0.15f, 0.30f, 0.20f};
        for (int k = 0; k < 4; ++k) { e[1].parts[0][k] = p0[k]; e[1].parts[1][k] = p1[k]; }
        e[1].anchor = kWorld;
        WorldPark park;
        build_plan(e, 2, hand, &park, frame(), 8, &plan, &st);
        check(plan.clears == 3, "the panel loses only the columns (+ the strip)", plan.clears, 3);
        // Its copy is the box; what is not a column is carved: above column 0 and below column 1.
        check(plan.postClears == 2, "the rest of its box is carved from the copy", plan.postClears, 2);
        const auto& c = plan.copy[0];
        check(plan.postClear[0][0] == c.dstX && plan.postClear[0][1] == c.dstY &&
              plan.postClear[0][2] == c.dstX + 100 && plan.postClear[0][3] == c.dstY + 60,
              "above the first column", plan.postClear[0][3], c.dstY + 60);
        check(plan.postClear[1][0] == c.dstX + 100 && plan.postClear[1][1] == c.dstY + 100 &&
              plan.postClear[1][2] == c.dstX + 400 && plan.postClear[1][3] == c.dstY + 200,
              "below the second column", plan.postClear[1][1], c.dstY + 100);
        // Health moved instead: the columns inside its box go back on the panel, not the box.
        e[1].anchor = kWindow; e[0].anchor = kWorld;
        build_plan(e, 2, hand, &park, frame(), 8, &plan, &st);
        int restores = 0;
        for (int i = 1; i < plan.copies; ++i) ++restores;
        check(restores == 2 && plan.postClears == 2, "each column it covers restored and carved", restores, 2);
    }
    {   // trims: cut from the moved copy, cleared from the panel with the box, shown nowhere
        ElementCfg e[1];
        e[0].rect[0] = 0.10f; e[0].rect[1] = 0.10f; e[0].rect[2] = 0.30f; e[0].rect[3] = 0.20f;
        e[0].nTrims = 1;
        const float t[4] = {0.10f, 0.18f, 0.12f, 0.30f}; // hangs below the box: clipped to it
        for (int k = 0; k < 4; ++k) e[0].trims[0][k] = t[k];
        e[0].anchor = kWorld;
        WorldPark park;
        build_plan(e, 1, hand, &park, frame(), 8, &plan, &st);
        const auto& c = plan.copy[0];
        check(plan.postClears == 1 && plan.postClear[0][0] == c.dstX && plan.postClear[0][1] == c.dstY + 160 &&
              plan.postClear[0][2] == c.dstX + 40 && plan.postClear[0][3] == c.dstY + 200,
              "the trim is cut from the copy, inside its box", plan.postClear[0][1], c.dstY + 160);
        check(plan.clear[0][0] == 200 && plan.clear[0][3] == 400, "the panel still loses the whole box",
              plan.clear[0][3], 400);
        e[0].anchor = kWindow;
        check(!build_plan(e, 1, hand, &park, frame(), 8, &plan, &st), "on the panel a trim does nothing");
    }
    {   // the hand dial: the ring posed at the dial, the name above it, the panel cleared
        const auto f = frame();
        const float ring[4] = {0.2870f, 0.2380f, 0.6818f, 0.7630f};
        const float name[4] = {0.3000f, 0.1850f, 0.6688f, 0.2380f};
        // The HUD stretched onto the capture: one pixel is pa times taller than wide.
        const float pa = static_cast<float>(f.texH) / static_cast<float>(f.texW) * (4.0f / 3.0f);
        const float centre[3] = {0.2f, 1.1f, -0.4f};
        float q[4];
        bvr::xrmath::quat_axis_angle(0, 1, 0, 0.6f, q); // turned and upright
        ElementCfg e[2];
        for (int k = 0; k < 4; ++k) { e[0].rect[k] = ring[k]; e[1].rect[k] = name[k]; }
        e[0].priority = e[1].priority = -1;
        dial_pose(ring, ring, f.texW, f.texH, centre, q, 0.35f, pa, &e[0]);
        dial_pose(ring, name, f.texW, f.texH, centre, q, 0.35f, pa, &e[1]);
        e[1].anchor = kOff; // a posed piece is shown whatever its panel anchor says
        WorldPark park;
        check(build_plan(e, 2, hand, &park, f, 8, &plan, &st), "the dial builds a plan");
        check(plan.quads == 3 && st.moved == 2, "the ring and the name each get a quad", plan.quads, 3);
        const auto& r = plan.quad[1];
        const auto& n = plan.quad[2];
        check(r.local && std::fabs(r.pos[0] - centre[0]) < 1e-5f && std::fabs(r.pos[1] - centre[1]) < 1e-5f &&
              std::fabs(r.pos[2] - centre[2]) < 1e-5f, "the ring is centred on the dial");
        check(std::fabs(r.widthM - 0.35f) < 0.003f, "the ring is the dial's width", r.widthM, 0.35);
        check(std::fabs(r.quat[1] - q[1]) < 1e-6f && std::fabs(r.quat[3] - q[3]) < 1e-6f, "the dial's orientation");
        const float u0[3] = {0, 1, 0};
        float up[3];
        bvr::xrmath::quat_rotate(q[0], q[1], q[2], q[3], u0, up);
        const float above = (n.pos[0] - r.pos[0]) * up[0] + (n.pos[1] - r.pos[1]) * up[1] + (n.pos[2] - r.pos[2]) * up[2];
        const float want =
            ((ring[1] + ring[3]) - (name[1] + name[3])) * 0.5f * f.texH * (0.35f / ((ring[2] - ring[0]) * f.texW)) / pa;
        check(std::fabs(above - want) < 1e-4f && above > r.heightM * 0.5f - 1e-4f,
              "the name sits above the ring, as drawn", above, want);
        // Round at the hand: the art's height-to-width, not the capture pixels'.
        const float artRatio = (ring[3] - ring[1]) * f.texH / pa / ((ring[2] - ring[0]) * f.texW);
        check(std::fabs(r.heightM / r.widthM - artRatio) < 1e-3f, "the ring keeps the art's shape, not the pixels'",
              r.heightM / r.widthM, artRatio);
        ElementCfg sq;
        dial_pose(ring, ring, f.texW, f.texH, centre, q, 0.35f, 0.0f, &sq);
        check(!sq.posed, "a pixel aspect of 0 refuses the pose");
        check(std::fabs(n.widthM / r.widthM - (name[2] - name[0]) / (ring[2] - ring[0])) < 0.01f,
              "the name keeps its size against the ring");
        check(plan.clears >= 2, "both leave the panel", plan.clears, 2);
    }
    {   // the spread: edge pieces join one quad per side, pushed out, turned to the eye; the centre stays
        ElementCfg e[4];
        const float r[4][4] = {{0.05f, 0.06f, 0.32f, 0.14f}, {0.04f, 0.12f, 0.32f, 0.19f},   // left, overlapping
                               {0.84f, 0.45f, 1.00f, 0.58f}, {0.46f, 0.46f, 0.52f, 0.56f}};  // right, centre
        for (int i = 0; i < 4; ++i) { e[i] = ElementCfg{}; for (int k = 0; k < 4; ++k) e[i].rect[k] = r[i][k]; }
        WorldPark park;
        auto f = frame();
        check(!build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.0f), "no spread, no plan");
        check(build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.3f), "spread builds a plan");
        check(plan.quads == 3, "window + one quad per side", plan.quads, 3);
        const auto& L = plan.quad[1];
        const auto& R = plan.quad[2];
        const float lcx = ((0.04f + 0.32f) * 0.5f - 0.5f) * f.winWidth - 0.3f;
        check(!L.local && std::fabs(L.pos[0] - lcx) < 2e-3f, "left pushed out", L.pos[0], lcx);
        check(R.pos[0] > 0.5f * f.winWidth, "right pushed out", R.pos[0], 0.5f * f.winWidth);
        check(L.rect[2] - L.rect[0] == 680 && L.rect[3] - L.rect[1] == 360, "left quad is the group's box plus its margin",
              L.rect[2] - L.rect[0], 680);
        check(L.rect[1] >= f.texH && plan.stripH >= 360, "group block in the strip", L.rect[1], f.texH);
        // Turned to the eye: the quad's +Z points from it toward the origin.
        const float z0[3] = {0, 0, 1};
        float zl[3], zr[3];
        bvr::xrmath::quat_rotate(L.quat[0], L.quat[1], L.quat[2], L.quat[3], z0, zl);
        bvr::xrmath::quat_rotate(R.quat[0], R.quat[1], R.quat[2], R.quat[3], z0, zr);
        check(zl[0] > 0.1f && zr[0] < -0.1f, "each side faces the eye", zl[0], 0.1);
        check(plan.postClears == 0, "group mates are not carved from each other", plan.postClears, 0);
        // Up and down: the top-left group goes up, the bottom-right one down, each by the spread.
        const float ly0 = L.pos[1], ry0 = R.pos[1];
        build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.3f, 0.2f);
        check(std::fabs(plan.quad[1].pos[1] - (ly0 + 0.2f)) < 1e-4f, "top group up", plan.quad[1].pos[1], ly0 + 0.2f);
        check(std::fabs(plan.quad[2].pos[1] - (ry0 - 0.2f)) < 1e-4f, "bottom group down", plan.quad[2].pos[1], ry0 - 0.2f);
        check(build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.0f, 0.2f) && plan.quads == 3,
              "the vertical spread alone builds the groups", plan.quads, 3);
        // A centre piece with priority over a group piece still loses the overlap to the group:
        // nothing put back on the panel, nothing carved from the group's block.
        e[3].rect[0] = 0.30f; e[3].rect[1] = 0.10f; e[3].rect[2] = 0.60f; e[3].rect[3] = 0.30f;
        e[3].priority = -5;
        build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.3f);
        check(plan.postClears == 0 && st.restored == 0 && st.carved == 0, "the group owns its overlap",
              plan.postClears + st.restored, 0);
        // A piece the player moved keeps its own place and quad.
        e[2].offX = 0.05f;
        build_plan(e, 4, hand, &park, f, 8, &plan, &st, 0.3f);
        check(plan.quads == 3, "moved piece: window + left group + its own", plan.quads, 3);
    }
    {   // a riding menu in the world: one quad, the whole capture, parked once
        WorldPark park;
        auto f = frame();
        check(build_screen_plan(&park, f, &plan) && plan.quads == 1 && plan.quad[0].local &&
              plan.quad[0].rect[2] == f.texW && plan.quad[0].rect[3] == f.texH && plan.clears == 0,
              "screen plan is the whole capture, world-locked");
    }

    {   // #203: a panel row with overGroups owns its overlap with a hand group by priority
        auto put_back = [&](bool over) {
            table(els, 10);
            els[1].anchor = kHandL; // EVE: 100..180 x 100..140, on a hand
            els[1].priority = 5;
            els[2].rect[0] = 0.06f; els[2].rect[1] = 0.06f; // the needles: overlap EVE, stay on the panel
            els[2].priority = 4;
            els[2].overGroups = over;
            WorldPark park;
            build_plan(els, 10, hand, &park, frame(), 8, &plan, &st);
            int back = 0; // copies inside the capture: an overlap put back on the panel
            for (int i = 0; i < plan.copies; ++i) back += plan.copy[i].dstY < 2000;
            return back * 10 + plan.postClears;
        };
        check(put_back(false) == 0, "a hand group keeps its overlap by default", put_back(false), 0);
        check(put_back(true) == 11, "overGroups: put back on the panel, carved from the hand", put_back(true), 11);
    }
    {   // the needle meter with the spread on: whole in the left group with health, to its own right edge
        auto group_width = [&](bool over) {
            ElementCfg e[2] = {};
            const float r[2][4] = {{0.05f, 0.06f, 0.32f, 0.14f}, {0.10000f, 0.16944f, 0.49271f, 0.28472f}};
            for (int i = 0; i < 2; ++i) for (int k = 0; k < 4; ++k) e[i].rect[k] = r[i][k];
            e[1].overGroups = over;
            WorldPark park;
            build_plan(e, 2, hand, &park, frame(), 8, &plan, &st, 0.3f);
            return plan.quads == 2 ? static_cast<int>(plan.quad[1].rect[2] - plan.quad[1].rect[0]) : -1;
        };
        const int whole = group_width(true), padded = group_width(false);
        check(std::abs(whole - 945) <= 2, "the meter rides whole in the left group, no margin", whole, 945);
        check(std::abs(padded - 1005) <= 2, "any other row brings the margin", padded, 1005);
    }
    {   // nothing the movie draws is cut, whichever two are up and wherever the pieces are
        int cutBefore = 0;
        for (int hands = 0; hands < 2; ++hands)
            for (int a = 0; a < kArtCount; ++a)
                for (int b = a; b < kArtCount; ++b) {
                    if (a != b && kArt[a].slot == kArt[b].slot) continue;
                    const int c = cut_element(a, b, hands != 0, true);
                    char what[160];
                    snprintf(what, sizeof what, "%s with %s, %s: the %s is cut", kArt[a].name, kArt[b].name,
                             hands ? "on the hands" : "spread out", c < 0 ? "-" : kArt[c].name);
                    check(c < 0, what, c, -1);
                    cutBefore += cut_element(a, b, hands != 0, false) >= 0;
                }
        check(cutBefore > 0, "the table alone does cut some: the check can fail", cutBefore, 1);
        printf("  %d elements in pairs; %d pairs cut when the rows do not follow the movie\n", kArtCount, cutBefore);
    }
    {   // a piece the game raised for subtitles is not pushed back down onto them by the spread
        ElementCfg els[1];
        int ammo = 0;
        while (!is(ammo, "ammo")) ++ammo;
        for (int k = 0; k < 4; ++k) els[0].rect[k] = els[0].cut[k] = kArt[ammo].box[k];
        auto bottom = [&](float lift) {
            els[0].lift = lift;
            vr::HudElementPlan plan;
            PlanStats st;
            WorldPark park;
            const vr::HudElementFrame f = frame();
            build_plan(els, 1, hand, &park, f, 8, &plan, &st, 0.1f, 0.1f);
            const vr::HudElementQuad& q = plan.quad[1];
            return f.winUp + f.winHeight * 0.5f - q.pos[1]; // metres below the panel's top edge
        };
        const vr::HudElementFrame f = frame();
        check(std::fabs(bottom(0.0f) - bottom(0.15f) - 0.15f * f.winHeight - 0.1f) < 0.002f, "raised: up by the lift, and no push down",
              bottom(0.0f) - bottom(0.15f), 0.15f * f.winHeight + 0.1f);
        els[0].liftForRoom = true; // raised by the mod for the area name: the player sees it stay where it was
        check(std::fabs(bottom(0.0f) - bottom(0.15f)) < 0.002f, "raised for room: shown at its resting place", bottom(0.0f) - bottom(0.15f), 0);
    }
    printf("hud-elements: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
