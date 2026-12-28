#include "hud_elements.h"
#include "hud_elements_plan.h"
#include "menu_logo.h"
#include "menu_scene.h"
#include "menu_theme.h"
#include "dial_input.h"
#include "screens.h"
#include "script_call.h"
#include "wheel_state.h"
#include "core/gfx/cube_snapshot.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "core/vr/controller_models.h"
#include "core/vr/openxr_runtime.h"

#include <windows.h>
#include <d3d11.h>
#include <imgui.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <limits>
#include <cstring>
#include <string>
#include <vector>

namespace bvr::b1r::hud_elements {
namespace {
using S = menu::Setting;

// The pieces, normalised to the HUD capture (y down), in menu_model.h's
// BVR_HUD_PIECES order. Derived from the movie the game plays in VR -
// HUDRadial.swf, the pad HUD (the screens log names it; HUDPC.swf is the mouse
// one) - not measured in a capture yet: its root placements in the 16:9 branch
// of SetRes (centerBox +160, rightBox +320 on a 1280x720 stage) and FFDec
// renders of the clips with their imported art (tools\flash-decode.py, then
// the movie merged with sharedlibrary.swf). They assume the stage fills the
// capture; F10 > HUD > Element rectangles > Dump the HUD checks that.
// ENGINE_NOTES "The HUD's pieces" has each one's clip and ActionScript.
//
// `priority`: the lower number owns an overlap (hud_elements_plan.h). `state`:
// rows that exist only in a game state - the ammo holder and the plasmid gear
// share one slot and SetActiveHands shows one or the other; the wheel is the
// HandsIcons radial, live while a bumper is held.
enum RowState { kAlways, kWeaponInHand, kPlasmidInHand, kWheelOpen, kNeedleMeter };
struct Row {
    const char* key; float rect[4]; int priority; RowState state;
    const float (*parts)[4] = nullptr; int nParts = 0; // columns, for a piece that is not a rectangle
    const float (*trims)[4] = nullptr; int nTrims = 0; // cut off when it moves (hudel::ElementCfg::trims)
};

// Health's gauge, flush at the bottom when it moves: its lower-left tooth and
// the tail of its ring curling down at the right hang below the ring (they sit
// behind the EVE gauge where the game draws them). One-pixel columns, each
// trimmed from just below the gauge's own edge in that column (the 8x trace's
// lowest drawn run), so the cut follows the ring. Stage px, normalised.
const float kHealthTrims[][4] = {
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
const float kEveParts[][4] = {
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
const float kNeedleParts[][4] = {
    {106.0f / 960, 139.0f / 720, 200.0f / 960, 205.0f / 720},
    {200.0f / 960, 122.0f / 720, 473.0f / 960, 205.0f / 720},
};

const Row kRows[] = {
    // The bars end where the movie's own clips do at their longest (healthBar 55..413,
    // bioAmmoBar 111..400 across every frame): x 0.325. The first headset run had them to
    // 0.594, so a bar on a hand sat in a strip that was mostly empty.
    {"Health",    {0.05596f, 0.06389f, 0.32500f, 0.13733f}, 6, kAlways, nullptr, 0, kHealthTrims, kHealthTrimCount}, // red bar + first-aid gauge
    {"Eve",       {0.04375f, 0.12240f, 0.32500f, 0.19167f}, 5, kAlways, kEveParts, kEveCount}, // bioAmmoBar + EVE gauge
    {"Reticle",   {0.462f, 0.460f, 0.518f, 0.557f}, 0,  kAlways},        // centerBox.ReticleHolder (596..660 x 334..398)
    {"Target",    {0.360f, 0.280f, 0.640f, 0.450f}, 2,  kAlways},        // EnemyType, FrozenHealth
    {"Prompt",    {0.545f, 0.360f, 0.850f, 0.620f}, 1,  kAlways},        // centerBox.focusArea, ReRoll
    {"Ammo",      {0.035f, 0.760f, 0.380f, 0.935f}, 7,  kWeaponInHand},  // ammoScrollBar
    {"Plasmid",   {0.035f, 0.760f, 0.380f, 0.935f}, 7,  kPlasmidInHand}, // CurrentAbilityName (frame 2)
    // The wheel in three parts, measured on a headset dump of the open weapon wheel
    // (dumps\hud-20261016-014647, 1792x1920): the items span 0.295..0.674 x 0.248..0.753
    // around the wheel's centre (0.4844, 0.5005) - NOT where the 16:9 renders put it, which
    // is why the ring was off-centre at the hand and cut on the left. The ring's box is
    // centred on that centre, so the hand is the wheel's middle; the name (0.198..0.233)
    // sits above it, the button line (0.775..0.803) below. Each owns its rectangle while the
    // wheel is up (the game is paused, nothing else shows there).
    {"Wheel",     {0.2870f, 0.2380f, 0.6818f, 0.7630f}, -1, kWheelOpen},  // HandsIcons radials (the ring)
    {"WheelName", {0.3000f, 0.1850f, 0.6688f, 0.2380f}, -1, kWheelOpen},  // the highlighted item's name
    {"WheelLabel",{0.3350f, 0.7660f, 0.6350f, 0.8120f}, -1, kWheelOpen},  // SELECT WEAPON / SELECT PLASMID
    {"Subtitles", {0.220f, 0.775f, 0.760f, 0.940f}, 3,  kAlways},        // subtitleTextHolder, AreaNameMovie
    {"Tutorial",  {0.220f, 0.650f, 0.760f, 0.755f}, 4,  kAlways},        // trainingTextHolder
    // Measured in HUD dumps: the goal's box is 0.565..0.989 x 0.008..0.152; the group's margin (build_plan) takes its
    // lower edge. The pickup lines are centred at 0.71 in a field from 0.40, up to six down to y 0.37: too wide for the
    // right group, so their centre keeps them on the panel (edge_side).
    {"Objective", {0.560f, 0.000f, 1.000f, 0.130f}, 8,  kAlways},        // chatBoxMovie.importantTextHolder
    {"Messages",  {0.400f, 0.130f, 1.000f, 0.250f}, 9,  kAlways},        // chatBoxMovie.ChatMovie0-5
    {"Money",     {0.840f, 0.455f, 1.000f, 0.580f}, 10, kAlways},        // rightBox.CreditCount, AdamCount
    {"AudioLog",  {0.800f, 0.700f, 1.000f, 0.930f}, 11, kAlways},        // rightBox.logHolder
    {"Escort",    {0.045f, 0.195f, 0.315f, 0.285f}, 12, kAlways},        // GathererHealth (64..398 x 144..202)
    {"Timers",    {0.030f, 0.440f, 0.320f, 0.690f}, 13, kAlways},        // flipTimer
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
#define BVR_HUD_NAME(n, label, help) label,
const char* const kNames[] = {BVR_HUD_PIECES(BVR_HUD_NAME)};
#undef BVR_HUD_NAME
static_assert(sizeof kNames / sizeof kNames[0] == kCount, "one row per BVR_HUD_PIECES entry");
static_assert(kCount <= hudel::kMaxRows, "the planner's row limit");

std::atomic<int> g_anchor[kCount] = {};
std::atomic<float> g_rect[kCount][4];
std::atomic<float> g_offX[kCount], g_offY[kCount], g_scale[kCount];
std::atomic<int> g_piece{0};
std::atomic<float> g_handWidth{0.22f};
std::atomic<float> g_handPlace[2][6] = {}; // per hand: x y z metres, pitch yaw roll degrees (F10 HUD on the hands)
std::atomic<float> g_spread{0.0f}, g_spreadY{0.0f}; // metres, F10 HUD > Spread to the edges / up and down
std::atomic<int> g_handFace{0};
std::atomic<bool> g_handFollowHand{false};
std::atomic<bool> g_repark{false}, g_dumpRequest{false};
std::atomic<bool> g_menuControllers{false}; // which of the two a menu over the world shows: off, the game's hands
std::atomic<bool> g_hideBackdrop{false}; // camera.cpp gates core's backdrop skip on it
std::atomic<bool> g_plasmidInHand{false};
std::atomic<bool> g_needles{false}; // the boss fight's needle meter is shown (#203)
std::atomic<bool> g_needlesOffWheel{false}; // hidden by keep_needles_off_wheel, not by the game
bool g_ownNeedleCall = false;       // game thread: keep_needles_off_wheel's call, not the game's
// The Menus rows: 0 flat screen (as before), 1 the HUD panel, 2 the world;
// indexed by screens::PanelKind (Pause 1, Map 2, Machine 3).
std::atomic<int> g_screenAnchor[5] = {0, 2, 2, 2, 2}; // by PanelKind: 1 pause, 2 map, 3 machines, 4 other
                                                         // (tutorials, messages); in the world by default (2026-12-16)
constexpr float kSceneMenuScale = 1.8f, kSceneMenuLiftM = 0.2f; // menu_scene.h
constexpr float kPlateWidthM = 1.05f, kPlateLiftM = 0.12f, kPlateBackM = 0.03f;      // under the moon, over the menu's list

constexpr int kMenuBlankFrames = 3; // at the old size, and again at the new one
constexpr ULONGLONG kMenuHoldMs = 70; // the old picture, before those: past the movie's next step (24 a second)

// The BIOSHOCK plate behind the menu's own quad, as the movie had it: our own model of it, or the flat picture without one.
void add_plate(const vr::HudElementFrame& f, int maxQuads, bool list, vr::HudElementPlan* out) {
    vr::HudElementQuad plate = out->quad[0];
    plate.cornerFrac = 0; // the plate is the movie's logo, not a screen
    plate.pos[1] += kPlateLiftM;
    // Behind the menu's quad: at the same depth a compositor may draw either one first.
    const float back[3] = {0.0f, 0.0f, -kPlateBackM};
    float d[3];
    quat_rotate(plate.quat[0], plate.quat[1], plate.quat[2], plate.quat[3], back, d);
    for (int k = 0; k < 3; ++k) plate.pos[k] += d[k];
    // On a page the menu is somewhere else.
    if (vr::controller_models::stand(L"menu_sign.glb", plate.pos, plate.quat, kPlateWidthM, list && !out->hide)) return;

    const uint32_t* px = maxQuads > out->quads && f.texW >= menu_logo::kWidth ? menu_logo::pixels(f.bgra) : nullptr;
    if (!px) return;
    out->picture = px;
    out->pictureW = menu_logo::kWidth;
    out->pictureH = out->stripH = menu_logo::kHeight;
    out->pictureY = f.texH;
    const uint32_t rect[4] = {0, f.texH, menu_logo::kWidth, f.texH + menu_logo::kHeight};
    memcpy(plate.rect, rect, sizeof rect);
    plate.widthM = kPlateWidthM;
    plate.heightM = kPlateWidthM * static_cast<float>(menu_logo::kHeight) / static_cast<float>(menu_logo::kWidth);
    out->quad[1] = out->quad[0]; // the menu, in front
    out->quad[0] = plate;
    out->quads = 2;
}

// Render thread. The main menu's list is enlarged and has the plate, its pages are and have not. SteamVR can show a quad's
// new picture and its new size on different frames, so a change goes through empty pictures. They come after the new page's
// second step, which takes 0.1 s for the saved games, or the menu would be gone for that long. The plate's quad stays,
// empty, on the pages: the quads after it would otherwise change places on the same frame.
void main_menu(const vr::HudElementFrame& f, int maxQuads, vr::HudElementPlan* out) {
    static bool s_list = true; // the size shown
    static int s_change = 0;   // empty frames left of a change
    static ULONGLONG s_since = 0; // the change's start
    const bool list = menu_scene::main_list();
    out->hide = !menu_scene::menu_complete();
    if (out->hide) {
        s_list = list;
        s_change = 0;
    } else if (!s_change && list != s_list) {
        s_change = 2 * kMenuBlankFrames;
        s_since = GetTickCount64();
    }
    out->hold = s_change && GetTickCount64() - s_since < kMenuHoldMs;
    if (s_change == kMenuBlankFrames) s_list = list;
    const bool blank = s_change && !out->hold;
    if (blank) --s_change;

    if (s_list) {
        out->quad[0].widthM *= kSceneMenuScale;
        out->quad[0].heightM *= kSceneMenuScale;
        out->quad[0].pos[1] += kSceneMenuLiftM;
    }
    add_plate(f, maxQuads, s_list, out);
    if (s_list && !blank) return;
    out->picture = nullptr;
    const uint32_t empty[4] = {0, blank ? 0 : f.texH, f.texW, f.texH + out->stripH};
    if (empty[3] > empty[1]) memcpy(out->clear[out->clears++], empty, sizeof empty);
}
std::atomic<int> g_riding{0}; // the PanelKind riding the HUD now, 0 = none
// 2026-12-16: the research photo's grading card is up (research_camera.cpp, from the HUD movie's own calls). It is
// drawn into the HUD movie, so the whole capture goes into the world like a machine's screen while it is up.
std::atomic<bool> g_photoCard{false};
bool g_wasPhotoCard = false;
// The fade after a main-menu entry that loads a level (Fadeout.swf, camera.cpp): the whole capture over the whole view.
std::atomic<bool> g_fullView{false};
bool g_wasFullView = false;

// Render thread only (the provider).
hudel::WorldPark g_park, g_screenPark;
int g_wasRiding = 0;
ULONGLONG g_bumperSince = 0, g_wheelUntil = 0;
int g_leaseKind = -1;      // the wheel last seen open: 0 weapons, 1 plasmids
bool g_dialShown = false;

int row_index(const char* key) {
    for (int i = 0; i < kCount; ++i)
        if (!strcmp(kRows[i].key, key)) return i;
    return 0;
}
struct Cost { unsigned calls = 0, active = 0; double sumUs = 0, maxUs = 0; ULONGLONG since = 0; } g_cost;
hudel::PlanStats g_lastStats;
uint32_t g_lastStrip = 0;
int g_lastCopies = 0;
char g_dumpStatus[160] = "No dump yet.";

std::wstring ini_path() { return std::wstring(log::data_dir()) + L"\\hud-elements.ini"; }

void load_rects() {
    for (int i = 0; i < kCount; ++i) {
        for (int k = 0; k < 4; ++k) g_rect[i][k].store(kRows[i].rect[k], std::memory_order_relaxed);
        g_offX[i].store(0.0f, std::memory_order_relaxed);
        g_offY[i].store(0.0f, std::memory_order_relaxed);
        g_scale[i].store(1.0f, std::memory_order_relaxed);
    }
    const std::wstring path = ini_path();
    int overridden = 0;
    for (int i = 0; i < kCount; ++i) {
        wchar_t key[64], val[96] = {};
        swprintf_s(key, L"%hs", kRows[i].key);
        GetPrivateProfileStringW(L"Rect", key, L"", val, 96, path.c_str());
        float r[4];
        if (val[0] && swscanf_s(val, L"%f,%f,%f,%f", &r[0], &r[1], &r[2], &r[3]) == 4 &&
            r[0] >= 0 && r[1] >= 0 && r[2] <= 1 && r[3] <= 1 && r[2] > r[0] && r[3] > r[1]) {
            for (int k = 0; k < 4; ++k) g_rect[i][k].store(r[k], std::memory_order_relaxed);
            ++overridden;
        }
    }
    if (overridden) BVR_LOG("[hudel] %d element rectangle(s) from hud-elements.ini", overridden);
}

bool save_rects() {
    const std::wstring path = ini_path();
    bool ok = true;
    for (int i = 0; i < kCount; ++i) {
        wchar_t key[64], val[96];
        swprintf_s(key, L"%hs", kRows[i].key);
        swprintf_s(val, L"%.4f,%.4f,%.4f,%.4f", g_rect[i][0].load(), g_rect[i][1].load(),
                   g_rect[i][2].load(), g_rect[i][3].load());
        ok &= WritePrivateProfileStringW(L"Rect", key, val, path.c_str()) != FALSE;
    }
    BVR_LOG("[hudel] element rectangles %s hud-elements.ini", ok ? "saved to" : "FAILED to save to");
    return ok;
}

// ---- One-shot HUD dump (F10 button; never runs unasked) ---------------------
// The processed capture (premultiplied) over grey as a BMP, the same with each
// element's rectangle outlined, and a text file with each rectangle's own
// content box and the box of anything no rectangle covers - the measurement
// the rectangles are corrected from. The readback stalls once, on the click.
bool write_bmp(const wchar_t* path, const std::vector<uint8_t>& bgra, uint32_t w, uint32_t h) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") || !f) return false;
    BITMAPFILEHEADER fh{};
    BITMAPINFOHEADER ih{};
    ih.biSize = sizeof ih;
    ih.biWidth = static_cast<LONG>(w);
    ih.biHeight = -static_cast<LONG>(h); // top-down
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + static_cast<DWORD>(bgra.size());
    bool ok = fwrite(&fh, sizeof fh, 1, f) == 1 && fwrite(&ih, sizeof ih, 1, f) == 1 &&
              fwrite(bgra.data(), 1, bgra.size(), f) == bgra.size();
    ok &= fclose(f) == 0;
    return ok;
}

void dump_hud(ID3D11DeviceContext* ctx, ID3D11Texture2D* tex) {
    D3D11_TEXTURE2D_DESC d{};
    tex->GetDesc(&d);
    const bool rgba = d.Format == DXGI_FORMAT_R8G8B8A8_UNORM || d.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                      d.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS;
    const bool bgra = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
                      d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS;
    if (!rgba && !bgra) {
        sprintf_s(g_dumpStatus, "Dump refused: HUD format %u is not 8-bit RGBA.", static_cast<unsigned>(d.Format));
        return;
    }
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    D3D11_TEXTURE2D_DESC sd = d;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    sd.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    const bool made = dev && SUCCEEDED(dev->CreateTexture2D(&sd, nullptr, &staging));
    if (dev) dev->Release();
    if (!made) { sprintf_s(g_dumpStatus, "Dump failed: no staging texture."); return; }
    ctx->CopyResource(staging, tex);
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m))) {
        staging->Release();
        sprintf_s(g_dumpStatus, "Dump failed: the readback did not map.");
        return;
    }
    const uint32_t W = d.Width, H = d.Height;
    std::vector<uint8_t> img(static_cast<size_t>(W) * H * 4), alpha(static_cast<size_t>(W) * H);
    for (uint32_t y = 0; y < H; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch;
        for (uint32_t x = 0; x < W; ++x) {
            const uint8_t* p = row + x * 4;
            const uint8_t r = rgba ? p[0] : p[2], g = p[1], b = rgba ? p[2] : p[0], a = p[3];
            const int bg = 96 * (255 - a) / 255; // premultiplied over grey
            uint8_t* o = &img[(static_cast<size_t>(y) * W + x) * 4];
            o[0] = static_cast<uint8_t>((std::min)(255, b + bg));
            o[1] = static_cast<uint8_t>((std::min)(255, g + bg));
            o[2] = static_cast<uint8_t>((std::min)(255, r + bg));
            o[3] = 255;
            alpha[static_cast<size_t>(y) * W + x] = a;
        }
    }
    ctx->Unmap(staging, 0);
    staging->Release();

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t dir[MAX_PATH], base[MAX_PATH], path[MAX_PATH];
    swprintf_s(dir, L"%s\\dumps", log::data_dir());
    CreateDirectoryW(dir, nullptr);
    swprintf_s(base, L"%s\\hud-%04u%02u%02u-%02u%02u%02u", dir, st.wYear, st.wMonth, st.wDay, st.wHour,
               st.wMinute, st.wSecond);
    swprintf_s(path, L"%s.bmp", base);
    bool ok = write_bmp(path, img, W, H);

