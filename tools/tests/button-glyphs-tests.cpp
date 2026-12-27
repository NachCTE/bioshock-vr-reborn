// button-glyphs-tests.cpp - the mod's controller icons (src/game/bioshock1r/button_glyphs.h): every icon draws
// something, within the frame, and differs from every other; and a preview sheet for a person to look at,
// build\host-tests\button-glyphs.png (each icon at 2x on a dark and a light band, then at the game's 64 px).
#include "game/bioshock1r/button_glyphs.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace g = bvr::b1r::button_glyphs;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, int icon) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL icon %d: %s\n", icon, what);
    }
}

// A minimal PNG: one IDAT of stored (uncompressed) deflate blocks.
static uint32_t crc(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}
static void be32(std::vector<uint8_t>& v, uint32_t x) {
    for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s));
}
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    be32(out, static_cast<uint32_t>(data.size()));
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    be32(out, crc(td.data(), td.size()) ^ 0xFFFFFFFFu);
}
static bool write_png(const char* path, int w, int h, const std::vector<uint8_t>& rgba) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgba.begin() + y * w * 4, rgba.begin() + (y + 1) * w * 4);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    for (size_t i = 0; i < raw.size(); i += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - i);
        z.push_back(i + n == raw.size() ? 1 : 0);
        z.push_back(static_cast<uint8_t>(n));
        z.push_back(static_cast<uint8_t>(n >> 8));
        z.push_back(static_cast<uint8_t>(~n));
        z.push_back(static_cast<uint8_t>(~n >> 8));
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    be32(z, (b << 16) | a);
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    be32(ihdr, static_cast<uint32_t>(w));
    be32(ihdr, static_cast<uint32_t>(h));
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", {});
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return false;
    fwrite(png.data(), 1, png.size(), f);
    fclose(f);
    return true;
}

