#include "button_icons.h"

#include "button_glyphs.h"
#include "button_prompts.h"
#include "dxt_encode.h"
#include "swf_edit.h"
#include "core/gfx/hud_capture.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"

#include <windows.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <xinput.h>
#include <MinHook.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <future>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace bvr::b1r::button_icons {
namespace {

namespace glyph = button_glyphs;
using bvr::input::PadButton;

// The movies whose art changes: the button glyphs and the HUD's backings, the controls screen's controller picture, the HUD
// (two movies of the same pieces: the game loads both), the screen that puts a new plasmid in a slot.
enum File : int { kSharedLibrary, kControls, kHudRadial, kHudPc, kPlasmidSlots, kFileCount };
const wchar_t* const kFileNames[kFileCount] = {L"sharedlibrary.swf", L"ControlsContainer.swf", L"HUDRadial.swf",
                                              L"HUDPC.swf", L"PlasmiNow.swf"};

constexpr int kPlaceObject2 = 26, kDefineShape3 = 32, kDefineSprite = 39; // tag codes
// DefineShape3 ids: the shape under Radio_Anim and Logs_Anim.
constexpr uint16_t kRadioBacking = 1521, kDiaryBacking = 1531;
// Under the area name, in HUDRadial.swf and HUDPC.swf.
constexpr uint16_t kAreaBackingRadial = 126, kAreaBackingPc = 144;
// In PlasmiNow.swf: the LB and RB glyphs, their text and its shadow.
constexpr uint16_t kSlotPrompt[] = {125, 122, 116};
// In HUDPC.swf: the "New Diary" prompt, and the button in it.
constexpr uint16_t kDiaryPrompt = 390, kDiaryButton = 388;
// The black bars of a cutscene (WidescreenBars), in HUDRadial.swf and HUDPC.swf.
constexpr uint16_t kBarsRadial = 302, kBarsPc = 295;

struct Patch {
    int file = kSharedLibrary;
    uint64_t offset = 0; // in the file
    std::vector<uint8_t> data;
    std::string sprite;
    bool bars = false; // only while the player hides the cutscene bars
};
std::vector<Patch> g_patches; // the glyphs and the backings: built before the hooks go in, read-only after
// The controls screen's patches take about a second to draw, longer than the game waits before it reads
// sharedlibrary.swf (2026-12-14: drawn before the hooks, they made the glyphs miss that read). So they are drawn on a
// thread after the hooks are in; a read of ControlsContainer.swf waits for them.
std::shared_future<std::vector<Patch>> g_controls;

std::mutex g_mutex;
std::map<HANDLE, int> g_handles; // the game's open handles to those movies -> File
uint32_t g_reads = 0, g_patchedRanges = 0;

// The icons are Steam Frame ones. The game reads its movies before there is an XR session to ask, so this is what the
// last session had, from a file in the data folder (remember_controllers), or before the first one the headset SteamVR
// ran last.
bool g_frame = false;
int g_remembered = -1; // 1 Steam Frame, 0 not, -1 no session yet
std::wstring frame_marker() { return std::wstring(bvr::log::data_dir()) + L"\\steam-frame-controllers"; }

std::string read_text(const std::wstring& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

bool steamvr_ran_frame() {
    wchar_t steam[MAX_PATH] = {};
    DWORD bytes = sizeof(steam);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, steam, &bytes) != ERROR_SUCCESS)
        return false;
    return glyph::steamvr_knows_frame(read_text(std::wstring(steam) + L"\\config\\steamvr.vrsettings"));
}

// ---- the SWF ------------------------------------------------------------------------------------------------------

struct Tag {
    int code;
    size_t body, len;
};

size_t header_end(const std::vector<uint8_t>& b) {
    const int nbits = b[8] >> 3;
    return 8 + (5 + 4 * nbits + 7) / 8 + 4;
}

std::vector<Tag> tags(const std::vector<uint8_t>& b, size_t p, size_t end) {
    std::vector<Tag> out;
    while (p + 2 <= end) {
        const uint16_t cl = static_cast<uint16_t>(b[p] | b[p + 1] << 8);
        int code = cl >> 6;
        size_t len = cl & 0x3F;
        p += 2;
        if (len == 0x3F) {
            if (p + 4 > end) break;
            len = static_cast<size_t>(b[p]) | static_cast<size_t>(b[p + 1]) << 8 | static_cast<size_t>(b[p + 2]) << 16 |
                  static_cast<size_t>(b[p + 3]) << 24;
            p += 4;
        }
        if (p + len > end) break;
        out.push_back({code, p, len});
        p += len;
        if (code == 0) break;
    }
    return out;
}

uint16_t u16(const std::vector<uint8_t>& b, size_t p) { return static_cast<uint16_t>(b[p] | b[p + 1] << 8); }

struct BitReader {
    const std::vector<uint8_t>& b;
    size_t bit;
    uint32_t u(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i, ++bit) v = (v << 1) | ((b[bit >> 3] >> (7 - (bit & 7))) & 1);
        return v;
    }
    void matrix() {
        if (u(1)) { const int n = static_cast<int>(u(5)); u(n); u(n); }
        if (u(1)) { const int n = static_cast<int>(u(5)); u(n); u(n); }
        const int n = static_cast<int>(u(5));
        u(n);
        u(n);
        bit = (bit + 7) & ~static_cast<size_t>(7);
    }
};

size_t rect_end(const std::vector<uint8_t>& b, size_t p) {
    const int nb = b[p] >> 3;
    return p + (5 + 4 * nb + 7) / 8;
}

// The bitmaps a shape fills from (its first fill-style array), or none.
std::vector<uint16_t> shape_bitmaps(const std::vector<uint8_t>& b, int code, size_t p) {
    std::vector<uint16_t> out;
    size_t q = rect_end(b, p + 2);
    if (code == 83) q = rect_end(b, q) + 1;
    int n = b[q++];
    if (n == 0xFF) {
        n = u16(b, q);
        q += 2;
    }
    const bool rgba = code >= 32;
    for (int i = 0; i < n; ++i) {
        const int t = b[q++];
        if (t == 0x00) {
            q += rgba ? 4 : 3;
        } else if (t == 0x10 || t == 0x12 || t == 0x13) {
            BitReader br{b, q * 8};
            br.matrix();
            q = br.bit / 8;
            const int ng = b[q++] & 15;
            q += static_cast<size_t>(ng) * (1 + (rgba ? 4 : 3));
            if (t == 0x13) q += 2;
        } else if (t >= 0x40 && t <= 0x43) {
            out.push_back(u16(b, q));
            q += 2;
            BitReader br{b, q * 8};
            br.matrix();
            q = br.bit / 8;
        } else {
            break;
        }
    }
    return out;
}