    // Content boxes: inside each rectangle, and outside all of them.
    FILE* t = nullptr;
    swprintf_s(path, L"%s.txt", base);
    if (!_wfopen_s(&t, path, L"w") && t) {
        fprintf(t, "HUD capture %ux%u (premultiplied; content = alpha > 8)\n", W, H);
        fprintf(t, "element      rect (normalised x0,y0,x1,y1)   content inside it (normalised)\n");
        uint32_t px[kCount][4];
        bool have[kCount];
        for (int i = 0; i < kCount; ++i) {
            hudel::ElementCfg e;
            for (int k = 0; k < 4; ++k) e.rect[k] = g_rect[i][k].load(std::memory_order_relaxed);
            have[i] = hudel::pixel_rect(e, W, H, px[i]);
            uint32_t bx0 = W, by0 = H, bx1 = 0, by1 = 0;
            if (have[i])
                for (uint32_t y = px[i][1]; y < px[i][3]; ++y)
                    for (uint32_t x = px[i][0]; x < px[i][2]; ++x)
                        if (alpha[static_cast<size_t>(y) * W + x] > 8) {
                            if (x < bx0) bx0 = x; if (y < by0) by0 = y;
                            if (x + 1 > bx1) bx1 = x + 1; if (y + 1 > by1) by1 = y + 1;
                        }
            fprintf(t, "%-12s %.3f,%.3f,%.3f,%.3f   ", kRows[i].key, e.rect[0], e.rect[1], e.rect[2], e.rect[3]);
            if (bx1 > bx0) fprintf(t, "%.3f,%.3f,%.3f,%.3f\n", float(bx0) / W, float(by0) / H, float(bx1) / W, float(by1) / H);
            else fprintf(t, "empty\n");
        }
        uint32_t ux0 = W, uy0 = H, ux1 = 0, uy1 = 0, unclaimed = 0;
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) {
                if (alpha[static_cast<size_t>(y) * W + x] <= 8) continue;
                bool in = false;
                for (int i = 0; i < kCount && !in; ++i)
                    in = have[i] && x >= px[i][0] && x < px[i][2] && y >= px[i][1] && y < px[i][3];
                if (in) continue;
                ++unclaimed;
                if (x < ux0) ux0 = x; if (y < uy0) uy0 = y;
                if (x + 1 > ux1) ux1 = x + 1; if (y + 1 > uy1) uy1 = y + 1;
            }
        if (unclaimed)
            fprintf(t, "unclaimed    %u px of content in no rectangle, box %.3f,%.3f,%.3f,%.3f\n", unclaimed,
                    float(ux0) / W, float(uy0) / H, float(ux1) / W, float(uy1) / H);
        else
            fprintf(t, "unclaimed    none\n");
        fclose(t);

