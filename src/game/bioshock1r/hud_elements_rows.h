#pragma once
// The HUD's pieces: where the movie draws each one, and what it draws now. Pure data and arithmetic, so the host tests
// (tools\tests\hud-elements-tests.cpp) run the shipped table. hud_elements.cpp reads the movie and feeds the planner.

#include "hud_elements_plan.h"

namespace bvr::b1r::hudel {

// The pieces, normalised to the HUD capture (y down), in menu_model.h's
// BVR_HUD_PIECES order. Derived from the movie the game plays in VR -
// HUDRadial.swf, the pad HUD (the screens log names it; HUDPC.swf is the mouse
// one) - not measured in a capture yet: its root placements in the 16:9 branch
// of SetRes (centerBox +160, rightBox +320 on a 1280x720 stage) and FFDec
// renders of the clips with their imported art (tools\flash-decode.py, then
// the movie merged with sharedlibrary.swf). They assume the stage fills the
// capture; F10 > HUD & Menus > Element rectangles > Dump the HUD checks that.
// ENGINE_NOTES "The HUD's pieces" has each one's clip and ActionScript.
//
// `priority`: the lower number owns an overlap (hud_elements_plan.h). `state`:
// rows that exist only in a game state - the ammo holder and the plasmid gear
// share one slot and SetActiveHands shows one or the other; the wheel is the
// HandsIcons radial, live while a bumper is held.
enum RowState { kAlways, kWeaponInHand, kPlasmidInHand, kWheelOpen, kNeedleMeter, kSubtitles, kHint, kPickups, kRadio, kEscort, kTimer };
struct Row {
    const char* key; float rect[4]; int priority; RowState state;
    const float (*parts)[4] = nullptr; int nParts = 0; // columns, for a piece that is not a rectangle
    const float (*trims)[4] = nullptr; int nTrims = 0; // cut off when it moves (ElementCfg::trims)
    float cut[4] = {}; // ElementCfg::cut: the drawn box at its largest, measured in HUD dumps
};

// Health's gauge, flush at the bottom when it moves: its lower-left tooth and
// the tail of its ring curling down at the right hang below the ring (they sit
// behind the EVE gauge where the game draws them). One-pixel columns, each
// trimmed from just below the gauge's own edge in that column (the 8x trace's
// lowest drawn run), so the cut follows the ring. Stage px, normalised.
inline constexpr float kHealthTrims[][4] = {
    {72.0f / 1280, 86.000f / 720, 73.0f / 1280, 100.0f / 720},  // the lower-left tooth ...
    {73.0f / 1280, 84.625f / 720, 74.0f / 1280, 100.0f / 720},
    {74.0f / 1280, 83.625f / 720, 75.0f / 1280, 100.0f / 720},
    {75.0f / 1280, 82.500f / 720, 76.0f / 1280, 100.0f / 720},
    {76.0f / 1280, 81.500f / 720, 77.0f / 1280, 100.0f / 720},
    {77.0f / 1280, 80.250f / 720, 78.0f / 1280, 100.0f / 720},
    {78.0f / 1280, 80.500f / 720, 81.0f / 1280, 100.0f / 720},
    {81.0f / 1280, 78.875f / 720, 82.0f / 1280, 100.0f / 720},
    {82.0f / 1280, 83.375f / 720, 83.0f / 1280, 100.0f / 720},
    {83.0f / 1280, 85.750f / 720, 84.0f / 1280, 100.0f / 720},
    {84.0f / 1280, 87.500f / 720, 85.0f / 1280, 100.0f / 720},
    {85.0f / 1280, 88.250f / 720, 86.0f / 1280, 100.0f / 720},
    {86.0f / 1280, 90.250f / 720, 87.0f / 1280, 100.0f / 720},
    {109.0f / 1280, 94.000f / 720, 110.0f / 1280, 100.0f / 720}, // ... the ring's tail
    {110.0f / 1280, 93.500f / 720, 111.0f / 1280, 100.0f / 720},
    {111.0f / 1280, 92.750f / 720, 112.0f / 1280, 100.0f / 720},
    {112.0f / 1280, 90.850f / 720, 113.0f / 1280, 100.0f / 720},
    {113.0f / 1280, 90.825f / 720, 114.0f / 1280, 100.0f / 720},
    {114.0f / 1280, 90.650f / 720, 118.0f / 1280, 100.0f / 720}, // flush with the box's bottom
    // Under the red bar (its frame ends at y 87): the top edge of the EVE bar's frame,
    // which the headset's dump showed as a sliver along the bottom of the moved piece.
    {118.0f / 1280, 90.650f / 720, 416.0f / 1280, 100.0f / 720},
};
constexpr int kHealthTrimCount = static_cast<int>(sizeof kHealthTrims / sizeof kHealthTrims[0]);

// EVE: its bar, plus its hypo gauge - the lower half of HUD_HealthEve_Cover,
// ONE shape with one bitmap fill whose two gears interlock with the first-aid
// gauge above, so no draw separates them. The cut is a SEAM traced on the
// merged HUDRadial at 8x (stage px; ENGINE_NOTES "The pieces rendered whole"):
// the cheapest left-to-right path through the transparent gap between the two
// gears (cost = coverage, never through either disc, held under the first-aid
// ring where it runs along the top of the EVE drop box). It crosses drawn art
// for 63 of 544 eighth-columns, only where the rims touch. Above it is first
// aid, below it EVE; the bar's clip (from x 111, drawn over the gauge) is EVE.
// These one-pixel columns hold every EVE pixel below the seam; 113 of 580,044
// first-aid eighth-pixels fall inside them. EVE owns them over Health (priority).
//
// The bars grow with the maximum (setBioAmmoBar / setHealthBar: BGMid._width =
// start width * max/100, the end cap follows), so the bar part runs to x 760.
inline constexpr float kEveParts[][4] = {
    {0.04375f, 0.14878f, 0.04453f, 0.15104f}, // x 56..57 y 107.125..108.750
    {0.04453f, 0.14809f, 0.04531f, 0.16667f}, // x 57..58 y 106.625..120.000
    {0.04531f, 0.13542f, 0.04609f, 0.16667f}, // x 58..59 y 97.500..120.000
    {0.04609f, 0.13437f, 0.04688f, 0.16684f}, // x 59..60 y 96.750..120.125
    {0.04688f, 0.13437f, 0.04766f, 0.16719f}, // x 60..61 y 96.750..120.375
    {0.04766f, 0.13420f, 0.04922f, 0.16736f}, // x 61..63 y 96.625..120.500
    {0.04922f, 0.13368f, 0.05000f, 0.17969f}, // x 63..64 y 96.250..129.375
    {0.05000f, 0.13351f, 0.05078f, 0.17986f}, // x 64..65 y 96.125..129.500
    {0.05078f, 0.12274f, 0.05156f, 0.17969f}, // x 65..66 y 88.375..129.375
    {0.05156f, 0.12240f, 0.05312f, 0.17917f}, // x 66..68 y 88.125..129.000
    {0.05312f, 0.12309f, 0.05391f, 0.17899f}, // x 68..69 y 88.625..128.875
    {0.05391f, 0.12378f, 0.05469f, 0.17847f}, // x 69..70 y 89.125..128.500
    {0.05469f, 0.12448f, 0.05547f, 0.17847f}, // x 70..71 y 89.625..128.500
    {0.05547f, 0.12517f, 0.05625f, 0.17986f}, // x 71..72 y 90.125..129.500
    {0.05625f, 0.12587f, 0.05703f, 0.18576f}, // x 72..73 y 90.625..133.750
    {0.05703f, 0.12934f, 0.05781f, 0.18802f}, // x 73..74 y 93.125..135.375
    {0.05781f, 0.13056f, 0.05859f, 0.18802f}, // x 74..75 y 94.000..135.375
    {0.05859f, 0.13003f, 0.05937f, 0.18681f}, // x 75..76 y 93.625..134.500
    {0.05937f, 0.12934f, 0.06016f, 0.18559f}, // x 76..77 y 93.125..133.625
    {0.06016f, 0.12882f, 0.06094f, 0.18472f}, // x 77..78 y 92.750..133.000
    {0.06094f, 0.12865f, 0.06172f, 0.18333f}, // x 78..79 y 92.625..132.000
    {0.06172f, 0.12691f, 0.06250f, 0.18385f}, // x 79..80 y 91.375..132.375
    {0.06250f, 0.12639f, 0.06328f, 0.18628f}, // x 80..81 y 91.000..134.125
    {0.06328f, 0.12622f, 0.06406f, 0.18872f}, // x 81..82 y 90.875..135.875
    {0.06406f, 0.12604f, 0.06484f, 0.19097f}, // x 82..83 y 90.750..137.500
    {0.06484f, 0.12743f, 0.06641f, 0.19167f}, // x 83..85 y 91.750..138.000
    {0.06641f, 0.12743f, 0.06719f, 0.19028f}, // x 85..86 y 91.750..137.000
    {0.06719f, 0.12760f, 0.06797f, 0.18819f}, // x 86..87 y 91.875..135.500
    {0.06797f, 0.12795f, 0.06875f, 0.18576f}, // x 87..88 y 92.125..133.750
    {0.06875f, 0.12795f, 0.06953f, 0.18385f}, // x 88..89 y 92.125..132.375
    {0.06953f, 0.12882f, 0.07031f, 0.18455f}, // x 89..90 y 92.750..132.875
    {0.07031f, 0.12934f, 0.07109f, 0.18576f}, // x 90..91 y 93.125..133.750
    {0.07109f, 0.13003f, 0.07187f, 0.18715f}, // x 91..92 y 93.625..134.750
    {0.07187f, 0.13073f, 0.07266f, 0.18837f}, // x 92..93 y 94.125..135.625
    {0.07266f, 0.13142f, 0.07344f, 0.18958f}, // x 93..94 y 94.625..136.500
    {0.07344f, 0.13212f, 0.07422f, 0.19028f}, // x 94..95 y 95.125..137.000
    {0.07422f, 0.13247f, 0.07500f, 0.19045f}, // x 95..96 y 95.375..137.125
    {0.07500f, 0.13299f, 0.07578f, 0.18472f}, // x 96..97 y 95.750..133.000
    {0.07578f, 0.13351f, 0.07656f, 0.17795f}, // x 97..98 y 96.125..128.125
    {0.07656f, 0.13247f, 0.07734f, 0.17847f}, // x 98..99 y 95.375..128.500
    {0.07734f, 0.13229f, 0.07812f, 0.17865f}, // x 99..100 y 95.250..128.625
    {0.07812f, 0.13229f, 0.07969f, 0.17917f}, // x 100..102 y 95.250..129.000
    {0.07969f, 0.13247f, 0.08047f, 0.17969f}, // x 102..103 y 95.375..129.375
    {0.08047f, 0.13351f, 0.08125f, 0.17969f}, // x 103..104 y 96.125..129.375
    {0.08125f, 0.13351f, 0.08203f, 0.17917f}, // x 104..105 y 96.125..129.000
    {0.08203f, 0.13281f, 0.08359f, 0.17014f}, // x 105..107 y 95.625..122.500
    {0.08359f, 0.13212f, 0.08438f, 0.17014f}, // x 107..108 y 95.125..122.500
    {0.08438f, 0.13142f, 0.08594f, 0.17014f}, // x 108..110 y 94.625..122.500
    {0.08594f, 0.13542f, 0.08672f, 0.17014f}, // x 110..111 y 97.500..122.500
    {0.08672f, 0.13333f, 0.08984f, 0.17014f}, // x 111..115 y 96.000..122.500
    {0.08984f, 0.13316f, 0.59375f, 0.16892f}, // x 115..760 y 95.875..121.625: the bar, any maximum
};
constexpr int kEveCount = static_cast<int>(sizeof kEveParts / sizeof kEveParts[0]);

// Pixels of the 4:3 layout, 960 wide (not the movie's 1280 stage).
inline constexpr float kNeedleParts[][4] = {
    {106.0f / 960, 139.0f / 720, 200.0f / 960, 205.0f / 720},
    {200.0f / 960, 122.0f / 720, 473.0f / 960, 205.0f / 720},
};

// The stick's icon in front of SELECT WEAPON is 0.345..0.385 x 0.750..0.803 and has no name in the movie to hide it by. It
// starts above the end of the lowest slot (0.443..0.530, down to 0.752), so the ring and the button line part in columns.
inline constexpr float kWheelParts[][4] = {{0.2870f, 0.2380f, 0.4000f, 0.7470f}, {0.4000f, 0.2380f, 0.6818f, 0.7630f}};
inline constexpr float kWheelLabelParts[][4] = {{0.3350f, 0.7470f, 0.4000f, 0.8120f}, {0.4000f, 0.7660f, 0.6350f, 0.8120f}};

inline constexpr Row kRows[] = {
    // The bars end where the movie's own clips do at their longest (healthBar 55..413,
    // bioAmmoBar 111..400 across every frame): x 0.325. The first headset run had them to
    // 0.594, so a bar on a hand sat in a strip that was mostly empty.
    {"Health",    {0.05596f, 0.06389f, 0.32500f, 0.13733f}, 6, kAlways, nullptr, 0, kHealthTrims, kHealthTrimCount}, // red bar + first-aid gauge
    {"Eve",       {0.04375f, 0.12240f, 0.32500f, 0.19167f}, 5, kAlways, kEveParts, kEveCount}, // bioAmmoBar + EVE gauge
    {"Reticle",   {0.462f, 0.460f, 0.518f, 0.557f}, 0,  kAlways},        // centerBox.ReticleHolder (596..660 x 334..398)
    {"Target",    {0.360f, 0.280f, 0.640f, 0.450f}, 2,  kAlways},        // EnemyType, FrozenHealth
    {"Prompt",    {0.525f, 0.300f, 0.850f, 0.620f}, 1,  kAlways},        // centerBox.focusArea, ReRoll
    // Their right end is the name's: apply_live takes it from the movie.
    {"Ammo",      {0.035f, 0.760f, 0.380f, 0.935f}, 7,  kWeaponInHand, nullptr, 0, nullptr, 0,
                  {0.036f, 0.753f, 0.459f, 0.955f}},                     // ammoScrollBar, its gear on any of three kinds
    {"Plasmid",   {0.035f, 0.760f, 0.380f, 0.935f}, 7,  kPlasmidInHand, nullptr, 0, nullptr, 0,
                  {0.076f, 0.845f, 0.383f, 0.942f}},                     // CurrentAbilityName (frame 2)
    // The wheel in three parts, measured on a headset dump of the open weapon wheel
    // (dumps\hud-20261016-014647, 1792x1920): the items span 0.295..0.674 x 0.248..0.753
    // around the wheel's centre (0.4844, 0.5005) - NOT where the 16:9 renders put it, which
    // is why the ring was off-centre at the hand and cut on the left. The ring's box is
    // centred on that centre, so the hand is the wheel's middle; the name (0.198..0.233)
    // sits above it, the button line (0.775..0.803) below. Each owns its rectangle while the
    // wheel is up (the game is paused, nothing else shows there).
    {"Wheel",     {0.2870f, 0.2380f, 0.6818f, 0.7630f}, -1, kWheelOpen, kWheelParts, 2},  // HandsIcons radials (the ring)
    {"WheelName", {0.2480f, 0.1850f, 0.7270f, 0.2380f}, -1, kWheelOpen},  // the highlighted item's name, the French camera the longest
    {"WheelLabel",{0.3350f, 0.7470f, 0.6350f, 0.8120f}, -1, kWheelOpen, kWheelLabelParts, 2}, // SELECT WEAPON / SELECT PLASMID
    // The text fields are x 0.150..0.847, centred on kTextCentre; a full line fills them.
    {"Subtitles", {0.176f, 0.775f, 0.822f, 0.940f}, 3,  kSubtitles, nullptr, 0, nullptr, 0,
                  {0.146f, 0.783f, 0.852f, 0.945f}},                     // subtitleTextHolder, AreaNameMovie
    {"Tutorial",  {0.176f, 0.650f, 0.822f, 0.755f}, 4,  kHint, nullptr, 0, nullptr, 0,
                  {0.146f, 0.645f, 0.852f, 0.755f}},                     // trainingTextHolder
    // Measured in HUD dumps: the goal's box is 0.565..0.989 x 0.008..0.152. The pickup lines are centred at 0.71 in a field from 0.40, up to six down to y 0.37: too wide for the
    // right group, so their centre keeps them on the panel (edge_side).
    {"Objective", {0.560f, 0.000f, 1.000f, 0.130f}, 8,  kAlways, nullptr, 0, nullptr, 0,
                  {0.555f, 0.000f, 1.000f, 0.160f}},                     // chatBoxMovie.importantTextHolder
    {"Messages",  {0.400f, 0.130f, 1.000f, 0.250f}, 9,  kPickups},       // chatBoxMovie.ChatMovie0-5
    // Dollars 0.832..0.939 x 0.437..0.549, ADAM from x 0.798.
    {"Money",     {0.840f, 0.455f, 1.000f, 0.580f}, 10, kAlways, nullptr, 0, nullptr, 0,
                  {0.790f, 0.433f, 0.945f, 0.556f}},                     // rightBox.CreditCount, AdamCount
    // The radio is 0.801..1 x 0.726..0.923; a diary's title reaches x 0.760, y 0.945. The speaker's photo slides in from
    // below the screen: down to its edge, or the photo's lower part stood on the panel by itself for 0.2 s.
    {"AudioLog",  {0.800f, 0.700f, 1.000f, 0.930f}, 11, kRadio, nullptr, 0, nullptr, 0,
                  {0.745f, 0.722f, 1.000f, 1.000f}},                     // rightBox.logHolder
    {"Escort",    {0.045f, 0.195f, 0.315f, 0.285f}, 12, kEscort, nullptr, 0, nullptr, 0,
                  {0.060f, 0.222f, 0.418f, 0.314f}},                     // GathererHealth, 0.065..0.412 x 0.228..0.308
    {"Timers",    {0.030f, 0.440f, 0.320f, 0.690f}, 13, kTimer, nullptr, 0, nullptr, 0,
                  {0.040f, 0.430f, 0.200f, 0.545f}},                     // flipTimer, 0.051..0.194 x 0.439..0.532
    // #203: NeedleHolder (HUDPC.swf, placed at 289,154 on the 1280x720 stage): the title text, the four vials
    // (AH_Coin_Unlit at half scale, 60 px) and the plate, 106..471 x 122..203, two pixels spare at the sides.
    // Below the EVE bar (it ends at y 121.6) but inside the EVE box, whose copy took the top of the meter onto the
    // watch. A lower number than Health and EVE owns that overlap; only while the fight shows it, as Escort (the
    // Little Sister's health) is drawn in the same place.
    // Two columns: the EVE gauge's cog runs down to y 138 and its spikes past x 115 (seen in the simulator), so left of
    // x 200 the meter starts below it (the vials at 143); the title (centred, about 214..364) takes the rest from y 122.
    // The box starts left of the first vial, so its centre joins health and EVE in the left group (edge_side).
    {"Needles",   {0.10000f, 0.16944f, 0.49271f, 0.28472f}, 4, kNeedleMeter, kNeedleParts, 2}, // NeedleHolder.NeedleMeter
};
constexpr int kCount = static_cast<int>(sizeof kRows / sizeof kRows[0]);

// Drawn beside the pieces, with no F10 row of their own: the "new diary" boxes on the panel, the challenge rooms' timer,
// which sits under the bars and goes with them, and the choice at a Little Sister, which the prompt's lower edge cut.
enum Extra { kNewDiary, kChallengeTimer, kChoice, kExtras };
inline constexpr float kExtraRect[kExtras][4] = {{0.765f, 0.300f, 0.938f, 0.505f}, {0.085f, 0.150f, 0.400f, 0.226f},
                                                {0.325f, 0.460f, 0.795f, 0.660f}};
constexpr int kPlanned = kCount + kExtras;

constexpr float kStageW = 960.0f, kStageH = 720.0f; // the movie's pixels in the 4:3 layout
constexpr float kTextCentre = 0.4985f;              // the hint and subtitle fields' middle
constexpr float kTextPad = 0.012f;                  // the letters' shadow and a pixel or two
// Two full lines. A third ends at 0.741, level with the radio's top edge, but it is the centred rest of the text: it would
// have to fill nine tenths of the field to reach the radio.
constexpr float kHintBottom = 0.722f;
constexpr float kSubtitleBottom = 0.922f;
// The area name with all of its dark backing. It reaches under the ammo, the plasmid and the radio, so those are raised
// while it shows (hud_elements.cpp).
inline constexpr float kAreaCut[4] = {0.165f, 0.803f, 0.805f, 1.000f};

// What the movie shows now, read from its own clips each time it steps (hud_elements.cpp). Not `known`: the rows stand
// where the table has them.
struct Live {
    bool known = false;
    float lift = 0.0f;      // how far the ammo, the plasmid and the radio are raised, of the height: by the game for subtitles ...
    bool liftForArea = false; // ... or by the mod for the area name
    bool subtitles = false, areaName = false, hint = false, pickups = false, radio = false, escort = false, timer = false;
    bool newDiary = false, challengeTimer = false;
    bool choice = false;    // harvest or rescue
    bool ammo = false;      // the ammo stands in the slot, not the plasmid
    float subtitleW = 0.0f, hintW = 0.0f, ammoW = 0.0f, plasmidW = 0.0f; // movie pixels
};

// A clip kept off the screen while a wheel is up. The movie's own hiding stands, and a new movie starts with its own state.
struct ClipOffWheel {
    const void* movie = nullptr; // the one it is hidden in
    // What to set the clip's _visible to now: 0 or 1, -1 to leave it.
    int step(const void* m, bool wheelUp, bool visible) {
        const bool hidden = movie == m && movie;
        if (wheelUp) {
            if (!visible) return -1;
            movie = m;
            return 0;
        }
        movie = nullptr;
        return hidden && !visible ? 1 : -1;
    }
};

// Row `i`'s cut box and whether it exists, from the movie. An edited rectangle (F10, hud-elements.ini) stands alone.
inline void apply_live(const Live& m, int i, ElementCfg* e) {
    const Row& row = kRows[i];
    bool edited = false;
    for (int k = 0; k < 4; ++k) edited |= e->rect[k] != row.rect[k];
    if (!edited)
        for (int k = 0; k < 4; ++k) e->cut[k] = e->room[k] = row.cut[k];
    e->held = e->anchor == kThing; // also while it is on the panel
    if (!m.known) return;
    if (e->held && m.choice) e->anchor = kWindow; // stands on both sides of the view, so it stays there
    auto text = [&](float w, float bottom) {
        e->text = true;
        e->cut[0] = kTextCentre - w / kStageW * 0.5f - kTextPad;
        e->cut[1] = row.cut[1];
        e->cut[2] = kTextCentre + w / kStageW * 0.5f + kTextPad;
        e->cut[3] = bottom;
    };
    switch (row.state) {
        case kWheelOpen: // a long name starts inside the health group's margin, and the top of its first letter went with that
            e->overGroups |= !strcmp(row.key, "WheelName");
            break;
        case kWeaponInHand:
            e->active = m.ammo;
            e->lift = m.lift;
            e->liftForRoom = m.liftForArea;
            if (!edited && m.ammoW > 0.0f) e->cut[2] = std::fmax(0.303f, 0.159f + m.ammoW / kStageW) + kTextPad;
            if (e->cut[2] > 0.335f && !edited) { // right of the rings only the name, under the wheel's button line
                const float columns[2][4] = {{0.0f, 0.0f, 0.335f, 1.0f}, {0.335f, 0.812f - m.lift, 1.0f, 1.0f}};
                e->nParts = 2;
                for (int j = 0; j < 2; ++j)
                    for (int k = 0; k < 4; ++k) e->parts[j][k] = columns[j][k];
            }
            break;
        case kPlasmidInHand:
            e->active = !m.ammo;
            e->lift = m.lift;
            e->liftForRoom = m.liftForArea;
            if (!edited && m.plasmidW > 0.0f) e->cut[2] = std::fmax(0.258f, 0.147f + m.plasmidW / kStageW) + kTextPad;
            break;
        case kPickups:
            if (m.pickups && e->anchor == kWindow && !is_moved(*e)) {
                const float lines[4] = {0.480f, 0.180f, 0.945f, 0.375f}; // six of the widest
                e->text = true;
                for (int k = 0; k < 4; ++k) e->cut[k] = lines[k];
            }
            break;
        case kRadio:
            e->active = m.radio;
            e->lift = m.lift;
            e->liftForRoom = m.liftForArea;
            // Raised over a text: only what is right of the text's field reaches lower than the diary's title.
            if (!edited && m.lift > 0.0f) {
                const float columns[2][4] = {{0.745f, 0.0f, 0.857f, 0.948f - m.lift}, {0.857f, 0.0f, 1.0f, 1.0f}};
                e->nParts = 2;
                for (int j = 0; j < 2; ++j)
                    for (int k = 0; k < 4; ++k) e->parts[j][k] = columns[j][k];
                // Still from the screen's edge. Not on a hand: a box that grows with a subtitle would move the radio there.
                if (!m.liftForArea && e->anchor == kWindow) e->cut[3] = 1.0f + m.lift;
            }
            break;
        case kEscort: e->active = m.escort; break;
        case kTimer: e->active = m.timer; break;
        case kSubtitles:
            e->active = m.subtitles || m.areaName;
            if (m.subtitles && e->anchor == kWindow && !is_moved(*e)) text(m.subtitleW, kSubtitleBottom);
            else if (m.areaName && !m.subtitles && !edited)
                for (int k = 0; k < 4; ++k) e->cut[k] = kAreaCut[k];
            break;
        case kHint:
            e->active = m.hint;
            if (m.hint && e->anchor == kWindow && !is_moved(*e)) text(m.hintW, kHintBottom);
            break;
        default: break;
    }
}
inline void extra_row(const Live& m, int x, ElementCfg* e) {
    for (int k = 0; k < 4; ++k) e->rect[k] = e->cut[k] = kExtraRect[x][k];
    e->priority = 14;
    e->active = m.known && (x == kNewDiary ? m.newDiary : x == kChoice ? m.choice : m.challengeTimer);
    e->text = x != kChallengeTimer;
}
// The movie shows the ammo or the plasmid by the last SetActiveHands it got. Every hands actor sends it, the second hands
// too, and a leftover of theirs in a save: a plasmid's name stood in the slot with a gun out. The movie then took the gun
// for put away, and a weapon wheel hid the slot until the next shot. True = the ammo has to be asked for.
inline bool ammo_row_lost(bool toldPlasmid, bool gunInGameHands) { return toldPlasmid && gunInGameHands; }

// What of its rectangle the prompt takes along to the thing. The pickup lines, the "new diary" box, the ADAM count and the
// dollars reach into it: on the panel that is no matter, but away from it they were cut in two. Columns, as build_plan needs.
inline void prompt_parts(bool newDiary, ElementCfg* e) {
    const float x = newDiary ? 0.765f : 0.790f;
    const float parts[][4] = {
        {0.525f, 0.300f, 0.700f, 0.620f}, // with an open container's button line on top, "close" to 0.690
        {0.700f, 0.335f, x, 0.620f},
        {x, newDiary ? 0.555f : 0.335f, 0.830f, newDiary ? 0.620f : 0.430f}, // the name and the buttons
        {x, 0.555f, 0.830f, 0.620f},                                         // search again
    };
    e->nParts = newDiary ? 3 : 4;
    for (int j = 0; j < e->nParts; ++j)
        for (int k = 0; k < 4; ++k) e->parts[j][k] = parts[j][k];
}
static_assert(kPlanned <= kMaxRows, "the planner's row limit");

} // namespace bvr::b1r::hudel
