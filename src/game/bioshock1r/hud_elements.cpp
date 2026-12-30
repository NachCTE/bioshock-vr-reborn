#include "hud_elements.h"
#include "hud_elements_rows.h"
#include "camera_render.h"
#include "menu_logo.h"
#include "menu_scene.h"
#include "menu_theme.h"
#include "dial_input.h"
#include "focus_spot.h"
#include "patterns.h"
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
using hudel::kCount;
using hudel::kRows;

#define BVR_HUD_NAME(n, label, help) label,
const char* const kNames[] = {BVR_HUD_PIECES(BVR_HUD_NAME)};
#undef BVR_HUD_NAME
static_assert(sizeof kNames / sizeof kNames[0] == kCount, "one row per BVR_HUD_PIECES entry");

std::atomic<int> g_anchor[kCount] = {};
std::atomic<float> g_rect[kCount][4];
std::atomic<float> g_offX[kCount], g_offY[kCount], g_scale[kCount];
std::atomic<int> g_piece{0};
std::atomic<float> g_handWidth{0.22f};
std::atomic<float> g_handPlace[2][6] = {}; // per hand: x y z metres, pitch yaw roll degrees (F10 HUD & Menus > HUD on the hands)
std::atomic<float> g_spread{0.0f}, g_spreadY{0.0f}; // metres, F10 HUD & Menus > Spread to the edges / up and down
std::atomic<int> g_handFace{0};
std::atomic<bool> g_handFollowHand{false};
std::atomic<bool> g_repark{false}, g_dumpRequest{false};
std::atomic<bool> g_menuControllers{false}; // which of the two a menu over the world shows: off, the game's hands
std::atomic<bool> g_hideBackdrop{false}; // camera.cpp gates core's backdrop skip on it
std::atomic<bool> g_plasmidInHand{false};
std::atomic<bool> g_needles{false}; // the boss fight's needle meter is shown (#203)
std::atomic<bool> g_needlesOffWheel{false}; // hidden by keep_needles_off_wheel, not by the game
hudel::Live g_live;                 // under g_liveLock: what the movie shows since its last step
SRWLOCK g_liveLock = SRWLOCK_INIT;
bool g_hudToldPlasmid = false;      // game thread: the last SetActiveHands was for a plasmid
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
std::atomic<bool> g_viewFade{false};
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

// A few texels of the live capture's corner, where nothing but a full-frame fade draws, stretched over the view.
constexpr uint32_t kFadeSample = 4; // clear of any menu art
void fill_fade(const vr::HudElementFrame& f, vr::HudElementPlan* out) {
    fill_full_view(f, out);
    uint32_t* rect = out->quad[0].rect;
    rect[0] = rect[1] = kFadeSample / 2;
    rect[2] = rect[3] = kFadeSample / 2 + kFadeSample;
}