        // The same picture with every rectangle outlined, one colour each.
        static const uint8_t kColours[][3] = {{60, 60, 255}, {255, 160, 40}, {255, 255, 255}, {0, 200, 255},
                                              {0, 255, 0},   {255, 0, 255},  {255, 255, 0},   {128, 255, 128},
                                              {0, 128, 255}, {255, 128, 128},{128, 128, 255}, {0, 255, 255},
                                              {200, 200, 0}};
        const uint32_t th = (std::max)(2u, W / 600);
        for (int i = 0; i < kCount; ++i) {
            if (!have[i]) continue;
            const uint8_t* c = kColours[i % (sizeof kColours / sizeof kColours[0])];
            for (uint32_t y = px[i][1]; y < px[i][3]; ++y)
                for (uint32_t x = px[i][0]; x < px[i][2]; ++x) {
                    const bool edge = x < px[i][0] + th || x + th >= px[i][2] || y < px[i][1] + th || y + th >= px[i][3];
                    if (!edge) continue;
                    uint8_t* o = &img[(static_cast<size_t>(y) * W + x) * 4];
                    o[0] = c[2]; o[1] = c[1]; o[2] = c[0];
                }
        }
        swprintf_s(path, L"%s_boxes.bmp", base);
        ok &= write_bmp(path, img, W, H);
    } else {
        ok = false;
    }
    sprintf_s(g_dumpStatus, "%s %ls(.bmp, _boxes.bmp, .txt)", ok ? "Wrote" : "Could not write all of", base);
    BVR_LOG("[hudel] HUD dump %s: %ls (.bmp, _boxes.bmp, .txt) - %ux%u", ok ? "written" : "INCOMPLETE", base, W, H);
}