// ---- which icon ---------------------------------------------------------------------------------------------------

// The stick swap (F10 Controls, SwapSticks) mirrors each stick with its click and thumbrest: the pad's left stick is
// then the right controller's. The icons name the controller a hand touches, so they mirror with it.
glyph::Icon physical(glyph::Icon icon) {
    using glyph::Icon;
    if (!bvr::input::stick_swap()) return icon;
    switch (icon) {
        case Icon::StickL: return Icon::StickR;
        case Icon::StickR: return Icon::StickL;
        case Icon::StickClickL: return Icon::StickClickR;
        case Icon::StickClickR: return Icon::StickClickL;
        case Icon::ThumbRestL: return Icon::ThumbRestR;
        case Icon::ThumbRestR: return Icon::ThumbRestL;
        default: return icon;
    }
}

bool face_icon(uint16_t padBit, glyph::Icon* icon) {
    static const struct {
        PadButton b;
        glyph::Icon icon;
    } kTouch[] = {{PadButton::A, glyph::Icon::A},
                  {PadButton::B, glyph::Icon::B},
                  {PadButton::X, glyph::Icon::X},
                  {PadButton::Y, glyph::Icon::Y},
                  {PadButton::StickClickL, glyph::Icon::StickClickL},
                  {PadButton::StickClickR, glyph::Icon::StickClickR}};
    for (const auto& t : kTouch)
        if (bvr::input::pad_button_bit(t.b) == padBit) {
            *icon = physical(t.icon);
            return true;
        }
    return false;
}

// The icon for an exported sprite; false = leave the game's glyph.
bool icon_for(const std::string& sprite, glyph::Icon* icon) {
    using glyph::Icon;
    if (g_frame && glyph::frame_icon(sprite.c_str(), icon)) return true;
    if (sprite == "Button_A") return face_icon(XINPUT_GAMEPAD_A, icon);
    if (sprite == "Button_B") return face_icon(XINPUT_GAMEPAD_B, icon);
    if (sprite == "Button_X") return face_icon(XINPUT_GAMEPAD_X, icon);
    if (sprite == "Button_Y") return face_icon(XINPUT_GAMEPAD_Y, icon);
    if (sprite == "Button_LB" || sprite == "Button_RB") {
        const uint16_t want = sprite == "Button_LB" ? XINPUT_GAMEPAD_LEFT_SHOULDER : XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (bvr::input::pad_button_bit(PadButton::GripL) == want) { *icon = Icon::GripL; return true; }
        if (bvr::input::pad_button_bit(PadButton::GripR) == want) { *icon = Icon::GripR; return true; }
        return false;
    }
    if (sprite == "Button_LT") { *icon = Icon::TriggerL; return true; }
    if (sprite == "Button_RT") { *icon = Icon::TriggerR; return true; }
    if (glyph::stick_icon(sprite.c_str(), icon)) { *icon = physical(*icon); return true; }
    if (sprite == "Button_Start" || sprite == "Button_Back") { *icon = Icon::Menu; return true; }
    // The d-pad's jobs (ammo type, hints) are the right stick click held + a flick in this mod's default controls.
    if (sprite.rfind("Button_DPad", 0) == 0) { *icon = physical(Icon::StickClickR); return true; }
    return false;
}

// ---- the stylized art ---------------------------------------------------------------------------------------------

// assets/ui/icons/buttons-stylized.png (RCDATA 310, tools\icon-atlas.py): one 128 x 128 cell per Icon, in enum order, up to
// kArtIcons.
constexpr int kArtCell = 128;
std::vector<uint8_t> g_art; // RGBA, straight alpha; empty = draw the simple icons

// An RCDATA image (any format WIC reads) into `out` (RGBA, straight alpha) and its size.
bool load_image(int id, std::vector<uint8_t>& out, UINT* outW, UINT* outH) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&load_image), &module);
    HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    const DWORD bytes = res ? SizeofResource(module, res) : 0;
    const auto* data = res ? static_cast<const BYTE*>(LockResource(LoadResource(module, res))) : nullptr;
    if (!bytes || !data) return false;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = false;
    {
        IStream* stream = SHCreateMemStream(data, bytes);
        IWICImagingFactory* f = nullptr;
        IWICBitmapDecoder* dec = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* conv = nullptr;
        UINT w = 0, h = 0;
        if (stream && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
            SUCCEEDED(f->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) &&
            SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(f->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                       WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(conv->GetSize(&w, &h)) && w && h && w <= 4096 && h <= 4096) {
            out.resize(static_cast<size_t>(w) * h * 4);
            ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.size()), out.data()));
            if (!ok) out.clear();
            *outW = w;
            *outH = h;
        }
        for (IUnknown* u : {static_cast<IUnknown*>(conv), static_cast<IUnknown*>(frame), static_cast<IUnknown*>(dec),
                            static_cast<IUnknown*>(f), static_cast<IUnknown*>(stream)})
            if (u) u->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}

bool load_art() {
    UINT w = 0, h = 0;
    if (!load_image(310, g_art, &w, &h)) return false;
    if (w == static_cast<UINT>(kArtCell) * glyph::kArtIcons && h == kArtCell) return true;
    g_art.clear();
    return false;
}