// #204: the fade over the main menu's scene. The live capture holds the menu under the fade, so put whole over the
// view it showed the menu full view until the fade grew dark. Instead the menu stays on its screen with the capture
// core kept before the fade (no fade in it), and over everything goes the fade alone: the world and the menu darken alike.
// False = no screen parked, no room or no kept capture: the caller puts the whole capture over the view as before.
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
    fill_fade(f, &s_fade);
    out->quad[out->quads++] = s_fade.quad[0]; // last: over the menu and the plate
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
    if (g_viewFade.load(std::memory_order_relaxed) && maxQuads >= 1 && f.texW >= 2 * kFadeSample && f.texH >= 2 * kFadeSample) {
        fill_fade(f, out);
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
        // In the world, as the flat screen's corners are rounded (F10 HUD & Menus > Screen corner rounding).
        // The main menu over its live scene stands in it. Its list is a small part of the picture: larger, and just below
        // the horizon. Its pages fill the picture and keep the panel's size.
        const bool scene = riding && menu_scene::active();
        active = (photoCard || scene || g_screenAnchor[riding].load(std::memory_order_relaxed) == 2) &&
                 hudel::build_screen_plan(&g_screenPark, f, out);
        if (active) {
            out->quad[0].cornerFrac = bvr::cube_snapshot::screen_corner();
            if (photoCard) camera_render::draw_card_photo(f.ctx, f.tex, f.texW, f.texH);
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

        hudel::Live live;
        AcquireSRWLockShared(&g_liveLock);
        live = g_live;
        ReleaseSRWLockShared(&g_liveLock);
        static hudel::ElementCfg cfg[hudel::kPlanned]; // render thread only; too big for the stack frame
        for (hudel::ElementCfg& c : cfg) c = hudel::ElementCfg{};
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
                case hudel::kWeaponInHand: cfg[i].active = !plasmid; break;
                case hudel::kPlasmidInHand: cfg[i].active = plasmid; break;
                case hudel::kWheelOpen: cfg[i].active = wheel; break;
                case hudel::kNeedleMeter:
                    cfg[i].active = g_needles.load(std::memory_order_relaxed) &&
                                    !g_needlesOffWheel.load(std::memory_order_relaxed);
                    break;
                default: cfg[i].active = true; break;
            }
            cfg[i].overGroups = kRows[i].state == hudel::kNeedleMeter;
            hudel::apply_live(live, i, &cfg[i]);
        }
        for (int x = 0; x < hudel::kExtras; ++x) hudel::extra_row(live, x, &cfg[kCount + x]);
        // The challenge timer is drawn over the bars' box: it goes to the hand with them, and stays if they are hidden.
        const int bars = cfg[row_index("Health")].anchor;
        if (bars != hudel::kOff) cfg[kCount + hudel::kChallengeTimer].anchor = bars;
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
        const int ip = row_index("Prompt");
        if (cfg[ip].anchor == hudel::kThing) {
            static bool s_behind = false; // the panel, in the last frame
            float thing[3];
            if (focus_spot::get(thing) && hudel::thing_pose(hudel::kPromptAt, cfg[ip].rect, f, thing, cfg[ip].scale, &cfg[ip])) {
                hudel::clear_of_panel(cfg[ip].rect, f, &cfg[ip], &s_behind);
                hudel::prompt_parts(live.newDiary, &cfg[ip]);
            } else {
                cfg[ip].anchor = hudel::kWindow;
            }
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
        active = hudel::build_plan(cfg, hudel::kPlanned, hand, &g_park, *pf, maxQuads, out, &st,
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
    static const char* const kAnchorNames[] = {"panel", "hidden", "world", "left hand", "right hand", "at the thing"};
    return a >= 0 && a < hudel::kAnchorCount ? kAnchorNames[a] : "?";
}

} // namespace

void init() {
    load_rects();
    vr::set_hud_elements_provider(&provide);
    BVR_LOG("[hudel] %d HUD pieces registered; every one starts on the HUD panel (F10 > HUD & Menus > HUD pieces)",
            kCount);
}

void set_plasmid_in_hand(bool plasmid) { g_plasmidInHand.store(plasmid, std::memory_order_relaxed); }

bool screen_rides(int panelKind) {
    return panelKind >= 1 && panelKind <= 4 && g_screenAnchor[panelKind].load(std::memory_order_relaxed) != 0;
}

