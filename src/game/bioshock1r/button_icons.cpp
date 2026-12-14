#include "button_icons.h"

#include "button_glyphs.h"
#include "button_prompts.h"
#include "dxt_encode.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"

#include <windows.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <xinput.h>
#include <MinHook.h>

#include <cstring>
#include <cwchar>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace bvr::b1r::button_icons {
namespace {

namespace glyph = button_glyphs;
using bvr::input::PadButton;

// The movies whose bitmaps change: the button glyphs, and the controls screen's controller picture.
enum File : int { kSharedLibrary, kControls, kFileCount };
const wchar_t* const kFileNames[kFileCount] = {L"sharedlibrary.swf", L"ControlsContainer.swf"};

struct Patch {
    int file = kSharedLibrary;
    uint64_t offset = 0; // in the file: the DXT5 payload of the bitmap tag
    std::vector<uint8_t> data;
    std::string sprite;
};
std::vector<Patch> g_patches;

std::mutex g_mutex;
std::map<HANDLE, int> g_handles; // the game's open handles to those movies -> File
uint32_t g_reads = 0, g_patchedRanges = 0;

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
            *icon = t.icon;
            return true;
        }
    return false;
}

// The icon for an exported sprite; false = leave the game's glyph.
bool icon_for(const std::string& sprite, glyph::Icon* icon) {
    using glyph::Icon;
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
    // ponytail: one bitmap serves both the stick and its click (Button_LS and Button_LS_Click share it), so it shows
    // the stick; the crouch prompt reads "L stick" rather than "L3". Split them if the game ever stops sharing it.
    if (sprite == "Button_LS") { *icon = Icon::StickL; return true; }
    if (sprite == "Button_RS") { *icon = Icon::StickR; return true; }
    if (sprite == "Button_Start" || sprite == "Button_Back") { *icon = Icon::Menu; return true; }
    // The d-pad's jobs (ammo type, hints) are the right stick click held + a flick in this mod's default controls.
    if (sprite.rfind("Button_DPad", 0) == 0) { *icon = Icon::StickClickR; return true; }
    return false;
}

// ---- the stylized art ---------------------------------------------------------------------------------------------

// assets/ui/icons/buttons-stylized.png (RCDATA 310, tools\icon-atlas.py): one 128 x 128 cell per Icon, in enum order.
constexpr int kArtCell = 128;
std::vector<uint8_t> g_art; // RGBA, straight alpha; empty = draw the simple icons

// An RCDATA PNG of exactly w x h into `out` (RGBA, straight alpha).
bool load_png(int id, UINT wantW, UINT wantH, std::vector<uint8_t>& out) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&load_png), &module);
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
            SUCCEEDED(conv->GetSize(&w, &h)) && w == wantW && h == wantH) {
            out.resize(static_cast<size_t>(w) * h * 4);
            ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.size()), out.data()));
            if (!ok) out.clear();
        }
        for (IUnknown* u : {static_cast<IUnknown*>(conv), static_cast<IUnknown*>(frame), static_cast<IUnknown*>(dec),
                            static_cast<IUnknown*>(f), static_cast<IUnknown*>(stream)})
            if (u) u->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}

bool load_art() {
    return load_png(310, kArtCell * static_cast<int>(glyph::Icon::Count), kArtCell, g_art);
}