// The whole capture on one VIEW quad 1 m ahead, 3.2 m square: past +-58 degrees, wider than any headset's half-angles
// (the Quest 3's are about 49 and 50), so its edges never show. A full-frame fade has no shape to keep, so the
// capture's aspect is not.
void fill_full_view(const vr::HudElementFrame& f, vr::HudElementPlan* out) {
    out->quads = 1;
    vr::HudElementQuad& q = out->quad[0];
    q.rect[0] = 0; q.rect[1] = 0; q.rect[2] = f.texW; q.rect[3] = f.texH;
    q.local = false;
    q.pos[0] = 0.0f; q.pos[1] = 0.0f; q.pos[2] = -1.0f;
    q.widthM = 3.2f;
    q.heightM = 3.2f;
}

// #204: the fade over the main menu's scene. The live capture holds the menu under the fade, so put whole over the
// view it showed the menu full view until the fade grew dark. Instead the menu stays on its screen with the capture
// core kept before the fade (no fade in it), and over everything one quad shows a few texels of the live capture's
// corner, where nothing but the full-frame fade draws, stretched over the view: the world and the menu darken alike.
// False = no screen parked, no room or no kept capture: the caller puts the whole capture over the view as before.
constexpr uint32_t kFadeSample = 4; // texels from the capture's corner, clear of any menu art
bool fade_over_menu(const vr::HudElementFrame& f, int maxQuads, vr::HudElementPlan* out) {
    static bool s_logged = false;
    if (maxQuads < 3 || !menu_scene::active() || !g_screenPark.valid || f.texW < 2 * kFadeSample ||
        f.texH < 2 * kFadeSample || !hudel::build_screen_plan(&g_screenPark, f, out))
        return false;
    out->quad[0].cornerFrac = bvr::cube_snapshot::screen_corner();
    main_menu(f, maxQuads - 1, out);
    out->hold = out->hide = false; // the fade's texels are this capture's
    out->keptY = f.texH + out->stripH;
    out->stripH += f.texH;
    out->useKept = true;
    vr::HudElementQuad& menu = out->quad[out->quads - 1]; // main_menu puts the plate first, the menu last
    menu.rect[1] += out->keptY;
    menu.rect[3] += out->keptY;
    static vr::HudElementPlan s_fade; // render thread only; too big for the stack frame
    fill_full_view(f, &s_fade);
    vr::HudElementQuad& fade = out->quad[out->quads++] = s_fade.quad[0]; // last: over the menu and the plate
    fade.rect[0] = fade.rect[1] = kFadeSample / 2;
    fade.rect[2] = fade.rect[3] = kFadeSample / 2 + kFadeSample;
    if (!s_logged) {
        s_logged = true;
        BVR_LOG("[hudel] the menu's fade: the menu on its screen (kept capture), the fade's corner over the view");
    }
    return true;
}