void set_riding_screen(int panelKind) { g_riding.store(panelKind, std::memory_order_relaxed); }
void set_photo_card(bool up) { g_photoCard.store(up, std::memory_order_relaxed); }
bool photo_card_up() {
    return g_photoCard.load(std::memory_order_relaxed) && !g_riding.load(std::memory_order_relaxed);
}
void note_hud_call(const char* method) {
    if (g_ownNeedleCall || !method || (method[0] != 'S' && method[0] != 'H' && method[0] != 'I')) return;
    bool on;
    if (!strcmp(method, "ShowNeedleMeter")) on = true;
    else if (!strcmp(method, "HideNeedleMeter") || !strcmp(method, "InitializeMovie")) on = false;
    else return;
    if (g_needles.exchange(on, std::memory_order_relaxed) != on) BVR_LOG("[hudel] the boss fight's needles %s", on ? "are shown" : "are hidden");
}
void note_hud_hands(bool plasmid) { g_hudToldPlasmid = plasmid; }
void keep_ammo_with_gun(void* gameHands) {
    bool gun = false;
    if (!g_hudToldPlasmid || !gameHands || !script::get_bool(gameHands, L"bIsInWeaponMode", &gun) ||
        !hudel::ammo_row_lost(g_hudToldPlasmid, gun))
        return;
    struct { int32_t name[2]; void* ret; int32_t pad[4]; } movie{{script::name_index("HUD"), 0}, nullptr, {}};
    struct Text { const wchar_t* data; int32_t num, max; };
    struct { Text method, arg; int32_t pad[4]; } p{{L"SetActiveHands", 15, 15}, {L"Weapon", 7, 7}, {}};
    const bool ok = movie.name[0] >= 0 && script::call(screens::gui_controller(), "GetPlayingMovie", &movie) && movie.ret &&
                    script::call(movie.ret, "CallMethodString", &p);
    g_hudToldPlasmid = false; // asked once, also if it failed
    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        BVR_LOG("[hudel] the second hands put a plasmid in the ammo's slot - the ammo asked back: %s", ok ? "yes" : "FAILED");
    }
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
void on_movie_advanced(void* movie) {
    if (!strstr(screens::top_movie(), "HUDRadial") && !strstr(screens::top_movie(), "HUDPC")) return;
    hudel::Live m;
    __try {
        void* iface = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + patterns::kFlashMovieInterfaceOffset);
        if (!iface) __leave;
        using GetVariableFn = const char*(__thiscall*)(void*, const char* path);
        using SetVariableFn = void(__thiscall*)(void*, const char* path, const char* value);
        void** vtable = *reinterpret_cast<void***>(iface);
        const auto get = reinterpret_cast<GetVariableFn>(vtable[patterns::kMovieInterfaceGetVariableSlot]);
        const auto set = reinterpret_cast<SetVariableFn>(vtable[patterns::kMovieInterfaceSetVariableSlot]);
        if (memcmp(vtable[patterns::kMovieInterfaceGetVariableSlot], patterns::kMovieInterfaceGetVariableHead,
                   sizeof patterns::kMovieInterfaceGetVariableHead) != 0 ||
            memcmp(vtable[patterns::kMovieInterfaceSetVariableSlot], patterns::kMovieInterfaceSetVariableHead,
                   sizeof patterns::kMovieInterfaceSetVariableHead) != 0)
            __leave;
        auto number = [&](const char* path) {
            const char* v = get(iface, path);
            return v ? static_cast<float>(atof(v)) : 0.0f;
        };
        auto playing = [&](const char* path) { return number(path) > 1.0f; }; // a resting clip stands on its first frame
        auto visible = [&](const char* path) { const char* v = get(iface, path); return v && !strcmp(v, "true"); };
        const float rest = number("_root.logHolderDefaultY");
        if (rest <= 0.0f) __leave; // not set up yet
        // For subtitles the movie raises the ammo, the plasmid and the radio 100 pixels, which leaves a diary's title
        // under the first line. 120 clears it.
        if (number("_root.SubYOffset") == 100.0f) set(iface, "_root.SubYOffset", "120");
        m.subtitles = playing("_root.centerBox.subtitleTextHolder._currentframe");
        m.areaName = playing("_root.centerBox.AreaNameMovie._currentframe");
        // The area name's backing runs under the ammo, the plasmid and the radio, and pixels drawn over each other cannot
        // be taken apart. The movie makes room for subtitles only, so the mod does it here, the same way.
        static bool s_raised = false;
        const bool raise = m.areaName && !m.subtitles;
        if (raise || s_raised) {
            const float up = raise ? number("_root.SubYOffset") : 0.0f;
            static constexpr const char* kRaised[][2] = {{"_root.rightBox.logHolder._y", "_root.logHolderDefaultY"},
                                                         {"_root.ammoScrollBar._y", "_root.ammoScrollBarDefaultY"},
                                                         {"_root.CurrentAbilityName._y", "_root.CurrentAbilityNameDefaultY"}};
            if (!m.subtitles)
                for (const auto& p : kRaised) {
                    char y[32];
                    sprintf_s(y, "%.2f", number(p[1]) - up);
                    set(iface, p[0], y);
                }
            s_raised = raise;
        }
        m.liftForArea = raise;
        m.lift = (rest - number("_root.rightBox.logHolder._y")) / hudel::kStageH;
        if (m.lift < 0.0f || m.lift > 0.3f) m.lift = 0.0f;
        if (m.subtitles) m.subtitleW = number("_root.centerBox.subtitleTextHolder.TextContents.subtitleBoxTextBox.textWidth");
        m.hint = playing("_root.centerBox.trainingTextHolder._currentframe");
        if (m.hint) m.hintW = number("_root.centerBox.trainingTextHolder.TextContents.trainingBoxTextBox.textWidth");
        for (int line = 0; line < 6 && !m.pickups; ++line) {
            char path[64];
            sprintf_s(path, "_root.rightBox.chatBoxMovie.ChatMovie%d._currentframe", line);
            m.pickups = playing(path);
        }
        // The prompt and the goal's text reach between the wheel's discs, and that part went to the hand with them, as large as
        // they are. The game is paused then and the prompt cannot be used, so both hide until the wheel has faded.
        static ULONGLONG s_wheelUntil = 0; // as the provider's close lease (250 ms), and a frame or two
        const ULONGLONG now = GetTickCount64();
        if (wheel_state::open_kind() >= 0) s_wheelUntil = now + 300;
        static constexpr const char* kUnderWheel[] = {"_root.centerBox.focusArea._visible", "_root.centerBox.ReRoll._visible",
                                                      "_root.centerBox.trainingTextHolder._visible"};
        static hudel::ClipOffWheel s_clips[std::size(kUnderWheel)];
        for (size_t i = 0; i < std::size(kUnderWheel); ++i) {
            const int to = s_clips[i].step(iface, now < s_wheelUntil, visible(kUnderWheel[i]));
            if (to >= 0) set(iface, kUnderWheel[i], to ? "true" : "false");
        }
        m.radio = playing("_root.rightBox.logHolder._currentframe");
        m.escort = visible("_root.GathererHealth._visible");
        m.timer = playing("_root.flipTimer._currentframe");
        m.challengeTimer = visible("_root.dlcTimerMovie._visible");
        m.newDiary = playing("_root.rightBox.UnreadLogsIndicator._currentframe") ||
                     playing("_root.rightBox.UnreadLogsIndicator_console._currentframe") ||
                     playing("_root.rightBox.QuestUnreadLogsIndicator._currentframe");
        // These fade out on frames 11 to 42 and then rest, unseen, on the last one, 43.
        for (const char* path : {"_root.centerBox.GathererSaveFocus._currentframe", "_root.centerBox.GathererKillFocus._currentframe",
                                 "_root.centerBox.GathererCollectFocus._currentframe"})
            m.choice |= playing(path) && number(path) < 43.0f;
        m.ammo = visible("_root.ammoScrollBar._visible");
        m.ammoW = number("_root.ammoScrollBar.SelectedAmmoIcon.description.holder.nText.textWidth");
        m.plasmidW = number("_root.CurrentAbilityName.holder.abilityName.textWidth");
        m.known = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m = hudel::Live{};
    }
    AcquireSRWLockExclusive(&g_liveLock);
    g_live = m;
    ReleaseSRWLockExclusive(&g_liveLock);
}
void set_full_view(bool on) { g_fullView.store(on, std::memory_order_relaxed); }
void set_view_fade(bool on) {
    if (g_viewFade.exchange(on, std::memory_order_relaxed) != on)
        BVR_LOG("[hudel] a fade %s", on ? "covers the whole view, the HUD hides" : "is over, the HUD is back");
}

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
        if (a < 0 || a >= hudel::kAnchorCount || (a == hudel::kThing && id != S::HudElPrompt)) return false;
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
