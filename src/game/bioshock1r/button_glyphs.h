#pragma once
// 2026-12-12: THE MOD'S OWN CONTROLLER ICONS - a Quest Touch icon set drawn in code (no game art), at the size of the
// game's own button glyphs (64 x 64, the Button_* sprites in sharedlibrary.swf). Each icon says WHICH HAND by colour
// (left silver, right gold) and a small L / R badge, and WHAT by its shape:
//   A B X Y          a letter in a round button, with its hand's badge (Steam Frame: no badge, all four are on the right)
//   triggers, grips  a trigger / grip shape labelled LT RT / LG RG
//   sticks           a stick with four arrows (L / R), and its click (L3 / R3) with press rings
//   menu             the menu (pause) button, three lines - left hand
//   thumb rests      the rest pad with touch waves (L / R)
// Pure code: RGBA (straight alpha) into a caller's buffer. Host suite tools\tests\button-glyphs-tests.cpp, which also
// writes a preview sheet into build\host-tests\.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace bvr::b1r::button_glyphs {

constexpr int kSize = 64;

enum class Icon : int {
    A, B, X, Y,
    TriggerL, TriggerR, GripL, GripR,
    StickL, StickR, StickClickL, StickClickR,
    Menu, ThumbRestL, ThumbRestR,
    // Steam Frame: all four face buttons and the menu button are on the right controller, the left one has a d-pad and a
    // view button, and both have bumpers. Drawn only: the stylized art stops at ThumbRestR.
    FrameA, FrameB, FrameX, FrameY, FrameMenu, BumperL, BumperR, DPad, View,
    Count
};
constexpr int kArtIcons = static_cast<int>(Icon::ThumbRestR) + 1;

// The icon of a stick's sprite: Button_LS, Button_LS_Click, Button_LS_DNA, and the same for RS.
inline bool stick_icon(const char* sprite, Icon* icon) {
    const bool left = std::strncmp(sprite, "Button_LS", 9) == 0;
    if (!left && std::strncmp(sprite, "Button_RS", 9) != 0) return false;
    const bool click = std::strcmp(sprite + 9, "_Click") == 0;
    *icon = click ? (left ? Icon::StickClickL : Icon::StickClickR) : (left ? Icon::StickL : Icon::StickR);
    return true;
}

// The icon of a Button_* sprite with Steam Frame controllers, whose buttons go straight to the same button on the pad
// (openxr_input.cpp g_direct), past the Touch button map. False = the sprite is no different there.
inline bool frame_icon(const char* sprite, Icon* icon) {
    static constexpr struct {
        const char* sprite;
        Icon icon;
    } kFrame[] = {{"Button_A", Icon::FrameA},      {"Button_B", Icon::FrameB},     {"Button_X", Icon::FrameX},
                  {"Button_Y", Icon::FrameY},      {"Button_LB", Icon::BumperL},   {"Button_RB", Icon::BumperR},
                  {"Button_Start", Icon::FrameMenu}, {"Button_Back", Icon::View}};
    for (const auto& f : kFrame)
        if (std::strcmp(sprite, f.sprite) == 0) {
            *icon = f.icon;
            return true;
        }
    if (std::strncmp(sprite, "Button_DPad", 11) != 0) return false;
    *icon = Icon::DPad;
    return true;
}

// SteamVR's settings (steamvr.vrsettings) name the last headset it ran, as "HMDModel" in "LastKnown". "Deckard" is the
// Steam Frame.
inline bool steamvr_knows_frame(std::string_view settings) {
    size_t at = settings.find("\"HMDModel\"");
    if (at == std::string_view::npos) return false;
    at = settings.find('"', at + 10); // the value's opening quote
    if (at == std::string_view::npos) return false;
    const std::string_view model = settings.substr(at + 1, settings.find('"', at + 1) - at - 1);
    return model.find("Deckard") != std::string_view::npos || model.find("Frame") != std::string_view::npos;
}