// The icon at w x h, RGBA: resampled (bilinear) from the stylized art's 128 x 128 cell when it is loaded, else from the
// simple icon drawn at 64 x 64.
std::vector<uint8_t> icon_rgba(glyph::Icon icon, int w, int h) {
    int size = glyph::kSize;
    std::vector<uint8_t> src;
    if (!g_art.empty()) {
        size = kArtCell;
        src.resize(static_cast<size_t>(size) * size * 4);
        const size_t stride = static_cast<size_t>(kArtCell) * static_cast<int>(glyph::Icon::Count) * 4;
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

// 2026-12-14: ControlsContainer.swf draws an Xbox pad photo from one 1024 x 1024 DXT5 bitmap (its top-left 768 x 768
// on screen, a bitmap pixel at screen (x + 576, y + 156) in the 16:9 layout), with the game's labels and orange lines
// pointing into it. The mod's picture: the owner's Quest controller art (RCDATA 311, tools\controls-art.py) with, at
// the end of each line, the icon of the Touch control that sends that pad button (icon_for, as the glyphs).
// Icon centres measured on a rendered frame of the screen (FFDec), just past each line's end.
constexpr int kControlsBitmap = 1024, kControlsArt = 768, kControlsIcon = 56;
const struct {
    const char* sprite; // the glyph whose icon that pad button gets
    int x, y;
} kControlsAnchors[] = {
    {"Button_LT", 166, 172}, {"Button_LB", 135, 253}, {"Button_RT", 596, 172}, {"Button_RB", 627, 253},
    {"Button_Back", 338, 405}, {"Button_DPadUp", 267, 521}, // map / help; ammo (the d-pad)
    {"Button_Y", 601, 339}, {"Button_B", 653, 387}, {"Button_A", 584, 446}, {"Button_X", 543, 389},
};

void over(std::vector<uint8_t>& dst, int dw, const uint8_t* src, int sw, int sh, int ox, int oy) {
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            const int dx = ox + x, dy = oy + y;
            if (dx < 0 || dy < 0 || dx >= dw || dy >= dw) continue;
            const uint8_t* s = src + (static_cast<size_t>(y) * sw + x) * 4;
            uint8_t* d = &dst[(static_cast<size_t>(dy) * dw + dx) * 4];
            const float sa = s[3] / 255.0f, da = d[3] / 255.0f, oa = sa + da * (1 - sa);
            if (oa <= 0) continue;
            for (int c = 0; c < 3; ++c) d[c] = static_cast<uint8_t>((s[c] * sa + d[c] * da * (1 - sa)) / oa + 0.5f);
            d[3] = static_cast<uint8_t>(oa * 255 + 0.5f);
        }
}

// The new picture, DXT5, for the patch.
std::vector<uint8_t> controls_picture() {
    std::vector<uint8_t> art, img(static_cast<size_t>(kControlsBitmap) * kControlsBitmap * 4, 0);
    if (load_png(311, kControlsArt, kControlsArt, art)) over(img, kControlsBitmap, art.data(), kControlsArt, kControlsArt, 0, 0);
    else BVR_LOG("[icons] the controller art did not load - the controls screen gets the icons alone");
    for (const auto& a : kControlsAnchors) {
        glyph::Icon icon;
        if (!icon_for(a.sprite, &icon)) continue;
        const std::vector<uint8_t> px = icon_rgba(icon, kControlsIcon, kControlsIcon);
        over(img, kControlsBitmap, px.data(), kControlsIcon, kControlsIcon, a.x - kControlsIcon / 2, a.y - kControlsIcon / 2);
    }
    std::vector<uint8_t> out(img.size() / 4);
    dxt::encode(img.data(), kControlsBitmap, kControlsBitmap, out.data());
    return out;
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
        BVR_LOG("[icons] the game opened %ls (handle %p%s) - its button art will be the mod's", kFileNames[file], h,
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
        for (const Patch& p : g_patches) {
            if (p.file != file) continue;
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
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        BVR_LOG("[icons] %ls not found - the game keeps its art there", path.c_str());
        return false;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    b.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    const bool read = !b.empty() && ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &got, nullptr) && got == b.size();
    CloseHandle(f);
    if (!read || b.size() < 32 || memcmp(b.data(), "FWS", 3) != 0) {
        BVR_LOG("[icons] %ls is not an uncompressed SWF this reads - the game keeps its art there", kFileNames[file]);
        return false;
    }
    return true;
}

// The controls screen's patch: its one 1024 x 1024 DXT5 bitmap (the pad photo) becomes controls_picture().
void add_controls_patch() {
    std::vector<uint8_t> b;
    if (!read_movie(kControls, b)) return;
    for (const Tag& t : tags(b, header_end(b), b.size())) {
        if (t.code != 512 || t.len < 10 || u16(b, t.body + 2) != kControlsBitmap || u16(b, t.body + 4) != kControlsBitmap ||
            u16(b, t.body + 6) != 4 || t.len - 10 != static_cast<size_t>(kControlsBitmap) * kControlsBitmap)
            continue;
        Patch p;
        p.file = kControls;
        p.offset = t.body + 10;
        p.data = controls_picture();
        p.sprite = "controls screen";
        g_patches.push_back(std::move(p));
        BVR_LOG("[icons] the controls screen's pad picture (bitmap %u) will show the Touch controllers", u16(b, t.body));
        return;
    }
    BVR_LOG("[icons] no 1024 x 1024 DXT5 picture in ControlsContainer.swf - the controls screen keeps the pad");
}

bool hook(const char* name, void* detour, void** original) {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    void* target = k32 ? reinterpret_cast<void*>(GetProcAddress(k32, name)) : nullptr;
    if (!target) return false;
    if (MH_CreateHook(target, detour, original) != MH_OK) return false;
    return MH_EnableHook(target) == MH_OK;
}

} // namespace

bool install() {
    if (!button_prompts::show_icons()) {
        BVR_LOG("[icons] off (F10 Controls > Buttons) - the game's own button glyphs");
        return false;
    }
    std::vector<uint8_t> b;
    if (!read_movie(kSharedLibrary, b)) return false;
    struct Bitmap {
        uint16_t w, h, fmt;
        size_t payload, len;
    };
    std::map<uint16_t, Bitmap> bitmaps;
    std::map<uint16_t, std::vector<uint16_t>> shapes;
    std::map<uint16_t, uint16_t> windowsChar; // sprite -> the character its WINDOWS frame places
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
                else if ((s.code == 26 || s.code == 70) && label == "WINDOWS" && (b[s.body] & 2) && !windowsChar.count(sprite))
                    windowsChar[sprite] = u16(b, s.body + (s.code == 70 ? 4 : 3));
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
    if (button_prompts::stylized_icons())
        BVR_LOG("[icons] style: %s", load_art() ? "stylized" : "stylized art failed to load - the simple icons");
    std::set<uint16_t> done;
    std::string summary;
    for (const auto& e : exports) {
        glyph::Icon icon;
        if (e.first.rfind("Button_", 0) != 0 || !icon_for(e.first, &icon)) continue;
        const auto wc = windowsChar.find(e.second);
        if (wc == windowsChar.end()) continue;
        const auto sh = shapes.find(wc->second);
        if (sh == shapes.end() || sh->second.empty()) continue;
        const auto bm = bitmaps.find(sh->second[0]);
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
    add_controls_patch();
    if (g_patches.empty()) {
        BVR_LOG("[icons] no Button_* glyph found in sharedlibrary.swf - the game keeps its button glyphs");
        return false;
    }
    if (!hook("CreateFileW", reinterpret_cast<void*>(&create_file), reinterpret_cast<void**>(&g_createFile)) ||
        !hook("ReadFile", reinterpret_cast<void*>(&read_file), reinterpret_cast<void**>(&g_readFile)) ||
        !hook("CloseHandle", reinterpret_cast<void*>(&close_handle), reinterpret_cast<void**>(&g_closeHandle))) {
        BVR_LOG("[icons] hooking the file reads failed - the game keeps its button glyphs");
        g_patches.clear();
        return false;
    }
    BVR_LOG("[icons] %zu glyph(s) ready to replace:%s", g_patches.size(), summary.c_str());
    return true;
}

} // namespace bvr::b1r::button_icons