// The icon at w x h, RGBA: resampled (bilinear) from the stylized art's 128 x 128 cell when it is loaded, else from the
// simple icon drawn at 64 x 64.
std::vector<uint8_t> icon_rgba(glyph::Icon icon, int w, int h) {
    int size = glyph::kSize;
    std::vector<uint8_t> src;
    if (!g_art.empty()) {
        size = kArtCell;
        src.resize(static_cast<size_t>(size) * size * 4);
        const size_t stride = static_cast<size_t>(kArtCell) * glyph::kArtIcons * 4;
        for (int y = 0; y < size; ++y)
            memcpy(&src[static_cast<size_t>(y) * size * 4], &g_art[y * stride + static_cast<size_t>(icon) * kArtCell * 4],
                   static_cast<size_t>(size) * 4);
    } else {
        src.resize(static_cast<size_t>(size) * size * 4);
        glyph::draw(icon, src.data());
    }
    std::vector<uint8_t> img(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float sx = (x + 0.5f) * size / w - 0.5f, sy = (y + 0.5f) * size / h - 0.5f;
            const int x0 = std::max(0, static_cast<int>(sx)), y0 = std::max(0, static_cast<int>(sy));
            const int x1 = std::min(size - 1, x0 + 1), y1 = std::min(size - 1, y0 + 1);
            const float fx = std::clamp(sx - x0, 0.0f, 1.0f), fy = std::clamp(sy - y0, 0.0f, 1.0f);
            for (int c = 0; c < 4; ++c) {
                auto at = [&](int xx, int yy) { return static_cast<float>(src[(yy * size + xx) * 4 + c]); };
                const float v = (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
                img[(static_cast<size_t>(y) * w + x) * 4 + c] = static_cast<uint8_t>(v + 0.5f);
            }
        }
    return img;
}

// The same, DXT5.
std::vector<uint8_t> encoded_icon(glyph::Icon icon, int w, int h) {
    const std::vector<uint8_t> img = icon_rgba(icon, w, h);
    std::vector<uint8_t> out(static_cast<size_t>(w) * h);
    dxt::encode(img.data(), w, h, out.data());
    return out;
}

// ---- the controls screen ------------------------------------------------------------------------------------------

// 2026-12-14: the game's controls screen (ControlsContainer.swf) is a green background (bitmap 1, 2048 x 2048 DXT1,
// its 1920 x 1080 top-left the whole screen), an Xbox pad photo (bitmap 4) and label texts and orange lines laid out
// round the pad (sprites 55, 8, 10). ENGINE_NOTES "The controls screen". The mod draws its own screen into bitmap 1:
// the owner's Quest controller art (RCDATA 311, assets/ui/controls/controls-screen.jpg), and from each control a line
// out to the side with what that control does - read from the live bindings, so it follows F10 > Controls > Buttons.
// The pad photo is made transparent, the game's lines scaled to nothing and its labels' colour made clear.
//
// The 4:3 layout: under the mod the game draws its menus 4:3, so the movie takes its second frame, which squeezes the
// background to 3/4 of its width to fit (measured on the owner's screenshot, 2026-12-14). The screen is drawn for
// that: the 16:9 art letterboxed into a 4:3 box, its text 4/3 wide, so all of it reads unsqueezed.
// ponytail: 4:3 only; a 16:9 menu (the movie's first frame) would show it 4/3 too wide. Pick by SetRes if one shows.
constexpr int kStageW = 1920, kStageH = 1080, kBackground = 2048, kPad = 1024;
constexpr float kWide = 4.0f / 3.0f;        // bitmap x per displayed x
constexpr float kArtTop = 135, kArtH = 810; // the art's rows in the bitmap: 1440 x 810 displayed, centred
// Art positions were measured with the art at 1920 x 1080; this puts them where the art is drawn.
constexpr float art_y(float y) { return kArtTop + y * kArtH / kStageH; }

const char* action_name(uint16_t bit) {
    switch (bit) {
        case XINPUT_GAMEPAD_A: return "USE / INTERACT";
        case XINPUT_GAMEPAD_B: return "FIRST AID";
        case XINPUT_GAMEPAD_X: return "RELOAD / HACK / EVE";
        case XINPUT_GAMEPAD_Y: return "JUMP";
        case XINPUT_GAMEPAD_LEFT_THUMB: return "CROUCH";
        case XINPUT_GAMEPAD_RIGHT_THUMB: return "ZOOM";
        case XINPUT_GAMEPAD_LEFT_SHOULDER: return "SWITCH PLASMID";
        case XINPUT_GAMEPAD_RIGHT_SHOULDER: return "SWITCH WEAPON";
        default: return nullptr;
    }
}

struct Callout {
    float x, y;    // the control on the art (stage pixels)
    float row;     // the label's line height (displayed pixels of the 1440 x 1080 screen; bitmap rows are the same)
    bool right;    // the label column: false = left of the left controller, true = right of the right one
    std::string main, sub;
    const char* part = nullptr; // the control (button_icons.h labels()), for the F10 controller preview's lines
};

// Where each control sits on the art (measured with the art at 1920 x 1080) and each label's row. The rows keep each
// line off the other controls: the X line passes under the menu button, the A line under the Meta button.
std::vector<Callout> callouts() {
    using bvr::input::pad_button_bit;
    auto does = [](PadButton b) {
        const char* n = action_name(pad_button_bit(b));
        return std::string(n ? n : "NOT USED");
    };
    const bool lh = bvr::input::left_handed();
    // Ammo: the d-pad modifier held + the selecting stick up / down (CONTROLS.md; BRVR's numbering: 0 off, 1 right
    // thumbrest, 2 R3, 3 left grip, 4 left thumbrest; -1 legacy = R3, or the left thumbrest by ammo_mod).
    int mod = bvr::input::dpad_modifier();
    if (mod == -1) mod = bvr::input::ammo_mod() == bvr::input::AmmoMod::Thumbrest ? 4 : 2;
    // The stick swap mirrors each stick with its click and thumbrest, so the settings' left (walking) and right
    // (turning) sides land on the other controllers.
    const bool swap = bvr::input::stick_swap();
    const std::string walkSide = swap ? "RIGHT" : "LEFT", turnSide = swap ? "LEFT" : "RIGHT";
    const std::string ammo = (bvr::input::dpad_select_left() ? walkSide : turnSide) + " STICK UP / DOWN";
    std::string rclick = turnSide + " STICK";
    if (mod == 2) rclick += "  -  HOLD CLICK + STICK: AMMO";
    else if (bvr::input::jump_on_r3()) rclick += "  -  CLICK: JUMP";
    else if (const char* n = action_name(pad_button_bit(PadButton::StickClickR))) rclick += std::string("  -  CLICK: ") + n;
    std::vector<Callout> cs = {
        {690, 140, 250, false, lh ? "FIRE WEAPON" : "FIRE PLASMID", "TRIGGER"},
        {575, 255, 325, false, "MOVE", walkSide + " STICK  -  CLICK: " + does(PadButton::StickClickL)},
        {735, 270, 395, false, does(PadButton::Y), "Y BUTTON"},
        {565, 405, 470, false, "PAUSE", "MENU BUTTON"},
        {670, 360, 550, false, does(PadButton::X), "X BUTTON"},
        {770, 580, 640, false, does(PadButton::GripL), "GRIP"},
        {1230, 140, 250, true, lh ? "FIRE PLASMID" : "FIRE WEAPON", "TRIGGER"},
        {1340, 255, 325, true, "TURN", rclick},
        {1190, 270, 395, true, does(PadButton::B), "B BUTTON"},
        {1245, 360, 550, true, does(PadButton::A), "A BUTTON"},
        {1135, 580, 640, true, does(PadButton::GripR), "GRIP"},
    };
    static const char* const kParts[] = {"trigger", "stick", "y", "menu", "x", "grip", "trigger", "stick", "b", "a", "grip"};
    for (size_t i = 0; i < std::size(kParts); ++i) cs[i].part = kParts[i];
    if (swap) { // MOVE and TURN trade controllers
        std::swap(cs[1].main, cs[7].main);
        std::swap(cs[1].sub, cs[7].sub);
    }
    // A thumbrest modifier gets its own label, under the face's lowest one and above the grip's (the grip's row moves
    // down so the two lines do not cross). A grip modifier joins the grip's label.
    if (mod == 1 || mod == 4) {
        const bool onLeft = (mod == 4) != swap; // the thumbrest's controller
        const size_t grip = onLeft ? 5 : 10;
        const float row = cs[grip].row;
        cs[grip].row = 720;
        cs.push_back({onLeft ? 782.0f : 1140.0f, 380, row, !onLeft, "CHANGE AMMO", "THUMBREST + " + ammo, "thumbrest"});
    } else if (mod == 3) {
        cs[5].sub += "  -  HOLD + " + ammo + ": AMMO";
    }
    for (Callout& c : cs) c.y = art_y(c.y);
    return cs;
}
constexpr float kLabelLeft = 440, kLabelRight = 1480, kElbowLeft = 462, kElbowRight = 1458;

float seg_dist(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    const float t = l2 > 0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l2, 0.0f, 1.0f) : 0.0f;
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}