namespace detail {

struct Rgb {
    float r, g, b;
};
// The games' art-deco brass and steel (2026-12-12, the owner's pick): the left hand silver, the right gold, on a warm
// near-black with cream marks.
constexpr Rgb kLeft{0.76f, 0.78f, 0.82f};   // silver
constexpr Rgb kRight{0.85f, 0.66f, 0.30f};  // gold
constexpr Rgb kBody{0.11f, 0.095f, 0.085f}; // the button's face
constexpr Rgb kInk{0.97f, 0.93f, 0.82f};    // letters and marks
constexpr Rgb kOutline{0.03f, 0.025f, 0.02f}; // a thin dark edge, so the silver reads on a light background too
constexpr float kOutlinePx = 1.6f;

struct Canvas {
    float px[kSize * kSize][4] = {}; // premultiplied while drawing
    // Paints colour c over the canvas wherever the signed distance d(x, y) (pixels, < 0 inside) says, with a one-pixel
    // anti-aliased edge.
    template <class Dist>
    void fill(const Rgb& c, float alpha, Dist d) {
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x) {
                const float cov = std::clamp(0.5f - d(x + 0.5f, y + 0.5f), 0.0f, 1.0f) * alpha;
                if (cov <= 0.0f) continue;
                float* p = px[y * kSize + x];
                p[0] = c.r * cov + p[0] * (1.0f - cov);
                p[1] = c.g * cov + p[1] * (1.0f - cov);
                p[2] = c.b * cov + p[2] * (1.0f - cov);
                p[3] = cov + p[3] * (1.0f - cov);
            }
    }
};

