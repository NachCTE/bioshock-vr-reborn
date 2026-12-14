#include "button_prompts.h"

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
std::atomic<bool> g_stylized{false};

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

} // namespace

bool show_icons() { return g_show.load(std::memory_order_relaxed); }
bool stylized_icons() { return g_stylized.load(std::memory_order_relaxed); }

float menu_read(menu::Setting id) {
    using S = menu::Setting;
    if (id == S::ButtonPrompts) return g_show.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    if (id == S::ButtonIconStyle) return g_stylized.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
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
    if (id == S::ButtonIconStyle) {
        g_stylized.store(value != 0, std::memory_order_relaxed);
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