// Paints colour c (alpha a) where the distance to the segment is under w/2, anti-aliased.
void stroke(std::vector<uint8_t>& img, int iw, float ax, float ay, float bx, float by, float w, const uint8_t c[3], float a) {
    const int x0 = static_cast<int>(std::min(ax, bx) - w - 1), x1 = static_cast<int>(std::max(ax, bx) + w + 1);
    const int y0 = static_cast<int>(std::min(ay, by) - w - 1), y1 = static_cast<int>(std::max(ay, by) + w + 1);
    for (int y = std::max(0, y0); y <= std::min(kStageH - 1, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(kStageW - 1, x1); ++x) {
            const float cov = std::clamp(w * 0.5f + 0.5f - seg_dist(x + 0.5f, y + 0.5f, ax, ay, bx, by), 0.0f, 1.0f) * a;
            if (cov <= 0) continue;
            uint8_t* d = &img[(static_cast<size_t>(y) * iw + x) * 4];
            for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(c[k] * cov + d[k] * (1 - cov) + 0.5f);
        }
}

// The labels' text, with GDI: main lines into the red channel, sub lines into the green one, as coverage masks over
// the stage, then each painted in its colour.
void draw_labels(std::vector<uint8_t>& img, int iw, const std::vector<Callout>& cs) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = kStageW;
    bi.bmiHeader.biHeight = -kStageH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!dib || !bits) {
        if (dc) DeleteDC(dc);
        BVR_LOG("[icons] the controls screen's labels could not be drawn (GDI)");
        return;
    }
    memset(bits, 0, static_cast<size_t>(kStageW) * kStageH * 4);
    HGDIOBJ oldBmp = SelectObject(dc, dib);
    auto font = [dc](int px, int weight) {
        // As tall as asked and kWide times as wide, so the 4:3 squeeze shows it at its own shape.
        auto make = [&](int width) {
            return CreateFontW(-px, width, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Bahnschrift");
        };
        HFONT f = make(0);
        TEXTMETRICW tm{};
        HGDIOBJ old = SelectObject(dc, f);
        GetTextMetricsW(dc, &tm);
        SelectObject(dc, old);
        DeleteObject(f);
        return make(static_cast<int>(tm.tmAveCharWidth * kWide + 0.5f));
    };
    HFONT mainFont = font(24, FW_SEMIBOLD), subFont = font(14, FW_NORMAL);
    SetBkMode(dc, TRANSPARENT);
    for (const Callout& c : cs) {
        SetTextAlign(dc, (c.right ? TA_LEFT : TA_RIGHT) | TA_TOP);
        const int x = static_cast<int>(c.right ? kLabelRight : kLabelLeft), y = static_cast<int>(c.row);
        // A dark outline first (blue channel: the text shifted round a 3 px ring), so it reads over the art's lines.
        SetTextColor(dc, RGB(0, 0, 255));
        for (int k = 0; k < 8; ++k) {
            const int dx = static_cast<int>(std::lround(3 * kWide * std::cos(k * 0.785398f)));
            const int dy = static_cast<int>(std::lround(3 * std::sin(k * 0.785398f)));
            SelectObject(dc, mainFont);
            TextOutA(dc, x + dx, y - 16 + dy, c.main.c_str(), static_cast<int>(c.main.size()));
            SelectObject(dc, subFont);
            TextOutA(dc, x + dx, y + 11 + dy, c.sub.c_str(), static_cast<int>(c.sub.size()));
        }
        SelectObject(dc, mainFont);
        SetTextColor(dc, RGB(255, 0, 0));
        TextOutA(dc, x, y - 16, c.main.c_str(), static_cast<int>(c.main.size()));
        SelectObject(dc, subFont);
        SetTextColor(dc, RGB(0, 255, 0));
        TextOutA(dc, x, y + 11, c.sub.c_str(), static_cast<int>(c.sub.size()));
    }
    GdiFlush();
    static const uint8_t kMain[3] = {236, 196, 120}, kSub[3] = {186, 168, 130}, kOutline[3] = {8, 7, 6};
    const auto* px = static_cast<const uint8_t*>(bits); // BGRA
    for (int y = 0; y < kStageH; ++y)
        for (int x = 0; x < kStageW; ++x) {
            const uint8_t* s = px + (static_cast<size_t>(y) * kStageW + x) * 4;
            uint8_t* d = &img[(static_cast<size_t>(y) * iw + x) * 4];
            // Blue holds the outline only where no text is (the text's own colours overwrite it in the DIB).
            for (const auto& [cov8, col, a] : {std::tuple<uint8_t, const uint8_t*, float>{s[0], kOutline, 0.8f},
                                               {s[1], kSub, 1.0f}, {s[2], kMain, 1.0f}}) {
                const float cov = cov8 / 255.0f * a;
                for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(col[k] * cov + d[k] * (1 - cov) + 0.5f);
            }
        }
    SelectObject(dc, oldBmp);
    DeleteObject(mainFont);
    DeleteObject(subFont);
    DeleteObject(dib);
    DeleteDC(dc);
}