// ---- The provider (render thread, once per present) -------------------------
bool provide(const vr::HudElementFrame& f, int maxQuads, vr::HudElementPlan* out) {
    if (g_dumpRequest.exchange(false, std::memory_order_relaxed)) {
        if (f.ctx && f.tex) dump_hud(f.ctx, f.tex);
        else sprintf_s(g_dumpStatus, "No HUD this frame - try again during play.");
    }
    LARGE_INTEGER t0, t1, fq;
    QueryPerformanceCounter(&t0);
    const ULONGLONG nowMs = GetTickCount64();

    // A menu riding the HUD (camera.cpp decided it; the Menus rows say where):
    // the whole capture is the menu, so no pieces. On the panel that is the
    // single head-locked quad core already draws; in the world, one quad parked
    // where the head looked when the menu opened.
    // The fade after a main-menu entry: one head-locked quad, larger than the field of view, with the whole capture.
    // The pieces would cut the full-frame fade into the HUD's rectangles, and the panel is a small screen; this
    // way the fade covers the view in both eyes, a layer over the live stereo scene (#71).
    const bool fullView = g_fullView.load(std::memory_order_relaxed);
    if (fullView != g_wasFullView) {
        BVR_LOG("[hudel] the menu's fade %s", fullView ? "covers the whole view" : "is over");
        g_wasFullView = fullView;
    }
    if (fullView && maxQuads >= 1) {
        if (!fade_over_menu(f, maxQuads, out)) fill_full_view(f, out);
        return true;
    }

    const int riding = g_riding.load(std::memory_order_relaxed);
    if (riding != g_wasRiding) {
        g_screenPark.valid = false;
        BVR_LOG("[hudel] menu %s", riding ? (g_screenAnchor[riding].load() == 2 || menu_scene::active() ? "rides the HUD, in the world"
                                                                                 : "rides the HUD panel")
                                          : "closed - the pieces are back");
        g_wasRiding = riding;
    }
    const bool photoCard = !riding && g_photoCard.load(std::memory_order_relaxed);
    if (photoCard != g_wasPhotoCard) {
        g_screenPark.valid = false; // parked where the head looks when it opens
        BVR_LOG("[hudel] the photo's grading card %s", photoCard ? "is up - in the world" : "closed");
        g_wasPhotoCard = photoCard;
    }
    bool active = false;
    hudel::PlanStats st;
    if (photoCard || riding) {
        // In the world, as the flat screen's corners are rounded (F10 Display > Screen corner rounding).
        // The main menu over its live scene stands in it. Its list is a small part of the picture: larger, and just below
        // the horizon. Its pages fill the picture and keep the panel's size.
        const bool scene = riding && menu_scene::active();
        active = (photoCard || scene || g_screenAnchor[riding].load(std::memory_order_relaxed) == 2) &&
                 hudel::build_screen_plan(&g_screenPark, f, out);
        if (active) {
            out->quad[0].cornerFrac = bvr::cube_snapshot::screen_corner();
            out->foregroundOver = true; // the hands in front of the screen, as they are in front of the world
        }
        if (active && scene) {
            main_menu(f, maxQuads, out);
            out->keepCapture = !out->hold && !out->hide; // the menu without the fade, for fade_over_menu (#204)
        }
    } else {
        // The wheel on screen. From the game's own HUD calls when they are arriving
        // (wheel_state): open from OpenWeaponMenu/OpenAbilityMenu to RBReleased/LBReleased,
        // plus a 250 ms LEASE for the close animation (frames 11-14, ~170 ms at 24 fps),
        // so the ring, its crop and the dial pose hold until it has faded - no flash on
        // the panel. Without them: a bumper HELD 200 ms (a tap only swaps the hand), +300 ms.
        bool wheel;
        if (wheel_state::live()) {
            const int openKind = wheel_state::open_kind();
            // Once per session, 600 ms into an opening (past the open animation): dump
            // the HUD so the wheel's own rectangles are measured from the game.
            static ULONGLONG s_openSince = 0;
            static bool s_wheelDumped = false;
            if (openKind >= 0) {
                g_leaseKind = openKind;
                g_wheelUntil = nowMs + 250;
                if (!s_openSince) s_openSince = nowMs;
                if (!s_wheelDumped && nowMs - s_openSince >= 600) {
                    s_wheelDumped = true;
                    g_dumpRequest.store(true, std::memory_order_relaxed);
                    BVR_LOG("[hudel] the %s wheel is open - dumping the HUD once for its rectangles",
                            openKind ? "plasmid" : "weapon");
                }
            } else {
                s_openSince = 0;
            }
            wheel = openKind >= 0 || nowMs < g_wheelUntil;
        } else {
            bool lb = false, rb = false;
            bvr::input::last_composed_bumpers(&lb, &rb);
            if (lb || rb) {
                if (!g_bumperSince) g_bumperSince = nowMs;
                if (nowMs - g_bumperSince >= 200) g_wheelUntil = nowMs + 300;
            } else {
                g_bumperSince = 0;
            }
            wheel = nowMs < g_wheelUntil;
            g_leaseKind = -1;
        }
        const bool plasmid = g_plasmidInHand.load(std::memory_order_relaxed);

        hudel::ElementCfg cfg[kCount];
        for (int i = 0; i < kCount; ++i) {
            cfg[i].anchor = g_anchor[i].load(std::memory_order_relaxed);
            for (int k = 0; k < 4; ++k) cfg[i].rect[k] = g_rect[i][k].load(std::memory_order_relaxed);
            cfg[i].offX = g_offX[i].load(std::memory_order_relaxed);
            cfg[i].offY = g_offY[i].load(std::memory_order_relaxed);
            cfg[i].scale = g_scale[i].load(std::memory_order_relaxed);
            cfg[i].priority = kRows[i].priority;
            // Columns follow an edited rectangle: mapped from the default box to this one.
            cfg[i].nParts = kRows[i].nParts < hudel::kMaxParts ? kRows[i].nParts : hudel::kMaxParts;
            cfg[i].nTrims = kRows[i].nTrims < hudel::kMaxTrims ? kRows[i].nTrims : hudel::kMaxTrims;
            if (cfg[i].nParts || cfg[i].nTrims) {
                const float* d = kRows[i].rect;
                const float* c = cfg[i].rect;
                const float sx = (c[2] - c[0]) / (d[2] - d[0]), sy = (c[3] - c[1]) / (d[3] - d[1]);
                auto map = [&](const float* from, float* to) {
                    for (int k = 0; k < 4; ++k)
                        to[k] = k % 2 == 0 ? c[0] + (from[k] - d[0]) * sx : c[1] + (from[k] - d[1]) * sy;
                };
                for (int j = 0; j < cfg[i].nParts; ++j) map(kRows[i].parts[j], cfg[i].parts[j]);
                for (int j = 0; j < cfg[i].nTrims; ++j) map(kRows[i].trims[j], cfg[i].trims[j]);
            }
            switch (kRows[i].state) {
                case kWeaponInHand: cfg[i].active = !plasmid; break;
                case kPlasmidInHand: cfg[i].active = plasmid; break;
                case kWheelOpen: cfg[i].active = wheel; break;
                case kNeedleMeter:
                    cfg[i].active = g_needles.load(std::memory_order_relaxed) &&
                                    !g_needlesOffWheel.load(std::memory_order_relaxed);
                    break;
                default: cfg[i].active = true; break;
            }
            cfg[i].overGroups = kRows[i].state == kNeedleMeter;
        }
        // The hand dial: the ring where the grip was pressed, facing you, the item name
        // above it where the game puts it, the button line hidden. The pose is the one the
        // dial froze at the press (dial_input) and holds through the close lease.
        dial_input::Visual dv;
        if (wheel && g_leaseKind >= 0 && dial_input::visual(&dv) && dv.kind == g_leaseKind) {
            const int iw = row_index("Wheel"), in = row_index("WheelName"), il = row_index("WheelLabel");
            // The HUD is laid out 4:3 and stretched onto the capture: measured on a
            // headset dump (1792x1920) the wheel's cross is 1.425 times taller than wide
            // in capture pixels, (H/W) * 4/3 = 1.429. Undone at the hand: a round ring.
            const float pxAspect = static_cast<float>(f.texH) / static_cast<float>(f.texW) * (4.0f / 3.0f);
            if (cfg[iw].anchor != hudel::kOff)
                hudel::dial_pose(cfg[iw].rect, cfg[iw].rect, f.texW, f.texH, dv.center, dv.q, dv.widthM, pxAspect,
                                 &cfg[iw]);
            if (cfg[in].anchor != hudel::kOff)
                hudel::dial_pose(cfg[iw].rect, cfg[in].rect, f.texW, f.texH, dv.center, dv.q, dv.widthM, pxAspect,
                                 &cfg[in]);
            cfg[il].anchor = hudel::kOff;
            if (!g_dialShown) {
                g_dialShown = true;
                BVR_LOG("[hudel] the %s wheel at the hand dial (%.2f m wide, centre %.3f %.3f %.3f)",
                        dv.kind ? "plasmid" : "weapon", dv.widthM, dv.center[0], dv.center[1], dv.center[2]);
            }
        } else if (!wheel) {
            g_dialShown = false;
        }
        if (g_repark.exchange(false, std::memory_order_relaxed)) g_park.valid = false;
        hudel::HandCfg hand;
        hand.widthM = g_handWidth.load(std::memory_order_relaxed);
        hand.face = g_handFace.load(std::memory_order_relaxed);
        hand.followHand = g_handFollowHand.load(std::memory_order_relaxed);
        for (int hh = 0; hh < 2; ++hh)
            for (int k = 0; k < 3; ++k) {
                hand.off[hh][k] = g_handPlace[hh][k].load(std::memory_order_relaxed);
                hand.rotDeg[hh][k] = g_handPlace[hh][3 + k].load(std::memory_order_relaxed);
            }
        // #202: core's hand slots are roles (0 the plasmid hand, 1 the gun hand), and handing the gun over swaps
        // which controller fills them. The planner's hand groups are the physical wrists (the side of the watch,
        // the forearm from that shoulder, each wrist's own placement), so give it the poses by controller: a piece
        // stays on the wrist it was placed on whichever hand holds the gun.
        static vr::HudElementFrame s_phys; // render thread only
        const vr::HudElementFrame* pf = &f;
        if (bvr::input::left_handed()) {
            s_phys = f;
            for (int h = 0; h < 2; ++h) {
                s_phys.handValid[h] = f.handValid[1 - h];
                memcpy(s_phys.hand[h], f.hand[1 - h], sizeof s_phys.hand[h]);
                memcpy(s_phys.handQ[h], f.handQ[1 - h], sizeof s_phys.handQ[h]);
            }
            pf = &s_phys;
        }
        active = hudel::build_plan(cfg, kCount, hand, &g_park, *pf, maxQuads, out, &st,
                                   g_spread.load(std::memory_order_relaxed), g_spreadY.load(std::memory_order_relaxed));
    }
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&fq);

    // The cost line: 3 s aggregates, logged only while pieces are moved, so a
    // hitch shows up as a number and an idle HUD logs nothing.
    const double us = double(t1.QuadPart - t0.QuadPart) * 1e6 / double(fq.QuadPart);
    ++g_cost.calls;
    g_cost.sumUs += us;
    if (us > g_cost.maxUs) g_cost.maxUs = us;
    if (active) ++g_cost.active;
    g_lastStats = st;
    g_lastStrip = out->stripH;
    g_lastCopies = out->copies;
    const ULONGLONG now = nowMs;
    // One automatic dump per session, 3 s after a piece first leaves the panel in
    // play: the rectangles are measured from it, with nothing for the player to do.
    // A single readback, like the button's; never again until the next launch.
    static ULONGLONG s_movedSince = 0;
    static bool s_autoDumped = false;
    if (!s_autoDumped && !riding && st.moved > 0) {
        if (!s_movedSince) s_movedSince = now;
        else if (now - s_movedSince >= 3000) {
            s_autoDumped = true;
            g_dumpRequest.store(true, std::memory_order_relaxed);
            BVR_LOG("[hudel] a piece is off the panel - dumping the HUD once for the rectangles");
        }
    } else if (!s_autoDumped) {
        s_movedSince = 0;
    }
    if (!g_cost.since) g_cost.since = now;
    if (now - g_cost.since >= 3000) {
        if (g_cost.active)
            BVR_LOG("[hudel] 3 s: %u presents (%u split), plan %.1f us mean / %.1f us max | moved %d hidden %d "
                    "dropped %d carved %d restored %d | strip %u rows, %d copies",
                    g_cost.calls, g_cost.active, g_cost.sumUs / g_cost.calls, g_cost.maxUs, st.moved, st.hidden,
                    st.dropped, st.carved, st.restored, out->stripH, out->copies);
        g_cost = Cost{};
        g_cost.since = now;
    }
    return active;
}

