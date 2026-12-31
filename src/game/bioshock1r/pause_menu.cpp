#include "game/bioshock1r/pause_menu.h"

#include "core/input/xinput_bridge.h"
#include "core/ui/overlay.h"
#include "core/util/log.h"
#include "game/bioshock1r/console_exec.h"
#include "game/bioshock1r/menu_theme.h"
#include "game/bioshock1r/quick_boot.h"
#include "game/bioshock1r/script_call.h"

#include <imgui.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace bvr::b1r::pause_menu {
namespace {

constexpr uint16_t kStart = 0x0010;         // XINPUT_GAMEPAD_START
constexpr uint64_t kGameplayLeaseMs = 500;  // a stale "in gameplay" must not take the Menu button
constexpr uint64_t kStartPulseMs = 200;     // Options: the Menu press handed on to the game
constexpr std::size_t kMaxSaves = 50;

enum class Command { None, Run, GamePause };
enum class Page { Main, Load, ConfirmLoad, ConfirmQuit };

std::atomic<bool> g_enabled{false};
std::atomic<bool> g_open{false};       // the panel shows this page, not the settings
std::atomic<bool> g_opened{false};     // a new opening: draw() starts at the first page
std::atomic<uint64_t> g_gameplayMs{0};
std::atomic<uint64_t> g_pulseUntil{0};
std::atomic<bool> g_canSave{true};

std::mutex g_mutex; // the pending command, from the present thread to the game thread
Command g_command = Command::None;
std::string g_text;

int32_t read_int(const void* base, int32_t off) {
    __try {
        return *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void close_with(Command command, std::string text = {}) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_command = command;
        g_text = std::move(text);
    }
    bvr::overlay::set_visible(false);
}

bool big_button(const char* label, bool enabled = true, float width = 620.0f) {
    ImGui::BeginDisabled(!enabled);
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - menu::theme::unit(width)) * 0.5f);
    const bool pressed = menu::theme::button(label, ImVec2(menu::theme::unit(width), menu::theme::unit(78)));
    ImGui::EndDisabled();
    return pressed;
}

void centred(const char* text) {
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(text).x) * 0.5f);
    ImGui::TextUnformatted(text);
}

} // namespace

bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }

void tick(void* pc, bool gameplay) {
    g_gameplayMs.store(gameplay ? GetTickCount64() : 0, std::memory_order_relaxed);
    static bool s_seen = false; // set_visible lands on the next present
    const bool visible = bvr::overlay::visible();
    if (!g_open.load(std::memory_order_relaxed)) {
        s_seen = false;
    } else if (visible) {
        s_seen = true;
    } else if (s_seen) {
        g_open.store(false, std::memory_order_relaxed); // closed by Resume, B, Menu, F10 or the chord
        s_seen = false;
    }
    if (visible) {
        // The game's own Save entry is off while a script says so; ours follows.
        if (g_open.load(std::memory_order_relaxed) && pc && script::ready()) {
            const int32_t off = script::property_offset(pc, L"SaveGameOptionDisabled");
            g_canSave.store(off < 0 || read_int(pc, off) <= 0, std::memory_order_relaxed);
        }
        return;
    }
    Command command;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        command = g_command;
        g_command = Command::None;
        text.swap(g_text);
    }
    // After the close, so menu_pause has given the pause back first.
    if (command == Command::Run) {
        BVR_LOG("[pausemenu] %s", text.c_str());
        console_exec::run_engine(text.c_str());
    } else if (command == Command::GamePause) {
        BVR_LOG("[pausemenu] handing over to the game's pause menu");
        g_pulseUntil.store(GetTickCount64() + kStartPulseMs, std::memory_order_relaxed);
    }
}