int main(int argc, char** argv) {
    const int n = static_cast<int>(g::Icon::Count), S = g::kSize;
    std::vector<std::vector<uint8_t>> icons(n, std::vector<uint8_t>(S * S * 4));
    for (int i = 0; i < n; ++i) {
        g::draw(static_cast<g::Icon>(i), icons[i].data());
        int opaque = 0, edge = 0;
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const uint8_t a = icons[i][(y * S + x) * 4 + 3];
                if (a > 128) ++opaque;
                if (a > 0 && (x == 0 || y == 0 || x == S - 1 || y == S - 1)) ++edge;
            }
        check(opaque > S * S / 5, "draws a body", i);
        check(edge == 0, "stays inside the frame", i);
        for (int j = 0; j < i; ++j) check(icons[i] != icons[j], "differs from an earlier icon", i);
    }
    // The sticks: the click has its own icon, not the stick's.
    {
        const struct {
            const char* sprite;
            g::Icon want;
        } kWant[] = {{"Button_LS", g::Icon::StickL},     {"Button_LS_Click", g::Icon::StickClickL},
                     {"Button_LS_DNA", g::Icon::StickL}, {"Button_RS", g::Icon::StickR},
                     {"Button_RS_Click", g::Icon::StickClickR}};
        for (const auto& w : kWant) {
            g::Icon got = g::Icon::Count;
            const bool known = g::stick_icon(w.sprite, &got);
            if (!known || got != w.want) printf("  %s: icon %d, want %d\n", w.sprite, static_cast<int>(got), static_cast<int>(w.want));
            check(known && got == w.want, "is the stick's icon", static_cast<int>(w.want));
        }
        g::Icon got = g::Icon::Count;
        check(!g::stick_icon("Button_LB", &got) && got == g::Icon::Count, "control: a bumper is not a stick", -1);
    }
    // Steam Frame: each pad button shows the button that sends it there, on the hand that has it.
    {
        const struct {
            const char* sprite;
            g::Icon want;
        } kWant[] = {{"Button_A", g::Icon::FrameA},     {"Button_B", g::Icon::FrameB},   {"Button_X", g::Icon::FrameX},
                     {"Button_Y", g::Icon::FrameY},     {"Button_LB", g::Icon::BumperL}, {"Button_RB", g::Icon::BumperR},
                     {"Button_Start", g::Icon::FrameMenu}, {"Button_Back", g::Icon::View},  {"Button_DPad", g::Icon::DPad},
                     {"Button_DPad_Up", g::Icon::DPad}};
        for (const auto& w : kWant) {
            g::Icon got = g::Icon::Count;
            const bool known = g::frame_icon(w.sprite, &got);
            if (!known || got != w.want) printf("  %s: icon %d, want %d\n", w.sprite, static_cast<int>(got), static_cast<int>(w.want));
            check(known && got == w.want, "is the Steam Frame's button", static_cast<int>(w.want));
        }
        g::Icon got = g::Icon::Count;
        check(!g::frame_icon("Button_LT", &got) && got == g::Icon::Count, "control: a trigger is the same on both", -1);
        // The hand badge is what makes a letter a Touch button: a pixel of it, outside the Frame's round button.
        auto badge = [&](g::Icon i) { return icons[static_cast<int>(i)][(8 * S + 56) * 4 + 3] > 128; };
        for (const g::Icon i : {g::Icon::FrameA, g::Icon::FrameB, g::Icon::FrameX, g::Icon::FrameY})
            check(!badge(i), "a Steam Frame letter has no hand badge", static_cast<int>(i));
        for (const g::Icon i : {g::Icon::A, g::Icon::B, g::Icon::X, g::Icon::Y})
            check(badge(i), "control: a Touch letter has its hand badge", static_cast<int>(i));
        // SteamVR's settings, as it writes them.
        check(g::steamvr_knows_frame(R"({"LastKnown" : { "HMDManufacturer" : "Valve", "HMDModel" : "Deckard MP" }})"),
              "SteamVR's last headset is a Steam Frame", -1);
        check(!g::steamvr_knows_frame(R"({"LastKnown" : { "HMDModel" : "Oculus Quest 3" }, "x" : "Deckard"})"),
              "control: another headset is not", -1);
        check(!g::steamvr_knows_frame("") && !g::steamvr_knows_frame("\"HMDModel\"") && !g::steamvr_knows_frame("\"HMDModel\" : \"Deck"),
              "control: no settings, or cut short", -1);
        check(g::kArtIcons == 15, "the stylized art's cells are the Touch icons", -1);
    }
    // NEGATIVE CONTROL: an empty canvas is caught by the body check's rule
    {
        std::vector<uint8_t> empty(S * S * 4, 0);
        int opaque = 0;
        for (int p = 0; p < S * S; ++p) opaque += empty[p * 4 + 3] > 128;
        check(!(opaque > S * S / 5), "control: an empty icon has no body", -1);
    }
    // The preview: rows of n icons at 2x on a dark band, then on a light band, then at 1x.
    const int cell = 2 * S + 8, w = n * cell, h = cell * 2 + S + 16;
    std::vector<uint8_t> sheet(w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t bg = y < cell ? 40 : y < 2 * cell ? 200 : 90;
            uint8_t* p = &sheet[(y * w + x) * 4];
            p[0] = p[1] = p[2] = bg;
            p[3] = 255;
        }
    auto blit = [&](int i, int ox, int oy, int scale) {
        for (int y = 0; y < S * scale; ++y)
            for (int x = 0; x < S * scale; ++x) {
                const uint8_t* s = &icons[i][((y / scale) * S + x / scale) * 4];
                uint8_t* d = &sheet[((oy + y) * w + ox + x) * 4];
                for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>((s[k] * s[3] + d[k] * (255 - s[3])) / 255);
            }
    };
    for (int i = 0; i < n; ++i) {
        blit(i, i * cell + 4, 4, 2);
        blit(i, i * cell + 4, cell + 4, 2);
        blit(i, i * cell + 4 + S / 2, 2 * cell + 8, 1);
    }
    const char* out = argc > 1 ? argv[1] : "button-glyphs.png";
    check(write_png(out, w, h, sheet), "the preview was written", -1);
    printf("button-glyphs: %d checks, %d failed (preview %s)\n", g_checks, g_fails, out);
    return g_fails ? 1 : 0;
}