const char* anchor_name(int a) {
    static const char* const kAnchorNames[] = {"panel", "hidden", "world", "left hand", "right hand"};
    return a >= 0 && a < hudel::kAnchorCount ? kAnchorNames[a] : "?";
}

} // namespace

void init() {
    load_rects();
    vr::set_hud_elements_provider(&provide);
    BVR_LOG("[hudel] %d HUD pieces registered; every one starts on the HUD panel (F10 > HUD > HUD pieces)",
            kCount);
}

void set_plasmid_in_hand(bool plasmid) { g_plasmidInHand.store(plasmid, std::memory_order_relaxed); }

bool screen_rides(int panelKind) {
    return panelKind >= 1 && panelKind <= 4 && g_screenAnchor[panelKind].load(std::memory_order_relaxed) != 0;
}

void set_riding_screen(int panelKind) { g_riding.store(panelKind, std::memory_order_relaxed); }
void set_photo_card(bool up) { g_photoCard.store(up, std::memory_order_relaxed); }
void note_hud_call(const char* method) {
    if (g_ownNeedleCall || !method || (method[0] != 'S' && method[0] != 'H' && method[0] != 'I')) return;
    bool on;
    if (!strcmp(method, "ShowNeedleMeter")) on = true;
    else if (!strcmp(method, "HideNeedleMeter") || !strcmp(method, "InitializeMovie")) on = false;
    else return;
    if (g_needles.exchange(on, std::memory_order_relaxed) != on) BVR_LOG("[hudel] the boss fight's needles %s", on ? "are shown" : "are hidden");
}
void keep_needles_off_wheel(void* pc, bool wheelOpen) {
    // A load clears the meter in the movie without a call. Left set, closing a wheel would show it in any level.
    static void* s_pc = nullptr;
    if (pc != s_pc) {
        s_pc = pc;
        g_needlesOffWheel = false;
        if (g_needles.exchange(false)) BVR_LOG("[hudel] a new world: the boss fight's needles are gone");
    }
    // Until the wheel has faded: the provider's close lease (250 ms) and a frame or two.
    static ULONGLONG s_until = 0;
    const ULONGLONG now = GetTickCount64();
    const bool hidden = g_needlesOffWheel.load(std::memory_order_relaxed);
    if (wheelOpen) s_until = now + 300;
    if (!g_needles.load(std::memory_order_relaxed)) { g_needlesOffWheel = false; return; } // the game's own hide stands
    const bool hide = now < s_until;
    if (hide == hidden) return;
    // The movie's own pair: both only set the meter's _visible, so the vials keep their state. Sent as ShockHUD does;
    // CallHUDFunction takes a name, and these two exist only as strings.
    struct { int32_t name[2]; void* ret; int32_t pad[4]; } movie{{script::name_index("HUD"), 0}, nullptr, {}};
    const wchar_t* method = hide ? L"HideNeedleMeter" : L"ShowNeedleMeter";
    const int32_t n = static_cast<int32_t>(wcslen(method)) + 1;
    struct { const wchar_t* data; int32_t num, max; int32_t pad[4]; } p{method, n, n, {}};
    g_ownNeedleCall = true;
    const bool ok = movie.name[0] >= 0 && script::call(screens::gui_controller(), "GetPlayingMovie", &movie) &&
                    movie.ret && script::call(movie.ret, "CallMethodVoid", &p);
    g_ownNeedleCall = false;
    if (ok) g_needlesOffWheel = hide;
    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        BVR_LOG("[hudel] the needles leave an open wheel: %s", ok ? "yes" : "FAILED, the HUD movie was not reached");
    }
}
void set_full_view(bool on) { g_fullView.store(on, std::memory_order_relaxed); }