inline float len(float x, float y) { return std::sqrt(x * x + y * y); }
inline float circle(float x, float y, float cx, float cy, float r) { return len(x - cx, y - cy) - r; }
inline float ring(float x, float y, float cx, float cy, float r, float w) {
    return std::fabs(len(x - cx, y - cy) - r) - w * 0.5f;
}
inline float segment(float x, float y, float ax, float ay, float bx, float by, float w) {
    const float vx = bx - ax, vy = by - ay, wx = x - ax, wy = y - ay;
    const float l2 = vx * vx + vy * vy;
    const float t = l2 > 0.0f ? std::clamp((wx * vx + wy * vy) / l2, 0.0f, 1.0f) : 0.0f;
    return len(wx - vx * t, wy - vy * t) - w * 0.5f;
}
// An arc of radius r about (cx, cy) from angle a0 to a1 (degrees, 0 = +x, clockwise on screen: y grows down).
inline float arc(float x, float y, float cx, float cy, float r, float a0, float a1, float w) {
    const float kDeg = 3.14159265f / 180.0f;
    float a = std::atan2(y - cy, x - cx) / kDeg;
    while (a < a0) a += 360.0f;
    if (a <= a1) return std::fabs(len(x - cx, y - cy) - r) - w * 0.5f;
    const float e0 = len(x - (cx + r * std::cos(a0 * kDeg)), y - (cy + r * std::sin(a0 * kDeg)));
    const float e1 = len(x - (cx + r * std::cos(a1 * kDeg)), y - (cy + r * std::sin(a1 * kDeg)));
    return std::min(e0, e1) - w * 0.5f;
}
inline float round_rect(float x, float y, float cx, float cy, float hw, float hh, float r) {
    const float qx = std::fabs(x - cx) - hw + r, qy = std::fabs(y - cy) - hh + r;
    return len(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

// One letter's strokes in a box of half-height h centred on (cx, cy): the distance to the nearest stroke.
inline float letter(char ch, float x, float y, float cx, float cy, float h, float w) {
    // Unit coordinates: u across (-0.5 .. 0.5), v down (-0.7 .. 0.7); s scales them to pixels.
    const float s = h / 0.7f;
    auto S = [&](float u0, float v0, float u1, float v1) {
        return segment(x, y, cx + u0 * s, cy + v0 * s, cx + u1 * s, cy + v1 * s, w);
    };
    auto C = [&](float u, float v, float r, float a0, float a1) { return arc(x, y, cx + u * s, cy + v * s, r * s, a0, a1, w); };
    switch (ch) {
        case 'A': return std::min({S(-0.42f, 0.7f, 0.0f, -0.7f), S(0.0f, -0.7f, 0.42f, 0.7f), S(-0.24f, 0.18f, 0.24f, 0.18f)});
        case 'B':
            return std::min({S(-0.36f, -0.7f, -0.36f, 0.7f), S(-0.36f, -0.7f, 0.02f, -0.7f), C(0.02f, -0.35f, 0.35f, -90, 90),
                             S(0.02f, 0.0f, -0.36f, 0.0f), S(-0.36f, 0.0f, 0.06f, 0.0f), C(0.06f, 0.35f, 0.35f, -90, 90),
                             S(0.06f, 0.7f, -0.36f, 0.7f)});
        case 'X': return std::min(S(-0.42f, -0.7f, 0.42f, 0.7f), S(0.42f, -0.7f, -0.42f, 0.7f));
        case 'Y': return std::min({S(-0.42f, -0.7f, 0.0f, 0.0f), S(0.42f, -0.7f, 0.0f, 0.0f), S(0.0f, 0.0f, 0.0f, 0.7f)});
        case 'L': return std::min(S(-0.3f, -0.7f, -0.3f, 0.7f), S(-0.3f, 0.7f, 0.34f, 0.7f));
        case 'R':
            return std::min({S(-0.36f, -0.7f, -0.36f, 0.7f), S(-0.36f, -0.7f, 0.02f, -0.7f), C(0.02f, -0.35f, 0.35f, -90, 90),
                             S(0.02f, 0.0f, -0.36f, 0.0f), S(-0.02f, 0.0f, 0.38f, 0.7f)});
        case 'T': return std::min(S(-0.42f, -0.7f, 0.42f, -0.7f), S(0.0f, -0.7f, 0.0f, 0.7f));
        case 'G':
            return std::min({C(0.0f, 0.0f, 0.62f, 35, 325), S(0.06f, 0.06f, 0.5f, 0.06f), S(0.5f, 0.06f, 0.5f, 0.38f)});
        case '3': return std::min(C(0.0f, -0.35f, 0.35f, -160, 90), C(0.0f, 0.35f, 0.35f, -90, 160));
        default: return 1e9f;
    }
}
// A short string centred on (cx, cy), letters of half-height h, advance per letter adv.
inline float text(const char* t, float x, float y, float cx, float cy, float h, float w, float adv) {
    const int n = static_cast<int>(std::strlen(t));
    float d = 1e9f;
    for (int i = 0; i < n; ++i) d = std::min(d, letter(t[i], x, y, cx + (i - (n - 1) * 0.5f) * adv, cy, h, w));
    return d;
}

inline void badge(Canvas& c, const Rgb& side, bool left) {
    c.fill(kOutline, 0.9f, [](float x, float y) { return circle(x, y, 50.0f, 13.0f, 9.0f + kOutlinePx); });
    c.fill(kBody, 1.0f, [](float x, float y) { return circle(x, y, 50.0f, 13.0f, 9.0f); });
    c.fill(side, 1.0f, [](float x, float y) { return ring(x, y, 50.0f, 13.0f, 8.1f, 2.0f); });
    c.fill(kInk, 1.0f, [left](float x, float y) { return letter(left ? 'L' : 'R', x, y, 50.5f, 13.0f, 4.6f, 1.9f); });
}

} // namespace detail

// Draws `icon` into rgba (kSize * kSize * 4 bytes, straight alpha, rows top down).
inline void draw(Icon icon, uint8_t* rgba) {
    using namespace detail;
    Canvas c;
    auto face = [&](char ch, bool left) {
        const Rgb& side = left ? kLeft : kRight;
        c.fill(kOutline, 0.9f, [](float x, float y) { return circle(x, y, 29.0f, 35.0f, 24.8f + kOutlinePx); });
        c.fill(kBody, 1.0f, [](float x, float y) { return circle(x, y, 29.0f, 35.0f, 24.0f); });
        c.fill(side, 1.0f, [](float x, float y) { return ring(x, y, 29.0f, 35.0f, 23.0f, 3.6f); });
        c.fill(kInk, 1.0f, [ch](float x, float y) { return letter(ch, x, y, 29.0f, 35.0f, 12.0f, 4.0f); });
        badge(c, side, left);
    };
    // The Steam Frame's own buttons are a plain letter: with the badge they read as Touch buttons.
    auto frameFace = [&](char ch) {
        c.fill(kOutline, 0.9f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 27.5f + kOutlinePx); });
        c.fill(kBody, 1.0f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 27.0f); });
        c.fill(kRight, 1.0f, [](float x, float y) { return ring(x, y, 32.0f, 32.0f, 26.0f, 3.6f); });
        c.fill(kInk, 1.0f, [ch](float x, float y) { return letter(ch, x, y, 32.0f, 32.0f, 14.0f, 4.8f); });
    };
    auto label = [&](const char* t, float cy, float h) {
        c.fill(kInk, 1.0f, [t, cy, h](float x, float y) { return text(t, x, y, 32.0f, cy, h, 3.0f, h * 1.55f); });
    };
    switch (icon) {
        case Icon::A: face('A', false); break;
        case Icon::B: face('B', false); break;
        case Icon::X: face('X', true); break;
        case Icon::Y: face('Y', true); break;
        case Icon::FrameA: frameFace('A'); break;
        case Icon::FrameB: frameFace('B'); break;
        case Icon::FrameX: frameFace('X'); break;
        case Icon::FrameY: frameFace('Y'); break;
        case Icon::BumperL: case Icon::BumperR: {
            const bool left = icon == Icon::BumperL;
            const Rgb& side = left ? kLeft : kRight;
            auto body = [](float x, float y) { return round_rect(x, y, 32.0f, 32.0f, 26.0f, 14.0f, 10.0f); };
            c.fill(kOutline, 0.9f, [body](float x, float y) { return body(x, y) - 2.0f - kOutlinePx; });
            c.fill(kBody, 1.0f, body);
            c.fill(side, 1.0f, [body](float x, float y) { return std::fabs(body(x, y)) - 2.0f; });
            label(left ? "LB" : "RB", 32.0f, 8.0f);
            break;
        }
        case Icon::DPad: {
            auto body = [](float x, float y) {
                return std::min(round_rect(x, y, 32.0f, 32.0f, 26.0f, 9.5f, 4.0f), round_rect(x, y, 32.0f, 32.0f, 9.5f, 26.0f, 4.0f));
            };
            c.fill(kOutline, 0.9f, [body](float x, float y) { return body(x, y) - 2.0f - kOutlinePx; });
            c.fill(kBody, 1.0f, body);
            c.fill(kLeft, 1.0f, [body](float x, float y) { return std::fabs(body(x, y)) - 2.0f; });
            c.fill(kInk, 1.0f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 4.0f); });
            break;
        }
        case Icon::View:
            c.fill(kOutline, 0.9f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 26.0f + kOutlinePx); });
            c.fill(kBody, 1.0f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 25.5f); });
            c.fill(kLeft, 1.0f, [](float x, float y) { return ring(x, y, 32.0f, 32.0f, 24.5f, 3.4f); });
            // two windows, one over the other
            c.fill(kInk, 1.0f, [](float x, float y) { return std::fabs(round_rect(x, y, 28.0f, 28.0f, 9.0f, 7.0f, 1.5f)) - 1.5f; });
            c.fill(kBody, 1.0f, [](float x, float y) { return round_rect(x, y, 37.0f, 36.0f, 11.0f, 9.0f, 1.5f); });
            c.fill(kInk, 1.0f, [](float x, float y) { return std::fabs(round_rect(x, y, 37.0f, 36.0f, 9.0f, 7.0f, 1.5f)) - 1.5f; });
            break;
        case Icon::TriggerL: case Icon::TriggerR: {
            const bool left = icon == Icon::TriggerL;
            const Rgb& side = left ? kLeft : kRight;
            // A trigger: a tall body whose front face curves in, as the finger meets it.
            auto body = [](float x, float y) {
                const float r = round_rect(x, y, 32.0f, 33.0f, 18.0f, 24.0f, 9.0f);
                return std::max(r, -(circle(x, y, 2.0f, 34.0f, 14.0f)));
            };
            c.fill(kOutline, 0.9f, [body](float x, float y) { return body(x, y) - 2.0f - kOutlinePx; });
            c.fill(kBody, 1.0f, body);
            c.fill(side, 1.0f, [body](float x, float y) { return std::fabs(body(x, y)) - 2.0f; });
            label(left ? "LT" : "RT", 35.0f, 8.0f);
            break;
        }
        case Icon::GripL: case Icon::GripR: {
            const bool left = icon == Icon::GripL;
            const Rgb& side = left ? kLeft : kRight;
            auto body = [](float x, float y) { return round_rect(x, y, 32.0f, 33.0f, 18.0f, 25.0f, 13.0f); };
            c.fill(kOutline, 0.9f, [body](float x, float y) { return body(x, y) - 2.0f - kOutlinePx; });
            c.fill(kBody, 1.0f, body);
            c.fill(side, 1.0f, [body](float x, float y) { return std::fabs(body(x, y)) - 2.0f; });
            // the squeeze ribs
            c.fill(side, 0.55f, [](float x, float y) {
                return std::min({segment(x, y, 22, 14, 42, 14, 2.4f), segment(x, y, 22, 52, 42, 52, 2.4f)});
            });
            label(left ? "LG" : "RG", 33.0f, 7.5f);
            break;
        }
        case Icon::StickL: case Icon::StickR: case Icon::StickClickL: case Icon::StickClickR: {
            const bool left = icon == Icon::StickL || icon == Icon::StickClickL;
            const bool click = icon == Icon::StickClickL || icon == Icon::StickClickR;
            const Rgb& side = left ? kLeft : kRight;
            c.fill(kOutline, 0.9f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 27.5f + kOutlinePx); });
            c.fill(kBody, 1.0f, [](float x, float y) { return circle(x, y, 32.0f, 32.0f, 27.0f); });
            c.fill(side, 1.0f, [](float x, float y) { return ring(x, y, 32.0f, 32.0f, 26.0f, 3.0f); });
            if (click) {
                // press rings: the cap pushed in
                c.fill(side, 0.6f, [](float x, float y) { return ring(x, y, 32.0f, 32.0f, 20.0f, 2.0f); });
                c.fill(side, 0.35f, [](float x, float y) { return ring(x, y, 32.0f, 32.0f, 15.0f, 2.0f); });
                label(left ? "L3" : "R3", 32.0f, 7.0f);
            } else {
                // four arrows around the cap
                c.fill(kInk, 1.0f, [](float x, float y) {
                    float d = 1e9f;
                    const float tips[4][2] = {{32, 9}, {32, 55}, {9, 32}, {55, 32}};
                    const float dirs[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
                    for (int k = 0; k < 4; ++k) {
                        const float tx = tips[k][0], ty = tips[k][1], dx = dirs[k][0], dy = dirs[k][1];
                        d = std::min({d, segment(x, y, tx, ty, tx + dx * 6 + dy * 5, ty + dy * 6 + dx * 5, 2.6f),
                                      segment(x, y, tx, ty, tx + dx * 6 - dy * 5, ty + dy * 6 - dx * 5, 2.6f)});
                    }
                    return d;
                });
                label(left ? "L" : "R", 32.0f, 9.0f);
            }
            break;
        }
        case Icon::Menu: case Icon::FrameMenu: {
            const Rgb& side = icon == Icon::Menu ? kLeft : kRight;
            c.fill(kOutline, 0.9f, [](float x, float y) { return round_rect(x, y, 32.0f, 33.0f, 24.0f, 22.0f, 8.0f) - 2.0f - kOutlinePx; });
            c.fill(kBody, 1.0f, [](float x, float y) { return round_rect(x, y, 32.0f, 33.0f, 24.0f, 22.0f, 8.0f); });
            c.fill(side, 1.0f, [](float x, float y) { return std::fabs(round_rect(x, y, 32.0f, 33.0f, 24.0f, 22.0f, 8.0f)) - 2.0f; });
            c.fill(kInk, 1.0f, [](float x, float y) {
                return std::min({segment(x, y, 20, 23, 44, 23, 3.6f), segment(x, y, 20, 33, 44, 33, 3.6f),
                                 segment(x, y, 20, 43, 44, 43, 3.6f)});
            });
            break;
        }
        case Icon::ThumbRestL: case Icon::ThumbRestR: {
            const bool left = icon == Icon::ThumbRestL;
            const Rgb& side = left ? kLeft : kRight;
            auto pad = [](float x, float y) {
                const float dx = (x - 32.0f) / 22.0f, dy = (y - 40.0f) / 14.0f;
                return (std::sqrt(dx * dx + dy * dy) - 1.0f) * 14.0f;
            };
            c.fill(kOutline, 0.9f, [pad](float x, float y) { return pad(x, y) - 1.8f - kOutlinePx; });
            c.fill(kBody, 1.0f, pad);
            c.fill(side, 1.0f, [pad](float x, float y) { return std::fabs(pad(x, y)) - 1.8f; });
            // touch waves above the pad
            c.fill(kInk, 0.9f, [](float x, float y) { return arc(x, y, 32.0f, 30.0f, 10.0f, 215, 325, 2.6f); });
            c.fill(kInk, 0.6f, [](float x, float y) { return arc(x, y, 32.0f, 30.0f, 17.0f, 220, 320, 2.4f); });
            label(left ? "L" : "R", 41.0f, 7.0f);
            break;
        }
        default: break;
    }
    for (int p = 0; p < kSize * kSize; ++p) {
        const float a = c.px[p][3];
        for (int k = 0; k < 3; ++k) {
            const float v = a > 0.0f ? c.px[p][k] / a : 0.0f; // back to straight alpha
            rgba[p * 4 + k] = static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
        rgba[p * 4 + 3] = static_cast<uint8_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
}

} // namespace bvr::b1r::button_glyphs