// The screen, RGBA 2048 x 2048 (the stage in its top-left).
std::vector<uint8_t> controls_screen() {
    std::vector<uint8_t> img(static_cast<size_t>(kBackground) * kBackground * 4, 0);
    std::vector<uint8_t> art;
    UINT aw = 0, ah = 0;
    if (load_image(311, art, &aw, &ah)) {
        const int top = static_cast<int>(kArtTop), rows = static_cast<int>(kArtH);
        for (int y = top; y < top + rows; ++y)
            for (int x = 0; x < kStageW; ++x) {
                const float sx = (x + 0.5f) * aw / kStageW - 0.5f, sy = (y - top + 0.5f) * ah / rows - 0.5f;
                const int x0 = std::clamp(static_cast<int>(sx), 0, static_cast<int>(aw) - 1), y0 = std::clamp(static_cast<int>(sy), 0, static_cast<int>(ah) - 1);
                const int x1 = std::min(static_cast<int>(aw) - 1, x0 + 1), y1 = std::min(static_cast<int>(ah) - 1, y0 + 1);
                const float fx = std::clamp(sx - x0, 0.0f, 1.0f), fy = std::clamp(sy - y0, 0.0f, 1.0f);
                for (int c = 0; c < 4; ++c) {
                    auto at = [&](int xx, int yy) { return static_cast<float>(art[(static_cast<size_t>(yy) * aw + xx) * 4 + c]); };
                    const float v = (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
                    img[(static_cast<size_t>(y) * kBackground + x) * 4 + c] = static_cast<uint8_t>(v + 0.5f);
                }
            }
    } else {
        BVR_LOG("[icons] the controls screen's art did not load - its labels on black");
    }
    const std::vector<Callout> cs = callouts();
    static const uint8_t kLine[3] = {214, 172, 96}, kDot[3] = {245, 214, 150};
    for (const Callout& c : cs) {
        const float ex = c.right ? kElbowRight : kElbowLeft, lx = c.right ? kLabelRight - 10 : kLabelLeft + 10;
        stroke(img, kBackground, c.x, c.y, ex, c.row, 2.0f, kLine, 0.95f);
        stroke(img, kBackground, ex, c.row, lx, c.row, 2.0f, kLine, 0.95f);
        stroke(img, kBackground, c.x, c.y, c.x, c.y, 9.0f, kDot, 1.0f); // a dot on the control
    }
    draw_labels(img, kBackground, cs);
    return img;
}

// Debug: BVR_DUMP_CONTROLS set -> the stage as controls-screen.bmp in the data folder.
void dump_screen(const std::vector<uint8_t>& img) {
    if (!GetEnvironmentVariableW(L"BVR_DUMP_CONTROLS", nullptr, 0)) return;
    const std::wstring path = std::wstring(bvr::log::data_dir()) + L"\\controls-screen.bmp";
    BITMAPFILEHEADER fh{};
    BITMAPINFOHEADER ih{};
    ih.biSize = sizeof ih;
    ih.biWidth = kStageW;
    ih.biHeight = -kStageH;
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    const DWORD bytes = kStageW * kStageH * 4;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + bytes;
    std::vector<uint8_t> bgra(bytes);
    for (int y = 0; y < kStageH; ++y)
        for (int x = 0; x < kStageW; ++x) {
            const uint8_t* s = &img[(static_cast<size_t>(y) * kBackground + x) * 4];
            uint8_t* d = &bgra[(static_cast<size_t>(y) * kStageW + x) * 4];
            d[0] = s[2], d[1] = s[1], d[2] = s[0], d[3] = 255;
        }
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, &fh, sizeof fh, &w, nullptr);
    WriteFile(f, &ih, sizeof ih, &w, nullptr);
    WriteFile(f, bgra.data(), bytes, &w, nullptr);
    CloseHandle(f);
    BVR_LOG("[icons] wrote %ls", path.c_str());
}

// ---- the hooks ----------------------------------------------------------------------------------------------------

using CreateFileWFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using ReadFileFn = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using CloseHandleFn = BOOL(WINAPI*)(HANDLE);
CreateFileWFn g_createFile = nullptr;
ReadFileFn g_readFile = nullptr;
CloseHandleFn g_closeHandle = nullptr;

// Which of kFileNames the path ends in (after a \\ or /), or -1.
int target_file(LPCWSTR path) {
    if (!path) return -1;
    const size_t n = wcslen(path);
    for (int i = 0; i < kFileCount; ++i) {
        const size_t k = wcslen(kFileNames[i]);
        if (n <= k) continue;
        const wchar_t* tail = path + n - k;
        if ((tail[-1] == L'\\' || tail[-1] == L'/') && _wcsicmp(tail, kFileNames[i]) == 0) return i;
    }
    return -1;
}