bool world_screen_up() {
    const int riding = g_riding.load(std::memory_order_relaxed);
    return g_photoCard.load(std::memory_order_relaxed) ||
           (riding >= 1 && riding <= 4 && g_screenAnchor[riding].load(std::memory_order_relaxed) == 2);
}

bool menu_over_hands() { return g_riding.load(std::memory_order_relaxed) != 0 && !menu_scene::active(); }
bool controllers_in_menus() { return g_menuControllers.load(std::memory_order_relaxed); }
bool hide_backdrop() { return g_hideBackdrop.load(std::memory_order_relaxed); }

float menu_read(menu::Setting id, int hand) {
    const int place = static_cast<int>(id) - static_cast<int>(S::HudHandX);
    if (place >= 0 && place < 6) return g_handPlace[hand ? 1 : 0][place].load(std::memory_order_relaxed);
    const int i = static_cast<int>(id) - static_cast<int>(S::HudElHealth);
    if (i >= 0 && i < kCount) return static_cast<float>(g_anchor[i].load(std::memory_order_relaxed));
    const int p = static_cast<int>(id) - static_cast<int>(S::HudXHealth);
    if (p >= 0 && p < kCount * 3) {
        const int row = p / 3;
        return p % 3 == 0 ? g_offX[row].load(std::memory_order_relaxed)
             : p % 3 == 1 ? g_offY[row].load(std::memory_order_relaxed)
                          : g_scale[row].load(std::memory_order_relaxed);
    }
    switch (id) {
        case S::HudHandWidth: return g_handWidth.load(std::memory_order_relaxed);
        case S::HudSpread: return g_spread.load(std::memory_order_relaxed);
        case S::HudSpreadY: return g_spreadY.load(std::memory_order_relaxed);
        case S::HudHandFace: return static_cast<float>(g_handFace.load(std::memory_order_relaxed));
        case S::HudHandFollow: return g_handFollowHand.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case S::HudPiece: return static_cast<float>(g_piece.load(std::memory_order_relaxed));
        case S::HudScreenPause: return static_cast<float>(g_screenAnchor[1].load(std::memory_order_relaxed));
        case S::HudScreenMap: return static_cast<float>(g_screenAnchor[2].load(std::memory_order_relaxed));
        case S::HudScreenMachines: return static_cast<float>(g_screenAnchor[3].load(std::memory_order_relaxed));
        case S::HudScreenOther: return static_cast<float>(g_screenAnchor[4].load(std::memory_order_relaxed));
        case S::MenuHands: return g_menuControllers.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case S::HudHideBackdrop: return g_hideBackdrop.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        default: return std::numeric_limits<float>::quiet_NaN();
    }
}

