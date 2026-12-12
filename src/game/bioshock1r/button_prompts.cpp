#include "button_prompts.h"
#include "prompt_tags.h"

#include "core/input/xinput_bridge.h"
#include "core/util/log.h"

#include <windows.h>
#include <xinput.h>

#include <atomic>
#include <cstring>
#include <cwchar>
#include <limits>
#include <string>

namespace bvr::b1r::button_prompts {
namespace {

using bvr::input::PadButton;

std::atomic<bool> g_show{true};

// The game's pad actions a Touch button can be given (the F10 choice order).
constexpr uint16_t kActionBits[] = {0, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X,
                                    XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB};
constexpr int kActionCount = sizeof kActionBits / sizeof kActionBits[0];

int action_of(uint16_t bit) {
    for (int i = 0; i < kActionCount; ++i)
        if (kActionBits[i] == bit) return i;
    return -1;
}

PadButton button_of(menu::Setting id) {
    using S = menu::Setting;
    switch (id) {
        case S::TouchA: return PadButton::A;
        case S::TouchB: return PadButton::B;
        case S::TouchX: return PadButton::X;
        case S::TouchY: return PadButton::Y;
        case S::TouchStickClickL: return PadButton::StickClickL;
        default: return PadButton::Count;
    }
}

// What the player presses for a pad button, for the game's tag `Button_<tag>`; empty = leave the tag alone.
std::string label_for(const char* tag) {
    struct Face {
        PadButton b;
        const char* glyph;
    };
    static const Face kFaces[] = {{PadButton::A, "A"}, {PadButton::B, "B"}, {PadButton::X, "X"}, {PadButton::Y, "Y"}};
    uint16_t bit = 0;
    if (!strcmp(tag, "A")) bit = XINPUT_GAMEPAD_A;
    else if (!strcmp(tag, "B")) bit = XINPUT_GAMEPAD_B;
    else if (!strcmp(tag, "X")) bit = XINPUT_GAMEPAD_X;
    else if (!strcmp(tag, "Y")) bit = XINPUT_GAMEPAD_Y;
    else if (!strcmp(tag, "LB") || !strcmp(tag, "RB")) {
        const bool left = tag[0] == 'L';
        const uint16_t want = left ? XINPUT_GAMEPAD_LEFT_SHOULDER : XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (bvr::input::pad_button_bit(PadButton::GripL) == want) return "[L-Grip]";
        if (bvr::input::pad_button_bit(PadButton::GripR) == want) return "[R-Grip]";
        return "";
    } else if (!strcmp(tag, "LT")) return "[L-Trigger]";
    else if (!strcmp(tag, "RT")) return "[R-Trigger]";
    // ponytail: a stick tag means both "move/look" and "click"; it reads as the stick itself, so a crouch moved off
    // the left stick click still shows the stick. Tell the two apart by the prompt's verb if that ever matters.
    else if (!strcmp(tag, "LS")) return "[L-Stick]";
    else if (!strcmp(tag, "RS")) return "[R-Stick]";
    else return "";
    for (const Face& f : kFaces)
        if (bvr::input::pad_button_bit(f.b) == bit) return std::string("<img src=Button_") + f.glyph + ">";
    if (bvr::input::pad_button_bit(PadButton::StickClickL) == bit) return "[L-Stick click]";
    if (bvr::input::pad_button_bit(PadButton::StickClickR) == bit) return "[R-Stick click]";
    return "[not on a button]";
}

bool readable_text(const void* p) {
    return p && !IsBadReadPtr(p, 2);
}

} // namespace

bool rewrite(const char* fmt, uint32_t* args, int count) {
    if (!fmt || !g_show.load(std::memory_order_relaxed) || !strchr(fmt, 's')) return false;
    // The rewritten strings, kept until the next call (the movie copies its arguments).
    static std::string s_narrow[4];
    static std::wstring s_wide[4];
    int used = 0, slot = 0;
    bool changed = false;
    for (const char* f = fmt; *f && slot < count; ++f) {
        if (*f != '%') continue;
        ++f;
        while (*f && strchr("-+ #0123456789.", *f)) ++f;
        bool wide = false;
        while (*f == 'l' || *f == 'h' || *f == 'L') {
            if (*f == 'l') wide = true;
            ++f;
        }
        switch (*f) {
            case '%': continue;
            case 's': {
                if (used < 4) {
                    void* p = reinterpret_cast<void*>(static_cast<uintptr_t>(args[slot]));
                    if (wide && readable_text(p) && prompt_tags::rewrite(static_cast<const wchar_t*>(p), &s_wide[used], label_for)) {
                        args[slot] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(s_wide[used].c_str()));
                        ++used;
                        changed = true;
                    } else if (!wide && readable_text(p) &&
                               prompt_tags::rewrite(static_cast<const char*>(p), &s_narrow[used], label_for)) {
                        args[slot] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(s_narrow[used].c_str()));
                        ++used;
                        changed = true;
                    }
                }
                ++slot;
                break;
            }
            case 'f': case 'e': case 'g': slot += 2; break; // a double through varargs
            case 'd': case 'i': case 'u': case 'x': case 'X': case 'c': case 'p': slot += 1; break;
            default: return changed; // a format this does not know: stop, nothing past it is touched
        }
    }
    if (changed) {
        static uint32_t s_logged = 0;
        if (s_logged++ < 20) BVR_LOG("[prompts] a prompt shows your buttons (%u so far)", s_logged);
    }
    return changed;
}

float menu_read(menu::Setting id) {
    using S = menu::Setting;
    if (id == S::ButtonPrompts) return g_show.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    const PadButton b = button_of(id);
    if (b == PadButton::Count) return std::numeric_limits<float>::quiet_NaN();
    const int a = action_of(bvr::input::pad_button_bit(b));
    return static_cast<float>(a < 0 ? 0 : a);
}

bool menu_write(menu::Setting id, float value) {
    using S = menu::Setting;
    if (id == S::ButtonPrompts) {
        g_show.store(value != 0, std::memory_order_relaxed);
        return true;
    }
    const PadButton b = button_of(id);
    if (b == PadButton::Count) return false;
    const int a = static_cast<int>(value + 0.5f);
    if (a < 0 || a >= kActionCount) return false;
    bvr::input::set_pad_button_bit(b, kActionBits[a]);
    return true;
}

} // namespace bvr::b1r::button_prompts