HANDLE WINAPI create_file(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags,
                          HANDLE tmpl) {
    const HANDLE h = g_createFile(path, access, share, sa, disp, flags, tmpl);
    const int file = h != INVALID_HANDLE_VALUE ? target_file(path) : -1;
    if (file >= 0) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_handles[h] = file;
        BVR_LOG("[icons] the game opened %ls (handle %p%s) - the mod changes its art", kFileNames[file], h,
                (flags & FILE_FLAG_OVERLAPPED) ? ", OVERLAPPED" : "");
    }
    return h;
}

BOOL WINAPI read_file(HANDLE h, LPVOID buf, DWORD want, LPDWORD got, LPOVERLAPPED ov) {
    int file = -1;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto it = g_handles.find(h);
        if (it != g_handles.end()) file = it->second;
    }
    if (file < 0) return g_readFile(h, buf, want, got, ov);
    uint64_t pos = 0;
    if (ov) {
        pos = static_cast<uint64_t>(ov->Offset) | static_cast<uint64_t>(ov->OffsetHigh) << 32;
    } else {
        LARGE_INTEGER zero{}, cur{};
        if (SetFilePointerEx(h, zero, &cur, FILE_CURRENT)) pos = static_cast<uint64_t>(cur.QuadPart);
    }
    const BOOL ok = g_readFile(h, buf, want, got, ov);
    DWORD n = 0;
    if (ok && got) n = *got;
    else if (ok && ov) n = want; // completed at once
    if (ok && n) {
        uint32_t hits = 0;
        static const std::vector<Patch> kNone;
        const std::vector<Patch>& list = file == kControls ? (g_controls.valid() ? g_controls.get() : kNone) : g_patches;
        for (const Patch& p : list) {
            if (p.file != file || (p.bars && !bvr::hud::bars_hidden())) continue;
            const uint64_t a = std::max<uint64_t>(pos, p.offset), b = std::min<uint64_t>(pos + n, p.offset + p.data.size());
            if (a >= b) continue;
            memcpy(static_cast<uint8_t*>(buf) + (a - pos), p.data.data() + (a - p.offset), static_cast<size_t>(b - a));
            ++hits;
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        ++g_reads;
        g_patchedRanges += hits;
        if (hits)
            BVR_LOG("[icons] a read of %ls (%lu bytes at %llu): %u range(s) put in (%u so far)", kFileNames[file], n,
                    static_cast<unsigned long long>(pos), hits, g_patchedRanges);
    } else if (!ok && GetLastError() == ERROR_IO_PENDING) {
        BVR_LOG("[icons] an ASYNC read of %ls - not patched (the game keeps its art for it)", kFileNames[file]);
    }
    return ok;
}

BOOL WINAPI close_handle(HANDLE h) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_handles.erase(h);
    }
    return g_closeHandle(h);
}