bool filter_pad(bvr::input::PadOverride* pad) {
    static bool s_was = false, s_eat = false;
    const uint64_t now = GetTickCount64();
    const bool down = (pad->buttons & kStart) != 0;
    const bool press = down && !s_was;
    s_was = down;
    if (!down) s_eat = false;
    const bool visible = bvr::overlay::visible();
    const bool open = g_open.load(std::memory_order_relaxed);
    if (press && visible && (open || enabled())) { // the VR settings too: the game's menu would open behind them
        bvr::overlay::set_visible(false);
        s_eat = true;
    } else if (press && !visible && enabled() &&
               now - g_gameplayMs.load(std::memory_order_relaxed) < kGameplayLeaseMs) {
        g_opened.store(true, std::memory_order_relaxed);
        g_open.store(true, std::memory_order_relaxed);
        bvr::overlay::set_visible(true);
        BVR_LOG("[pausemenu] opened");
        s_eat = true;
    }
    if (s_eat || (open && visible)) {
        pad->buttons = 0;
        pad->lt = pad->rt = 0;
        pad->lx = pad->ly = pad->rx = pad->ry = 0;
        return true;
    }
    if (now < g_pulseUntil.load(std::memory_order_relaxed)) {
        pad->buttons |= kStart;
        s_was = true; // the pulse is the game's, not a press to take
        return true;
    }
    return false;
}

bool draw() {
    if (!g_open.load(std::memory_order_relaxed)) return false;
    static Page s_page = Page::Main;
    static std::vector<quick_boot::Save> s_saves;
    static std::string s_pick, s_pickLabel;
    if (g_opened.exchange(false, std::memory_order_relaxed)) s_page = Page::Main;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    menu::theme::begin(display.x / 1600.0f, 1.2f);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(display);
    if (ImGui::Begin("Paused###B1RPause", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f); // a few big entries, read at a distance
        ImGui::Dummy(ImVec2(0, menu::theme::unit(70)));
        switch (s_page) {
        case Page::Main:
            centred("PAUSED");
            if (big_button("Resume")) close_with(Command::None);
            // A new save file each time, as the game's own: nothing is written over, so no question.
            if (big_button("Save game", g_canSave.load(std::memory_order_relaxed)))
                close_with(Command::Run, "savegame vr");
            if (big_button("Load game")) {
                s_saves = quick_boot::list_saves();
                if (s_saves.size() > kMaxSaves) s_saves.resize(kMaxSaves);
                s_page = Page::Load;
            }
            if (big_button("Game options and map")) close_with(Command::GamePause);
            if (big_button("VR settings")) g_open.store(false, std::memory_order_relaxed);
            if (big_button("Quit to main menu")) s_page = Page::ConfirmQuit;
            break;
        case Page::Load:
            centred("LOAD GAME");
            if (big_button("Back")) s_page = Page::Main;
            ImGui::BeginChild("saves", ImVec2(0, 0));
            if (s_saves.empty()) centred("No saved games.");
            for (const auto& save : s_saves) {
                if (big_button((save.label + "##" + save.name).c_str(), true, 1200.0f)) {
                    s_pick = save.name;
                    s_pickLabel = save.label;
                    s_page = Page::ConfirmLoad;
                }
            }
            ImGui::EndChild();
            break;
        case Page::ConfirmLoad:
        case Page::ConfirmQuit: {
            const bool load = s_page == Page::ConfirmLoad;
            centred(load ? "Load this saved game?" : "Quit to the main menu?");
            if (load) centred(s_pickLabel.c_str());
            centred("Progress since your last save will be lost.");
            ImGui::Dummy(ImVec2(0, menu::theme::unit(24)));
            // Cancel on top: where the pointer already is after the press that brought the question up.
            if (big_button("Cancel")) s_page = load ? Page::Load : Page::Main;
            if (big_button(load ? "Load" : "Quit"))
                close_with(Command::Run, load ? "LOADGAME " + s_pick : std::string("open entry"));
            break;
        }
        }
        ImGui::PopFont();
    }
    ImGui::End();
    menu::theme::end();
    return true;
}

} // namespace bvr::b1r::pause_menu
