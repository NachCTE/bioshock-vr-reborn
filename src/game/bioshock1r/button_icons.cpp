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

struct Patch {
    uint64_t offset = 0; // in the file: the DXT5 payload of the bitmap tag
    std::vector<uint8_t> data;
    std::string sprite;
};
std::vector<Patch> g_patches;

std::mutex g_mutex;
std::set<HANDLE> g_handles; // the game's open handles to sharedlibrary.swf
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

bool load_art() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&load_art), &module);
    HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(310), MAKEINTRESOURCEW(10));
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
        constexpr int kCount = static_cast<int>(glyph::Icon::Count);
        if (stream && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
            SUCCEEDED(f->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) &&
            SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(f->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                       WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(conv->GetSize(&w, &h)) && w == kArtCell * kCount && h == kArtCell) {
            g_art.resize(static_cast<size_t>(w) * h * 4);
            ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(g_art.size()), g_art.data()));
            if (!ok) g_art.clear();
        }
        for (IUnknown* u : {static_cast<IUnknown*>(conv), static_cast<IUnknown*>(frame), static_cast<IUnknown*>(dec),
                            static_cast<IUnknown*>(f), static_cast<IUnknown*>(stream)})
            if (u) u->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}

// The icon at w x h, DXT5: resampled (bilinear) from the stylized art's 128 x 128 cell when it is loaded, else from the
// simple icon drawn at 64 x 64.
std::vector<uint8_t> encoded_icon(glyph::Icon icon, int w, int h) {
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
    std::vector<uint8_t> out(static_cast<size_t>(w) * h);
    dxt::encode(img.data(), w, h, out.data());
    return out;
}

// ---- the hooks ----------------------------------------------------------------------------------------------------

using CreateFileWFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using ReadFileFn = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using CloseHandleFn = BOOL(WINAPI*)(HANDLE);
CreateFileWFn g_createFile = nullptr;
ReadFileFn g_readFile = nullptr;
CloseHandleFn g_closeHandle = nullptr;

bool is_shared_library(LPCWSTR path) {
    if (!path) return false;
    const size_t n = wcslen(path);
    static const wchar_t kName[] = L"\\sharedlibrary.swf";
    const size_t k = sizeof kName / sizeof kName[0] - 1;
    if (n < k) return false;
    const wchar_t* tail = path + n - k;
    return _wcsicmp(tail, kName) == 0 || (_wcsicmp(tail + 1, kName + 1) == 0 && tail[0] == L'/');
}

HANDLE WINAPI create_file(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags,
                          HANDLE tmpl) {
    const HANDLE h = g_createFile(path, access, share, sa, disp, flags, tmpl);
    if (h != INVALID_HANDLE_VALUE && is_shared_library(path)) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_handles.insert(h);
        BVR_LOG("[icons] the game opened sharedlibrary.swf (handle %p%s) - its button glyphs will be the mod's icons", h,
                (flags & FILE_FLAG_OVERLAPPED) ? ", OVERLAPPED" : "");
    }
    return h;
}

BOOL WINAPI read_file(HANDLE h, LPVOID buf, DWORD want, LPDWORD got, LPOVERLAPPED ov) {
    bool ours = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        ours = g_handles.count(h) != 0;
    }
    if (!ours) return g_readFile(h, buf, want, got, ov);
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
            const uint64_t a = std::max<uint64_t>(pos, p.offset), b = std::min<uint64_t>(pos + n, p.offset + p.data.size());
            if (a >= b) continue;
            memcpy(static_cast<uint8_t*>(buf) + (a - pos), p.data.data() + (a - p.offset), static_cast<size_t>(b - a));
            ++hits;
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        ++g_reads;
        g_patchedRanges += hits;
        if (hits)
            BVR_LOG("[icons] a read of sharedlibrary.swf (%lu bytes at %llu): %u icon range(s) put in (%u so far)", n,
                    static_cast<unsigned long long>(pos), hits, g_patchedRanges);
    } else if (!ok && GetLastError() == ERROR_IO_PENDING) {
        BVR_LOG("[icons] an ASYNC read of sharedlibrary.swf - not patched (the game keeps its glyphs for it)");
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
    wchar_t exe[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return false;
    std::wstring path(exe);
    for (int i = 0; i < 3; ++i) path = path.substr(0, path.find_last_of(L"\\/")); // ...\Build\Final\x.exe -> game root
    path += L"\\ContentBaked\\pc\\FlashMovies\\sharedlibrary.swf";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        BVR_LOG("[icons] %ls not found - the game keeps its button glyphs", path.c_str());
        return false;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    std::vector<uint8_t> b(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    const bool read = !b.empty() && ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &got, nullptr) && got == b.size();
    CloseHandle(f);
    if (!read || b.size() < 32 || memcmp(b.data(), "FWS", 3) != 0) {
        BVR_LOG("[icons] sharedlibrary.swf is not an uncompressed SWF this reads - the game keeps its button glyphs");
        return false;
    }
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