// A movie from the game's FlashMovies folder, whole; false (logged) unless it is an uncompressed SWF.
bool read_movie(int file, std::vector<uint8_t>& b) {
    wchar_t exe[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return false;
    std::wstring path(exe);
    for (int i = 0; i < 3; ++i) path = path.substr(0, path.find_last_of(L"\\/")); // ...\Build\Final\x.exe -> game root
    path += L"\\ContentBaked\\pc\\FlashMovies\\";
    path += kFileNames[file];
    // Past the hooks once they are in (the controls screen is read on its thread after): through them, this read would
    // wait on the very patches it is building.
    const auto createFile = g_createFile ? g_createFile : &CreateFileW;
    const auto readFile = g_readFile ? g_readFile : &ReadFile;
    const auto closeHandle = g_closeHandle ? g_closeHandle : &CloseHandle;
    HANDLE f = createFile(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        BVR_LOG("[icons] %ls not found - the game keeps its art there", path.c_str());
        return false;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    b.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    const bool read = !b.empty() && readFile(f, b.data(), static_cast<DWORD>(b.size()), &got, nullptr) && got == b.size();
    closeHandle(f);
    if (!read || b.size() < 32 || memcmp(b.data(), "FWS", 3) != 0) {
        BVR_LOG("[icons] %ls is not an uncompressed SWF this reads - the game keeps its art there", kFileNames[file]);
        return false;
    }
    return true;
}

// The controls screen's patches: bitmap 1 becomes controls_screen(), the pad photo (bitmap 4) goes transparent, the
// game's orange lines (sprites 8 and 10, placed in sprite 55 with a scale) are scaled to nothing, and its label texts
// (every DefineEditText but the exit prompt's, id 32) get a colour alpha of 0. All in place: same bytes, same size.
std::vector<Patch> controls_patches() {
    std::vector<uint8_t> b;
    if (!read_movie(kControls, b)) return {};
    std::vector<Patch> ps;
    bool screen = false;
    for (const Tag& t : tags(b, header_end(b), b.size())) {
        if (t.code == 512 && t.len >= 10) {
            const int w = u16(b, t.body + 2), h = u16(b, t.body + 4), fmt = u16(b, t.body + 6);
            const size_t len = t.len - 10;
            Patch p;
            p.file = kControls;
            p.offset = t.body + 10;
            if (w == kBackground && h == kBackground && fmt == 0 && len == static_cast<size_t>(w) * h / 2) {
                const DWORD t0 = GetTickCount();
                const std::vector<uint8_t> img = controls_screen();
                dump_screen(img);
                p.data.resize(len);
                dxt::encode_dxt1(img.data(), w, h, p.data.data());
                p.sprite = "controls screen";
                screen = true;
                BVR_LOG("[icons] the controls screen drawn in %lu ms", GetTickCount() - t0);
            } else if (w == kPad && h == kPad && fmt == 4 && len == static_cast<size_t>(w) * h) {
                p.data.assign(len, 0); // DXT5, every byte 0: alpha 0 everywhere
                p.sprite = "controls pad photo";
            } else {
                continue;
            }
            ps.push_back(std::move(p));
        } else if (t.code == 37 && t.len >= 8 && u16(b, t.body) != 32) { // DefineEditText, not the exit prompt
            const size_t q = rect_end(b, t.body + 2);
            if (q + 2 > t.body + t.len) continue;
            const uint8_t f1 = b[q];
            if (!(f1 & 0x04)) continue; // no text colour
            const size_t alpha = q + 2 + ((f1 & 0x01) ? 4 : 0) + 3;
            if (alpha >= t.body + t.len) continue;
            Patch p;
            p.file = kControls;
            p.offset = alpha;
            p.data = {0};
            p.sprite = "controls label";
            ps.push_back(std::move(p));
        } else if (t.code == 39) {
            for (const Tag& s2 : tags(b, t.body + 4, t.body + t.len)) {
                if (s2.code != 26 || s2.len < 6 || (b[s2.body] & 6) != 6) continue; // PlaceObject2, character + matrix
                const uint16_t ch = u16(b, s2.body + 3);
                if (ch != 8 && ch != 10) continue;
                std::vector<uint8_t> body(b.begin() + s2.body, b.begin() + s2.body + s2.len);
                swf::BitCursor c{body, 5 * 8};
                if (!c.get(1)) continue; // no scale to zero
                const int ns = static_cast<int>(c.get(5));
                const size_t sx = c.bit;
                if (sx + 2 * ns > body.size() * 8) continue;
                c.put(sx, ns, 0);
                c.put(sx + ns, ns, 0);
                Patch p;
                p.file = kControls;
                p.offset = s2.body;
                p.data = std::move(body);
                p.sprite = "controls lines";
                ps.push_back(std::move(p));
            }
        }
    }
    if (!screen) {
        BVR_LOG("[icons] no 2048 x 2048 DXT1 background in ControlsContainer.swf - the controls screen stays the game's");
        return {};
    }
    BVR_LOG("[icons] the controls screen: %zu patch(es) - the Touch controllers and your bindings", ps.size());
    return ps;
}

bool hook(const char* name, void* detour, void** original) {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    void* target = k32 ? reinterpret_cast<void*>(GetProcAddress(k32, name)) : nullptr;
    if (!target) return false;
    if (MH_CreateHook(target, detour, original) != MH_OK) return false;
    return MH_EnableHook(target) == MH_OK;
}

// One tag of a movie, or of a sprite in it, edited in place: `code` is its kind, and its id, `idAt` bytes in, says which.
void tag_patch(int file, const std::vector<uint8_t>& b, int code, size_t idAt, uint16_t id, bool (*edit)(std::vector<uint8_t>&), const char* name,
               uint16_t sprite = 0, bool bars = false) {
    size_t from = header_end(b), to = b.size();
    if (sprite)
        for (const Tag& t : tags(b, from, to))
            if (t.code == kDefineSprite && t.len > 4 && u16(b, t.body) == sprite) { from = t.body + 4; to = t.body + t.len; break; }
    for (const Tag& t : tags(b, from, to)) {
        if (t.code != code || t.len < 8 || u16(b, t.body + idAt) != id) continue;
        Patch p;
        p.file = file;
        p.offset = t.body;
        p.data.assign(b.begin() + t.body, b.begin() + t.body + t.len);
        p.sprite = name;
        p.bars = bars;
        if (!edit(p.data)) break;
        BVR_LOG("[icons] %s: ready to change", name);
        g_patches.push_back(std::move(p));
        return;
    }
    BVR_LOG("[icons] %s: %u of %ls is not the one known - left as the game has it", name, id, kFileNames[file]);
}

// The glyphs' patches, from sharedlibrary.swf.
bool glyph_patches(const std::vector<uint8_t>& b) {
    if (!button_prompts::show_icons()) {
        BVR_LOG("[icons] off (F10 Controls > Buttons) - the game's own button glyphs");
        return false;
    }
    struct Bitmap {
        uint16_t w, h, fmt;
        size_t payload, len;
    };
    std::map<uint16_t, Bitmap> bitmaps;
    std::map<uint16_t, std::vector<uint16_t>> shapes;
    std::map<uint16_t, uint16_t> windowsChar; // sprite -> the character its WINDOWS frame places
    std::map<uint16_t, size_t> windowsAt;     // sprite -> where in the file that character's id is
    std::map<uint16_t, uint16_t> switchChar;  // sprite -> the character its NX frame places
    std::map<std::string, uint16_t> exports;
    for (const Tag& t : tags(b, header_end(b), b.size())) {
        if (t.code == 512 && t.len >= 10) {
            bitmaps[u16(b, t.body)] = {u16(b, t.body + 2), u16(b, t.body + 4), u16(b, t.body + 6), t.body + 10, t.len - 10};
        } else if (t.code == 2 || t.code == 22 || t.code == 32 || t.code == 83) {
            shapes[u16(b, t.body)] = shape_bitmaps(b, t.code, t.body);
        } else if (t.code == 39) {
            const uint16_t sprite = u16(b, t.body);
            std::string label;
            for (const Tag& s : tags(b, t.body + 4, t.body + t.len)) {
                if (s.code == 43) label = reinterpret_cast<const char*>(&b[s.body]);
                else if ((s.code == 26 || s.code == 70) && (b[s.body] & 2)) {
                    const size_t at = s.body + (s.code == 70 ? 4 : 3);
                    if (label == "WINDOWS" && windowsChar.emplace(sprite, u16(b, at)).second) windowsAt[sprite] = at;
                    if (label == "NX") switchChar.emplace(sprite, u16(b, at));
                }
            }
        } else if (t.code == 56) {
            const int n = u16(b, t.body);
            size_t q = t.body + 2;
            for (int i = 0; i < n && q < t.body + t.len; ++i) {
                const uint16_t id = u16(b, q);
                q += 2;
                const std::string name(reinterpret_cast<const char*>(&b[q]));
                exports[name] = id;
                q += name.size() + 1;
            }
        }
    }
    // The art has no Steam Frame buttons, and half a set in each style reads worse than the simple one.
    if (button_prompts::stylized_icons() && !g_frame)
        BVR_LOG("[icons] style: %s", load_art() ? "stylized" : "stylized art failed to load - the simple icons");
    std::set<uint16_t> done;
    std::string summary;
    for (const auto& e : exports) {
        glyph::Icon icon;
        if (e.first.rfind("Button_", 0) != 0 || !icon_for(e.first, &icon)) continue;
        const auto wc = windowsChar.find(e.second);
        if (wc == windowsChar.end()) continue;
        uint16_t shape = wc->second;
        // The PC's stick shapes show a strip of a bitmap the stick shares with its click (rows 22 to 56 of 64), which cuts
        // the icon. The sprites' NX (Switch) frames have a whole shape and a bitmap each, so the PC frame places those.
        // Button_LS_DNA has no NX frame: it keeps the game's own stick, which fits the strip.
        glyph::Icon stick;
        const bool isStick = glyph::stick_icon(e.first.c_str(), &stick);
        if (isStick) {
            const auto nx = switchChar.find(e.second);
            if (nx == switchChar.end()) continue;
            shape = nx->second;
            Patch p;
            p.offset = windowsAt[e.second];
            p.data = {static_cast<uint8_t>(shape), static_cast<uint8_t>(shape >> 8)};
            p.sprite = e.first;
            g_patches.push_back(std::move(p));
        }
        const auto sh = shapes.find(shape);
        if (sh == shapes.end() || sh->second.empty()) continue;
        const auto bm = bitmaps.find(isStick ? sh->second.back() : sh->second[0]); // an NX shape's first fill is empty
        if (bm == bitmaps.end() || done.count(bm->first)) continue;
        const Bitmap& m = bm->second;
        if (m.fmt != 4 || m.w % 4 || m.h % 4 || m.len != static_cast<size_t>(m.w) * m.h) continue;
        done.insert(bm->first);
        Patch p;
        p.offset = m.payload;
        p.data = encoded_icon(icon, m.w, m.h);
        p.sprite = e.first;
        g_patches.push_back(std::move(p));
        summary += " " + e.first;
    }
    if (done.empty()) {
        BVR_LOG("[icons] no Button_* glyph found in sharedlibrary.swf - the game keeps its button glyphs");
        return false;
    }
    BVR_LOG("[icons] %zu glyph(s) ready to replace, %s controllers:%s", done.size(), g_frame ? "Steam Frame" : "Touch",
            summary.c_str());
    return true;
}

} // namespace

bool install() {
    const std::string last = read_text(frame_marker());
    if (last == "1" || last == "0") g_remembered = last == "1";
    g_frame = g_remembered >= 0 ? g_remembered == 1 : steamvr_ran_frame();
    bool glyphs = false;
    std::vector<uint8_t> b;
    if (read_movie(kSharedLibrary, b)) {
        glyphs = glyph_patches(b);
        // The radio and the audio diary stand on black that darkens towards the right edge of the screen. In a headset
        // there is no edge there, and it is a black box beside them.
        tag_patch(kSharedLibrary, b, kDefineShape3, 0, kRadioBacking, swf::hide_gradients, "the radio's backing");
        tag_patch(kSharedLibrary, b, kDefineShape3, 0, kDiaryBacking, swf::hide_gradients, "the diary's backing");
    }
    // The area name's backing is soft on top and runs off the bottom of the screen. In a headset the HUD ends in mid-air
    // there, so it gets the same soft end below.
    // The cutscene bars go above the stage. The HUD can draw them in one batch with other plain shapes, and then the draw
    // is not the one hud_capture.cpp knows and skips: they came through as black boxes in the HUD's pieces.
    for (const auto [file, shape, bars] : {std::tuple{kHudRadial, kAreaBackingRadial, kBarsRadial}, std::tuple{kHudPc, kAreaBackingPc, kBarsPc}})
        if (read_movie(file, b)) {
            tag_patch(file, b, kDefineShape3, 0, shape, swf::match_halves, "the area name's backing");
            tag_patch(file, b, kPlaceObject2, 3, bars, [](std::vector<uint8_t>& t) { return swf::move_down(t, -1163 * 20); },
                      "the cutscene bars", 0, true);
        }
    // The game places this one button 12.5 % taller than wide.
    if (read_movie(kHudPc, b)) tag_patch(kHudPc, b, kPlaceObject2, 3, kDiaryButton, swf::as_tall_as_wide, "the diary prompt's button", kDiaryPrompt);
    // This screen stands 160 px further left in the 4:3 layout, the one used here. The prompt on its left starts at 146,
    // so the LB glyph was cut in half.
    if (read_movie(kPlasmidSlots, b))
        for (const uint16_t piece : kSlotPrompt)
            tag_patch(kPlasmidSlots, b, kPlaceObject2, 3, piece, [](std::vector<uint8_t>& t) { return swf::move_right(t, 24 * 20); },
                      "the plasmid slots' prompt");
    if (g_patches.empty()) return false;
    if (!hook("CreateFileW", reinterpret_cast<void*>(&create_file), reinterpret_cast<void**>(&g_createFile)) ||
        !hook("ReadFile", reinterpret_cast<void*>(&read_file), reinterpret_cast<void**>(&g_readFile)) ||
        !hook("CloseHandle", reinterpret_cast<void*>(&close_handle), reinterpret_cast<void**>(&g_closeHandle))) {
        BVR_LOG("[icons] hooking the file reads failed - the game keeps its art");
        g_patches.clear();
        return false;
    }
    // The mod's controls screen is a picture of the Touch controllers. The game's own, an Xbox pad, has the Frame's buttons.
    if (glyphs && !g_frame) g_controls = std::async(std::launch::async, controls_patches).share();
    return true;
}

void remember_controllers() {
    static bool done = false;
    if (done) return;
    const int frame = bvr::input::frame_controllers();
    if (frame < 0) return;
    done = true;
    if (frame == g_remembered) return;
    std::ofstream f(frame_marker().c_str(), std::ios::binary);
    f << frame;
    const bool ok = f.flush().good();
    if ((frame == 1) == g_frame) return;
    BVR_LOG("[icons] these are %s controllers - %s", frame == 1 ? "Steam Frame" : "not Steam Frame",
            ok ? "their icons show from the next launch" : "but that could not be saved, so the icons stay as they are");
}

std::vector<Label> labels() {
    std::vector<Label> out;
    for (const Callout& c : callouts()) out.push_back({c.right, c.part, c.main, c.sub});
    return out;
}

} // namespace bvr::b1r::button_icons