bool menu_write(menu::Setting id, int hand, float value) {
    const int place = static_cast<int>(id) - static_cast<int>(S::HudHandX);
    if (place >= 0 && place < 6) {
        g_handPlace[hand ? 1 : 0][place].store(value, std::memory_order_relaxed);
        return true;
    }
    const int i = static_cast<int>(id) - static_cast<int>(S::HudElHealth);
    if (i >= 0 && i < kCount) {
        const int a = static_cast<int>(value);
        if (a < 0 || a >= hudel::kAnchorCount) return false;
        const int was = g_anchor[i].exchange(a, std::memory_order_relaxed);
        if (was != a) {
            if (a == hudel::kWorld) g_repark.store(true, std::memory_order_relaxed); // park where you look now
            BVR_LOG("[hudel] %s: %s -> %s", kRows[i].key, anchor_name(was), anchor_name(a));
        }
        return true;
    }
    const int p = static_cast<int>(id) - static_cast<int>(S::HudXHealth);
    if (p >= 0 && p < kCount * 3) {
        const int row = p / 3;
        (p % 3 == 0 ? g_offX[row] : p % 3 == 1 ? g_offY[row] : g_scale[row]).store(value, std::memory_order_relaxed);
        return true;
    }
    auto screen = [&](int kind) {
        const int was = g_screenAnchor[kind].exchange(static_cast<int>(value), std::memory_order_relaxed);
        if (was != static_cast<int>(value))
            BVR_LOG("[hudel] menus: %s -> %s", kind == 1 ? "pause menu" : kind == 2 ? "map" : kind == 3 ? "machines" : "other panels",
                    value == 0 ? "flat screen" : value == 1 ? "HUD panel" : "world");
        return true;
    };
    switch (id) {
        case S::HudHandWidth: g_handWidth.store(value, std::memory_order_relaxed); return true;
        case S::HudSpread: g_spread.store(value, std::memory_order_relaxed); return true;
        case S::HudSpreadY: g_spreadY.store(value, std::memory_order_relaxed); return true;
        case S::HudHandFace: g_handFace.store(static_cast<int>(value + 0.5f), std::memory_order_relaxed); return true;
        case S::HudHandFollow: g_handFollowHand.store(value != 0, std::memory_order_relaxed); return true;
        case S::HudPiece: g_piece.store(static_cast<int>(value), std::memory_order_relaxed); return true;
        case S::HudScreenPause: return screen(1);
        case S::HudScreenMap: return screen(2);
        case S::HudScreenMachines: return screen(3);
        case S::HudScreenOther: return screen(4);
        case S::MenuHands:
            if (g_menuControllers.exchange(value != 0, std::memory_order_relaxed) != (value != 0))
                BVR_LOG("[hudel] menus over the world show the %s", value != 0 ? "controllers" : "hands");
            return true;
        case S::HudHideBackdrop:
            if (g_hideBackdrop.exchange(value != 0, std::memory_order_relaxed) != (value != 0))
                BVR_LOG("[hudel] menus: the blurred backdrop %s", value != 0 ? "hidden" : "drawn (as the game does)");
            return true;
        default: return false;
    }
}

void draw_panel() {
    if (menu::theme::section("HUD pieces: status")) {
        int moved = 0, hidden = 0;
        for (int i = 0; i < kCount; ++i) {
            const int a = g_anchor[i].load(std::memory_order_relaxed);
            moved += a == hudel::kWorld || a == hudel::kHandL || a == hudel::kHandR;
            hidden += a == hudel::kOff;
        }
        ImGui::Text("%d piece(s) moved, %d hidden, %d on the panel", moved, hidden, kCount - moved - hidden);
        if (g_lastStats.dropped)
            ImGui::Text("%d piece(s) not shown last frame (hand not tracked, or no layer left)", g_lastStats.dropped);
        if (menu::theme::button("Move the world pieces in front of me")) g_repark.store(true, std::memory_order_relaxed);
        menu::theme::note("Pieces set to In the world stay where they were placed. This moves them to where you are looking now.");
    }
    if (menu::theme::section("Element rectangles")) {
        static int sel = 0;
        const char* names[kCount];
        for (int i = 0; i < kCount; ++i) names[i] = kNames[i];
        ImGui::Combo("Piece", &sel, names, kCount);
        static const char* const kEdge[4] = {"Left", "Top", "Right", "Bottom"};
        for (int k = 0; k < 4; ++k) {
            float v = g_rect[sel][k].load(std::memory_order_relaxed);
            char id[32];
            sprintf_s(id, "%s##hudrect%d", kEdge[k], k);
            ImGui::TextUnformatted(kEdge[k]);
            if (menu::theme::slider(id, &v, 0.0f, 1.0f, "%.3f")) g_rect[sel][k].store(v, std::memory_order_relaxed);
        }
        if (menu::theme::button("Save rectangles")) save_rects();
        ImGui::SameLine();
        if (menu::theme::button("Restore this piece")) {
            for (int k = 0; k < 4; ++k) g_rect[sel][k].store(kRows[sel].rect[k], std::memory_order_relaxed);
        }
        if (menu::theme::button("Dump the HUD")) g_dumpRequest.store(true, std::memory_order_relaxed);
        ImGui::TextWrapped("%s", g_dumpStatus);
        menu::theme::note("Each piece is a rectangle of the captured HUD, as a share of its width and height. "
                          "Dump the HUD writes the HUD as it is now, the same picture with every rectangle drawn on "
                          "it, and the content each rectangle holds, to the dumps folder. Do it during play with the "
                          "pieces showing; it pauses the game for a moment. Saved rectangles go to hud-elements.ini.");
    }
}

} // namespace bvr::b1r::hud_elements
