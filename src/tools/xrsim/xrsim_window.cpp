// bvr_xrsim32: the headset view window and the mouse-and-keyboard rig (issue #183).
//
// One dedicated thread owns a small window that shows what the headset would
// show (the compositor presents both eyes into it, xrsim_compositor.cpp); while
// manual input is on, a second thread that does nothing but pump holds two
// low-level hooks that read the mouse and the bound keys.
//
// Why low-level hooks and not the window's own messages: the game PAUSES while
// its window is unfocused (docs/bioshock1/TESTING.md, the Infinite notes), so
// the person must keep the GAME focused and play there. The hooks see the input
// first and SWALLOW what they use, so a bound key or the mouse does not also
// reach the game's own keyboard and mouse handling. Keys that are not bound pass
// through untouched (F10 for the mod's overlay, Esc, the numpad tools), and so
// does any synthetic input (LLKHF_INJECTED), so the agent harness's SendInput
// keeps working. Nothing is swallowed unless a window of THIS process is in the
// foreground.
//
// The preview window never takes focus (WS_EX_NOACTIVATE) and is OWNED by the
// game window: Process.MainWindowHandle, which every harness script uses to find
// the game, skips owned windows. A game on a desktop of its own (xrsim-launch.ps1
// -Inst) has the preview on the user's desktop instead, where nothing can own it.
//
// Lifetime: the thread runs between control_start and control_stop, because the
// loader may unload this DLL after the last instance goes away and a hook or a
// thread left inside an unloaded image is a crash.

#include "xrsim_internal.h"
#include "xrsim_manual.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <share.h>
#include <thread>

namespace xrsim {
namespace {

constexpr int kMaxBinds = 3;

std::thread g_thread;
std::atomic<bool> g_running{false};
std::atomic<DWORD> g_threadId{0};

// Wanted state, set from any thread; the window thread reconciles.
std::atomic<bool> g_wantPreview{false};
std::atomic<bool> g_wantInput{false};
std::atomic<bool> g_reloadKeymap{false};
std::atomic<int> g_eyeMode{0};          // 0 both, 1 left, 2 right
std::atomic<bool> g_wantFull{false};    // the preview fills the game's monitor (F11)
std::atomic<bool> g_wantLegend{true};   // the controls legend over the preview (F1)
std::atomic<bool> g_legendDirty{true};  // the bindings changed: rebuild the legend text
std::atomic<HWND> g_hwnd{nullptr};      // the preview window, while it exists
std::atomic<bool> g_previewShown{false};
bool g_awayFromUser = false;            // the game is on another desktop than the user's; window thread only
// Off: synthetic input (SendInput, the harness) always passes through. On: it
// drives the rig like a real key would - how an agent tests this file end to end.
std::atomic<bool> g_acceptInjected{false};

// Live input, written by the hooks and drained at the commit point.
std::mutex g_inMutex;
ManualFrame g_in;
ManualParams g_params;
int g_binds[MA_COUNT][kMaxBinds] = {};
bool g_inputOn = false;          // toggled by MA_TOGGLE; guarded by g_inMutex
bool g_everActive = false;       // nothing to drain until input was on once

HHOOK g_kbHook = nullptr;
HHOOK g_msHook = nullptr;

// --- keymap -------------------------------------------------------------------

struct KeyName { const char* name; int vk; };
const KeyName kKeyNames[] = {
    {"SPACE", VK_SPACE}, {"TAB", VK_TAB}, {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN},
    {"BACKSPACE", VK_BACK}, {"ESC", VK_ESCAPE}, {"CAPSLOCK", VK_CAPITAL},
    {"SHIFT", VK_SHIFT}, {"LSHIFT", VK_LSHIFT}, {"RSHIFT", VK_RSHIFT},
    {"CTRL", VK_CONTROL}, {"LCTRL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL},
    {"ALT", VK_MENU}, {"LALT", VK_LMENU}, {"RALT", VK_RMENU},
    {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT},
    {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"HOME", VK_HOME}, {"END", VK_END},
    {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT},
    {"MOUSE1", VK_LBUTTON}, {"LMB", VK_LBUTTON}, {"MOUSE2", VK_RBUTTON}, {"RMB", VK_RBUTTON},
    {"MOUSE3", VK_MBUTTON}, {"MMB", VK_MBUTTON}, {"MOUSE4", VK_XBUTTON1}, {"MOUSE5", VK_XBUTTON2},
    {"COMMA", VK_OEM_COMMA}, {"PERIOD", VK_OEM_PERIOD}, {"SEMICOLON", VK_OEM_1},
    {"SLASH", VK_OEM_2}, {"BACKQUOTE", VK_OEM_3}, {"MINUS", VK_OEM_MINUS}, {"EQUALS", VK_OEM_PLUS},
};

int key_from_name(const char* s) {
    while (*s == ' ') ++s;
    char buf[32];
    size_t n = 0;
    for (; s[n] && s[n] != ' ' && n < sizeof(buf) - 1; ++n)
        buf[n] = static_cast<char>(toupper(static_cast<unsigned char>(s[n])));
    buf[n] = '\0';
    if (n == 0 || strcmp(buf, "NONE") == 0) return 0;
    if (n == 1 && ((buf[0] >= 'A' && buf[0] <= 'Z') || (buf[0] >= '0' && buf[0] <= '9'))) return buf[0];
    if (buf[0] == 'F' && n <= 3 && isdigit(static_cast<unsigned char>(buf[1]))) {
        const int f = atoi(buf + 1);
        if (f >= 1 && f <= 24) return VK_F1 + f - 1;
    }
    if (buf[0] == '0' && buf[1] == 'X') return static_cast<int>(strtoul(buf, nullptr, 16));
    for (const KeyName& k : kKeyNames)
        if (strcmp(buf, k.name) == 0) return k.vk;
    return -1;
}

// The defaults, also written out as keymap.ini the first time so a person can
// see what to edit. Left hand on WASD, right hand on the mouse, the layout of a
// desktop shooter.
const char* const kDefaultKeymap =
    "; bvr_xrsim32 manual control - mouse and keyboard as a Quest 3 headset and\n"
    "; two Touch controllers. Edit, then send `keymap reload` (or restart).\n"
    "; Up to three keys per action, comma separated. NONE unbinds.\n"
    "; Names: A-Z 0-9 F1-F24 SPACE TAB ENTER BACKSPACE ESC SHIFT LSHIFT RSHIFT CTRL\n"
    "; LCTRL RCTRL ALT LALT RALT UP DOWN LEFT RIGHT INSERT DELETE HOME END PAGEUP\n"
    "; PAGEDOWN MOUSE1-MOUSE5 (LMB RMB MMB) COMMA PERIOD SEMICOLON SLASH MINUS\n"
    "; EQUALS BACKQUOTE, or a virtual-key code as 0x41.\n"
    "; Only bound keys are taken from the game; everything else reaches it.\n"
    "[keys]\n"
    "stick_l_up=W\nstick_l_down=S\nstick_l_left=A\nstick_l_right=D\n"
    "stick_r_up=UP\nstick_r_down=DOWN\nstick_r_left=LEFT\nstick_r_right=RIGHT\n"
    "trigger_l=MOUSE2\ntrigger_r=MOUSE1\n"
    "grip_l=Z,MOUSE4\ngrip_r=C,MOUSE5\n"
    "btn_a=SPACE\nbtn_b=F\nbtn_x=R\nbtn_y=T\n"
    "menu=M\n"
    "click_l=LSHIFT\nclick_r=V\n"
    "rest_l=NONE\nrest_r=NONE\n"
    "; walk the body (head and placed hands) in the room\n"
    "head_forward=I\nhead_back=K\nhead_left=J\nhead_right=L\nhead_up=O\nhead_down=U\n"
    "; hold to move that hand with the mouse (wheel = forward/back)\n"
    "hand_l=Q\nhand_r=E\n"
    "; hold together with hand_l/hand_r: mouse moves the hand / rolls it\n"
    "hand_move=LCTRL\nhand_roll=G\n"
    "recenter=F7\nreset=F6\n"
    "; manual input on/off; always taken from the game\n"
    "toggle=F8\n"
    "; preview: both eyes / left / right\n"
    "preview_cycle=F9\n"
    "; the preview window full screen on the game's monitor, and back\n"
    "preview_full=F11\n"
    "; the controls legend over the preview window\n"
    "legend=F1\n"
    "\n[mouse]\n"
    "look_deg_per_count=0.12\ninvert_y=0\nhand_m_per_count=0.0008\nwheel_m=0.03\n"
    "\n[move]\n"
    "head_m_per_s=1.0\n";

void keymap_path(wchar_t* out, size_t n) { swprintf_s(out, n, L"%s\\keymap.ini", log::dir()); }

void parse_binds(int action, const char* value) {
    for (int i = 0; i < kMaxBinds; ++i) g_binds[action][i] = 0;
    char buf[128];
    strncpy_s(buf, value, _TRUNCATE);
    char* ctx = nullptr;
    int i = 0;
    for (char* t = strtok_s(buf, ",", &ctx); t && i < kMaxBinds; t = strtok_s(nullptr, ",", &ctx)) {
        const int vk = key_from_name(t);
        if (vk < 0) {
            XRSIM_LOG("xrsim: keymap %s: unknown key '%s' - ignored", manual_action_name(action), t);
            continue;
        }
        if (vk) g_binds[action][i++] = vk;
    }
}

// Read one value: the file's when it has the key, the default text's otherwise.
// The defaults are parsed out of kDefaultKeymap itself so there is one table.
void default_value(const char* section, const char* key, char* out, size_t n) {
    out[0] = '\0';
    char header[32];
    sprintf_s(header, "[%s]\n", section);
    const char* sec = strstr(kDefaultKeymap, header);
    if (!sec) return;
    char pat[48];
    sprintf_s(pat, "\n%s=", key);
    const char* p = strstr(sec, pat);
    const char* nextSec = strstr(sec + 1, "\n[");
    if (!p || (nextSec && p > nextSec)) return;
    p += strlen(pat);
    size_t i = 0;
    while (p[i] && p[i] != '\n' && i + 1 < n) { out[i] = p[i]; ++i; }
    out[i] = '\0';
}

void read_value(const wchar_t* path, const char* section, const char* key, char* out, size_t n) {
    char def[128];
    default_value(section, key, def, sizeof(def));
    char pathA[MAX_PATH];
    WideCharToMultiByte(CP_ACP, 0, path, -1, pathA, MAX_PATH, nullptr, nullptr);
    GetPrivateProfileStringA(section, key, def, out, static_cast<DWORD>(n), pathA);
}

void load_keymap() {
    wchar_t path[MAX_PATH];
    keymap_path(path, MAX_PATH);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = _wfsopen(path, L"w", _SH_DENYNO);
        if (f) {
            fputs(kDefaultKeymap, f);
            fclose(f);
            XRSIM_LOG("xrsim: wrote the default keymap to %ls", path);
        }
    }
    std::lock_guard<std::mutex> lock(g_inMutex);
    char v[128];
    for (int a = 0; a < MA_COUNT; ++a) {
        read_value(path, "keys", manual_action_name(a), v, sizeof(v));
        parse_binds(a, v);
    }
    ManualParams p;
    read_value(path, "mouse", "look_deg_per_count", v, sizeof(v)); p.lookDegPerCount = static_cast<float>(atof(v));
    read_value(path, "mouse", "invert_y", v, sizeof(v));           p.invertY = atoi(v) != 0;
    read_value(path, "mouse", "hand_m_per_count", v, sizeof(v));   p.handMetersPerCount = static_cast<float>(atof(v));
    read_value(path, "mouse", "wheel_m", v, sizeof(v));            p.wheelMeters = static_cast<float>(atof(v));
    read_value(path, "move", "head_m_per_s", v, sizeof(v));        p.headMetersPerSec = static_cast<float>(atof(v));
    g_params = p;
    g_legendDirty.store(true);
    XRSIM_LOG("xrsim: keymap loaded (look %.3f deg/count, walk %.2f m/s)", p.lookDegPerCount,
              p.headMetersPerSec);
}

bool bind_matches(int bound, int vk) {
    if (bound == vk) return true;
    // The low-level hook reports sided modifiers; a generic name means either.
    if (bound == VK_SHIFT) return vk == VK_LSHIFT || vk == VK_RSHIFT;
    if (bound == VK_CONTROL) return vk == VK_LCONTROL || vk == VK_RCONTROL;
    if (bound == VK_MENU) return vk == VK_LMENU || vk == VK_RMENU;
    return false;
}

bool own_process_foreground() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// Under g_inMutex. Releases every held key, so a stick or trigger held when the
// input goes off or the game loses focus does not stay deflected.
void release_all_locked() {
    for (bool& d : g_in.down) d = false;
}

// Apply a key or mouse-button edge. Returns whether the event was ours.
// Under g_inMutex.
bool key_event_locked(int vk, bool down) {
    bool ours = false;
    for (int a = 0; a < MA_COUNT; ++a) {
        bool hit = false;
        for (int i = 0; i < kMaxBinds && !hit; ++i) hit = g_binds[a][i] && bind_matches(g_binds[a][i], vk);
        if (!hit) continue;
        ours = true;
        if (a == MA_TOGGLE) {
            if (down && !g_in.down[a]) {
                g_inputOn = !g_inputOn;
                if (g_inputOn) g_everActive = true;
                else release_all_locked();
                XRSIM_LOG("xrsim: manual input %s (toggle key)", g_inputOn ? "ON" : "OFF");
            }
            g_in.down[a] = down;
            continue;
        }
        if (!g_inputOn) continue;
        if (down && !g_in.down[a]) {
            if (manual_action_momentary(a)) ++g_in.presses[a];
            if (a == MA_PREVIEW_CYCLE) g_eyeMode.store((g_eyeMode.load() + 1) % 3);
            if (a == MA_PREVIEW_FULL) g_wantFull.store(!g_wantFull.load());
            if (a == MA_LEGEND) g_wantLegend.store(!g_wantLegend.load());
        }
        g_in.down[a] = down;
    }
    return ours;
}

// Which key or mouse button's DOWN was kept from the game. Its UP goes the same
// way, so the game never sees half a press: a key held as the rig turns on
// still gets its release, and one held as the rig turns off does not leak a
// stray release. Under g_inMutex.
bool g_swallowedDown[256] = {};

bool is_toggle_key(int vk) {
    for (int i = 0; i < kMaxBinds; ++i)
        if (g_binds[MA_TOGGLE][i] && bind_matches(g_binds[MA_TOGGLE][i], vk)) return true;
    return false;
}

// Under g_inMutex. Whether to keep this edge from the game.
bool swallow_edge_locked(int vk, bool down, bool wanted) {
    bool& s = g_swallowedDown[vk & 0xFF];
    if (down) {
        s = wanted;
        return wanted;
    }
    const bool was = s;
    s = false;
    return was;
}

LRESULT CALLBACK kb_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        if ((!(k->flags & LLKHF_INJECTED) || g_acceptInjected.load()) && own_process_foreground()) {
            const int vk = static_cast<int>(k->vkCode);
            const bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
            bool swallow = false;
            {
                std::lock_guard<std::mutex> lock(g_inMutex);
                const bool wasOn = g_inputOn;
                const bool ours = key_event_locked(vk, down);
                // The toggle key is always ours; any other bound key only while on.
                swallow = swallow_edge_locked(vk, down, ours && (is_toggle_key(vk) || wasOn));
            }
            if (swallow) return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

LRESULT CALLBACK mouse_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
        if ((!(m->flags & LLMHF_INJECTED) || g_acceptInjected.load()) && own_process_foreground()) {
            std::lock_guard<std::mutex> lock(g_inMutex);
            int vk = 0;
            bool down = false;
            switch (wp) {
            case WM_LBUTTONDOWN: vk = VK_LBUTTON; down = true; break;
            case WM_LBUTTONUP:   vk = VK_LBUTTON; break;
            case WM_RBUTTONDOWN: vk = VK_RBUTTON; down = true; break;
            case WM_RBUTTONUP:   vk = VK_RBUTTON; break;
            case WM_MBUTTONDOWN: vk = VK_MBUTTON; down = true; break;
            case WM_MBUTTONUP:   vk = VK_MBUTTON; break;
            case WM_XBUTTONDOWN:
            case WM_XBUTTONUP:
                vk = (HIWORD(m->mouseData) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
                down = (wp == WM_XBUTTONDOWN);
                break;
            default: break;
            }
            if (vk) {
                // While on, every button belongs to the rig, bound or not.
                const bool wasOn = g_inputOn;
                key_event_locked(vk, down);
                if (swallow_edge_locked(vk, down, wasOn)) return 1;
            } else if (g_inputOn) {
                if (wp == WM_MOUSEMOVE) {
                    // The cursor never moves while this swallows the event, so the
                    // event's point minus the current cursor is the motion.
                    POINT cur{};
                    GetCursorPos(&cur);
                    g_in.mouseDx += static_cast<float>(m->pt.x - cur.x);
                    g_in.mouseDy += static_cast<float>(m->pt.y - cur.y);
                } else if (wp == WM_MOUSEWHEEL) {
                    g_in.wheel += static_cast<float>(static_cast<short>(HIWORD(m->mouseData))) / WHEEL_DELTA;
                }
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// --- the hook thread -------------------------------------------------------------
// The hooks get a thread of their own that does nothing but pump. A low-level
// hook that does not answer within LowLevelHooksTimeout is skipped, and after
// enough of those Windows drops it without a word; the window thread can block
// in user32 (a ShowWindow while the game's thread is busy), this one cannot.

HMODULE this_module();

std::thread g_hookThread;
std::atomic<DWORD> g_hookTid{0};
std::atomic<bool> g_hookAlive{false};

void hook_thread_proc() {
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);   // create the queue first
    g_hookTid.store(GetCurrentThreadId());
    g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, kb_proc, this_module(), 0);
    g_msHook = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, this_module(), 0);
    if (!g_kbHook || !g_msHook) {
        XRSIM_LOG("xrsim: manual input hooks FAILED (keyboard %p, mouse %p, error %lu) - input stays off",
                  static_cast<void*>(g_kbHook), static_cast<void*>(g_msHook), GetLastError());
        if (g_kbHook) UnhookWindowsHookEx(g_kbHook);
        if (g_msHook) UnhookWindowsHookEx(g_msHook);
        g_kbHook = g_msHook = nullptr;
        g_wantInput.store(false);   // no retry loop
        g_hookAlive.store(false);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_inMutex);
        g_inputOn = true;
        g_everActive = true;
    }
    XRSIM_LOG("xrsim: manual input hooks installed - F8 toggles");
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    }
    UnhookWindowsHookEx(g_kbHook);
    UnhookWindowsHookEx(g_msHook);
    g_kbHook = g_msHook = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_inMutex);
        g_inputOn = false;
        release_all_locked();
    }
    g_hookAlive.store(false);
    XRSIM_LOG("xrsim: manual input hooks removed");
}

void hooks_start() {
    g_hookAlive.store(true);
    g_hookTid.store(0);
    g_hookThread = std::thread(hook_thread_proc);
}

void hooks_stop() {
    if (!g_hookThread.joinable()) return;
    for (int i = 0; i < 100 && g_hookAlive.load() && !g_hookTid.load(); ++i) Sleep(5);
    if (const DWORD tid = g_hookTid.load()) PostThreadMessageW(tid, WM_QUIT, 0, 0);
    g_hookThread.join();
    g_hookTid.store(0);
}

// --- the window -----------------------------------------------------------------

const wchar_t* kClassName = L"bvr_xrsim_preview";

// Per-eye aspect of the capture targets the preview shows.
float eye_aspect() {
    const float w = static_cast<float>(g.captureWidth.load());
    const float h = static_cast<float>(g.captureHeight.load());
    return (h > 0.0f) ? w / h : 1.0f;
}
float view_aspect() { return eye_aspect() * (g_eyeMode.load() == 0 ? 2.0f : 1.0f); }

LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;   // a click must never pull focus off the game
    case WM_SIZING: {
        // Keep the client area at the view's aspect, so the eyes are not stretched.
        auto* r = reinterpret_cast<RECT*>(lp);
        RECT frame{0, 0, 0, 0};
        AdjustWindowRectEx(&frame, static_cast<DWORD>(GetWindowLongW(h, GWL_STYLE)), FALSE,
                           static_cast<DWORD>(GetWindowLongW(h, GWL_EXSTYLE)));
        const LONG fw = frame.right - frame.left, fh = frame.bottom - frame.top;
        const LONG cw = (r->right - r->left) - fw;
        const LONG ch = static_cast<LONG>(cw / view_aspect());
        if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - ch - fh;
        else r->bottom = r->top + ch + fh;
        return TRUE;
    }
    case WM_CLOSE:
        // Closing hides it; `preview on` brings it back. Destroying it would race
        // the present thread's swapchain.
        g_wantPreview.store(false);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    default:
        return DefWindowProcW(h, msg, wp, lp);
    }
}

BOOL CALLBACK find_game_window(HWND h, LPARAM param) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64];
    if (GetClassNameW(h, cls, 64) && wcscmp(cls, kClassName) == 0) return TRUE;
    RECT c{};
    if (!GetClientRect(h, &c) || c.right < 320 || c.bottom < 200) return TRUE;
    *reinterpret_cast<HWND*>(param) = h;
    return FALSE;
}

HMODULE this_module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&wnd_proc), &m);
    return m;
}

// A game started on a desktop of its own keeps its window there. This thread moves to the user's desktop, so the
// preview is the only part of that game they see. It must run before the thread has a window.
void join_user_desktop() {
    wchar_t name[64] = L"";
    GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, name, sizeof(name), nullptr);
    if (_wcsicmp(name, L"Default") == 0) return;
    HDESK user = OpenDesktopW(L"Default", 0, FALSE, GENERIC_ALL);
    if (user && SetThreadDesktop(user)) {
        g_awayFromUser = true;
        g_wantLegend.store(false);   // nobody drives such a copy by hand
        XRSIM_LOG("xrsim: the game is on desktop '%ls' - the preview goes to the user's", name);
    } else {
        XRSIM_LOG("xrsim: could not reach the user's desktop from '%ls' (error %lu)", name, GetLastError());
        if (user) CloseDesktop(user);
    }
}

// The copy's name (tools\instance.ps1), from <data>\inst\<name>\xrsim; empty for the main install.
std::wstring copy_name() {
    const wchar_t* at = wcsstr(log::dir(), L"\\inst\\");
    return at ? std::wstring(at + 6, wcscspn(at + 6, L"\\")) : std::wstring();
}

bool create_window() {
    HWND owner = nullptr;
    if (!g_awayFromUser) {
        EnumWindows(find_game_window, reinterpret_cast<LPARAM>(&owner));
        if (!owner) return false;   // the game has no window yet; try again next tick
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = this_module();
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);   // fails harmlessly when already registered

    const DWORD style = WS_OVERLAPPEDWINDOW;
    const DWORD ex = WS_EX_NOACTIVATE | (owner ? 0 : WS_EX_APPWINDOW);   // no owner: give it a taskbar button
    const LONG cw = 1032;
    RECT r{0, 0, cw, static_cast<LONG>(cw / view_aspect())};
    AdjustWindowRectEx(&r, style, FALSE, ex);
    // Several copies can show theirs at once: let Windows cascade them.
    const int at = owner ? 40 : CW_USEDEFAULT;
    HWND h = CreateWindowExW(ex, kClassName, L"xrsim headset view", style, at, at, r.right - r.left,
                             r.bottom - r.top, owner, nullptr, wc.hInstance, nullptr);
    if (!h) {
        XRSIM_LOG("xrsim: preview window could not be created (error %lu)", GetLastError());
        return false;
    }
    g_hwnd.store(h);
    XRSIM_LOG("xrsim: preview window created, %s", owner ? "owned by the game window" : "on the user's desktop");
    return true;
}

void update_title(HWND h) {
    bool on, grabL, grabR, move, roll;
    {
        std::lock_guard<std::mutex> lock(g_inMutex);
        on = g_inputOn;
        grabL = g_in.down[MA_HAND_L];
        grabR = g_in.down[MA_HAND_R];
        move = g_in.down[MA_HAND_MOVE];
        roll = g_in.down[MA_HAND_ROLL];
    }
    static const char* const kEye[] = {"both eyes", "left eye", "right eye"};
    static const std::wstring name = copy_name();
    wchar_t t[192];
    if (g_awayFromUser) swprintf_s(t, L"%ls  |  xrsim headset view", name.c_str());
    else swprintf_s(t, L"xrsim headset view  |  input %s (F8)  |  %hs  |  %hs (F9)", on ? L"ON" : L"off",
               grabR ? (move ? "moving right hand" : roll ? "rolling right hand" : "turning right hand")
               : grabL ? (move ? "moving left hand" : roll ? "rolling left hand" : "turning left hand")
                       : "mouse = head",
               kEye[g_eyeMode.load() % 3]);
    wchar_t cur[192];
    GetWindowTextW(h, cur, 192);
    if (wcscmp(cur, t) != 0) SetWindowTextW(h, t);
}

// --- the controls legend (issue #196) ---------------------------------------------
//
// A small window owned by the preview, over its top-left corner: GDI text on a dark
// panel, layered for transparency and click-through, never activated. It is a window
// of its own, so it is never part of the eye images or an xrsim-shot capture.

const wchar_t* kLegendClass = L"bvr_xrsim_legend";
HWND g_legend = nullptr;            // window thread only
std::wstring g_legendText;          // window thread only

// A bound key's name as a person reads it.
std::wstring key_label(int vk) {
    switch (vk) {
    case VK_LBUTTON: return L"Mouse L";
    case VK_RBUTTON: return L"Mouse R";
    case VK_MBUTTON: return L"Mouse middle";
    case VK_XBUTTON1: return L"Mouse 4";
    case VK_XBUTTON2: return L"Mouse 5";
    case VK_LSHIFT: return L"L Shift";
    case VK_RSHIFT: return L"R Shift";
    case VK_LCONTROL: return L"L Ctrl";
    case VK_RCONTROL: return L"R Ctrl";
    default: break;
    }
    wchar_t b[24];
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { swprintf_s(b, L"%c", vk); return b; }
    if (vk >= VK_F1 && vk <= VK_F24) { swprintf_s(b, L"F%d", vk - VK_F1 + 1); return b; }
    for (const KeyName& k : kKeyNames) {
        if (k.vk != vk) continue;
        std::wstring s;
        for (const char* p = k.name; *p; ++p)   // SPACE -> Space
            s += static_cast<wchar_t>(p == k.name ? *p : tolower(static_cast<unsigned char>(*p)));
        return s;
    }
    swprintf_s(b, L"0x%02X", vk);
    return b;
}

// Every key bound to an action, "Z / Mouse 4"; "-" when none. Under g_inMutex.
std::wstring keys_of_locked(int action) {
    std::wstring s;
    for (int i = 0; i < kMaxBinds; ++i) {
        if (!g_binds[action][i]) continue;
        if (!s.empty()) s += L" / ";
        s += key_label(g_binds[action][i]);
    }
    return s.empty() ? L"-" : s;
}

std::wstring build_legend() {
    std::lock_guard<std::mutex> lock(g_inMutex);
    auto k = [](int a) { return keys_of_locked(a); };
    auto four = [&](int a, int b, int c, int d) { return k(a) + L" " + k(b) + L" " + k(c) + L" " + k(d); };
    struct Row { const wchar_t* label; std::wstring keys; };
    const Row rows[] = {
        {L"HEADSET AND STICKS", L""},
        {L"Look", L"Mouse"},
        {L"Left stick (walk)", four(MA_STICK_L_UP, MA_STICK_L_LEFT, MA_STICK_L_DOWN, MA_STICK_L_RIGHT)},
        {L"Right stick (turn)", four(MA_STICK_R_UP, MA_STICK_R_LEFT, MA_STICK_R_DOWN, MA_STICK_R_RIGHT)},
        {L"Walk in the room", four(MA_HEAD_FORWARD, MA_HEAD_LEFT, MA_HEAD_BACK, MA_HEAD_RIGHT)},
        {L"Head up / down", k(MA_HEAD_UP) + L" / " + k(MA_HEAD_DOWN)},
        {L"", L""},
        {L"BUTTONS", L""},
        {L"Trigger L / R", k(MA_TRIGGER_L) + L"  |  " + k(MA_TRIGGER_R)},
        {L"Grip L / R", k(MA_GRIP_L) + L"  |  " + k(MA_GRIP_R)},
        {L"A B X Y", four(MA_BTN_A, MA_BTN_B, MA_BTN_X, MA_BTN_Y)},
        {L"Menu", k(MA_MENU)},
        {L"Stick click L / R", k(MA_CLICK_L) + L"  |  " + k(MA_CLICK_R)},
        {L"", L""},
        {L"HANDS", L""},
        {L"Turn hand L / R", L"hold " + k(MA_HAND_L) + L" / " + k(MA_HAND_R) + L" + mouse"},
        {L"Push / pull hand", L"hold hand key + wheel"},
        {L"Move hand", L"hold hand key + " + k(MA_HAND_MOVE) + L" + mouse"},
        {L"Roll wrist", L"hold hand key + " + k(MA_HAND_ROLL) + L" + mouse"},
        {L"", L""},
        {L"SIMULATOR", L""},
        {L"Recenter", k(MA_RECENTER)},
        {L"Head and hands back", k(MA_RESET)},
        {L"Mouse/keys on/off", k(MA_TOGGLE)},
        {L"Eyes: both/left/right", k(MA_PREVIEW_CYCLE)},
        {L"Full screen", k(MA_PREVIEW_FULL)},
        {L"This legend", k(MA_LEGEND)},
    };
    std::wstring t;
    wchar_t line[160];
    for (const Row& r : rows) {
        if (r.keys.empty()) swprintf_s(line, L"%s\n", r.label);
        else swprintf_s(line, L"  %-22s %s\n", r.label, r.keys.c_str());
        t += line;
    }
    if (!t.empty()) t.pop_back();
    return t;
}

HFONT legend_font() {
    static HFONT f = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    return f;
}

LRESULT CALLBACK legend_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT c;
        GetClientRect(h, &c);
        HBRUSH bg = CreateSolidBrush(RGB(16, 16, 20));
        FillRect(dc, &c, bg);
        DeleteObject(bg);
        SelectObject(dc, legend_font());
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(230, 220, 190));
        RECT t = c;
        InflateRect(&t, -10, -8);
        DrawTextW(dc, g_legendText.c_str(), -1, &t, DT_LEFT | DT_TOP | DT_NOPREFIX);
        EndPaint(h, &ps);
        return 0;
    }
    default:
        return DefWindowProcW(h, msg, wp, lp);
    }
}

// Show, place and refresh the legend to follow the preview. Hidden with the preview.
void update_legend(HWND preview, bool previewShown) {
    const bool want = previewShown && g_wantLegend.load() && !IsIconic(preview);
    if (!want) {
        if (g_legend && IsWindowVisible(g_legend)) ShowWindow(g_legend, SW_HIDE);
        return;
    }
    if (!g_legend || GetWindow(g_legend, GW_OWNER) != preview) {
        if (g_legend) DestroyWindow(g_legend);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = legend_proc;
        wc.hInstance = this_module();
        wc.lpszClassName = kLegendClass;
        RegisterClassExW(&wc);   // fails harmlessly when already registered
        g_legend = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                   kLegendClass, L"xrsim controls", WS_POPUP, 0, 0, 10, 10, preview, nullptr,
                                   wc.hInstance, nullptr);
        if (!g_legend) return;
        SetLayeredWindowAttributes(g_legend, 0, 210, LWA_ALPHA);
        g_legendDirty.store(true);
    }
    if (g_legendDirty.exchange(false)) {
        g_legendText = build_legend();
        HDC dc = GetDC(g_legend);
        SelectObject(dc, legend_font());
        RECT r{0, 0, 0, 0};
        DrawTextW(dc, g_legendText.c_str(), -1, &r, DT_CALCRECT | DT_NOPREFIX);
        ReleaseDC(g_legend, dc);
        SetWindowPos(g_legend, nullptr, 0, 0, r.right + 20, r.bottom + 16,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(g_legend, nullptr, FALSE);
    }
    POINT origin{12, 12};
    ClientToScreen(preview, &origin);
    RECT cur;
    GetWindowRect(g_legend, &cur);
    if (cur.left != origin.x || cur.top != origin.y || !IsWindowVisible(g_legend))
        SetWindowPos(g_legend, nullptr, origin.x, origin.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// Full screen is a borderless window over the game's monitor, at the largest size that
// keeps the view's aspect, centred: the swapchain stretches, so a wrong aspect would
// squash the eyes. It stays owned and never activated, so the game keeps the focus.
void apply_fullscreen(HWND h) {
    static bool s_full = false;
    static int s_eye = -1;
    static RECT s_windowed{};
    const bool want = g_wantFull.load();
    const int eye = g_eyeMode.load();
    if (want == s_full && (!want || eye == s_eye)) return;
    if (want) {
        if (!s_full) GetWindowRect(h, &s_windowed);
        MONITORINFO mi{sizeof(mi)};
        HWND owner = GetWindow(h, GW_OWNER);
        GetMonitorInfoW(MonitorFromWindow(owner ? owner : h, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT& m = mi.rcMonitor;
        const LONG mw = m.right - m.left, mh = m.bottom - m.top;
        LONG w = mw, ht = static_cast<LONG>(mw / view_aspect());
        if (ht > mh) { ht = mh; w = static_cast<LONG>(mh * view_aspect()); }
        SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(h, nullptr, m.left + (mw - w) / 2, m.top + (mh - ht) / 2, w, ht,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(h, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        // Back to the windowed size, its height refitted to the eye mode now shown.
        RECT frame{0, 0, 0, 0};
        AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_NOACTIVATE);
        const LONG w = s_windowed.right - s_windowed.left;
        const LONG ch = static_cast<LONG>((w - (frame.right - frame.left)) / view_aspect());
        SetWindowPos(h, nullptr, s_windowed.left, s_windowed.top, w, ch + (frame.bottom - frame.top),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    s_full = want;
    s_eye = eye;
    XRSIM_LOG("xrsim: preview %s", want ? "full screen" : "windowed");
}

void reconcile() {
    if (g_reloadKeymap.exchange(false)) load_keymap();

    // Hooks follow `input`. A hook thread that failed to install clears
    // g_wantInput itself, so this does not retry in a loop.
    const bool wantInput = g_wantInput.load();
    if (wantInput && !g_hookThread.joinable()) hooks_start();
    else if (g_hookThread.joinable() && (!wantInput || !g_hookAlive.load())) hooks_stop();
    if (g_hookAlive.load()) {
        // Focus left the game: let go of everything held.
        static bool s_wasFg = true;
        const bool fg = own_process_foreground();
        if (s_wasFg && !fg) {
            std::lock_guard<std::mutex> lock(g_inMutex);
            release_all_locked();
        }
        s_wasFg = fg;
    }

    // The window follows `preview`.
    const bool wantPreview = g_wantPreview.load();
    HWND h = g_hwnd.load();
    if (h && !IsWindow(h)) {
        // The game recreated its window and took the owned preview with it.
        g_previewShown.store(false);
        g_hwnd.store(nullptr);
        h = nullptr;
    }
    if (wantPreview && !h && create_window()) h = g_hwnd.load();
    if (h) {
        const bool shown = IsWindowVisible(h) != FALSE;
        if (wantPreview && !shown) ShowWindow(h, SW_SHOWNOACTIVATE);
        if (!wantPreview && shown) ShowWindow(h, SW_HIDE);
        g_previewShown.store(wantPreview);
        if (wantPreview) {
            apply_fullscreen(h);
            update_title(h);
        }
        update_legend(h, wantPreview);
    }
}

void thread_proc() {
    g_threadId.store(GetCurrentThreadId());
    join_user_desktop();
    load_keymap();
    while (g_running.load()) {
        // Wake on any message or every 30 ms to reconcile the wanted state.
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 30, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        reconcile();
    }
    hooks_stop();
    g_previewShown.store(false);
    if (g_legend) DestroyWindow(g_legend);
    g_legend = nullptr;
    UnregisterClassW(kLegendClass, this_module());
    if (HWND h = g_hwnd.exchange(nullptr)) {
        ShowWindow(h, SW_HIDE);
        DestroyWindow(h);
    }
    UnregisterClassW(kClassName, this_module());
}

bool env_on(const char* name) {
    char v[8] = {};
    return GetEnvironmentVariableA(name, v, sizeof(v)) > 0 && v[0] != '0';
}

// Start and stop are serialised, and a command that lands while the control
// channel is shutting down cannot start a thread nobody will join.
std::mutex g_lifeMutex;
bool g_closed = true;

void ensure_thread() {
    std::lock_guard<std::mutex> lock(g_lifeMutex);
    if (g_closed || g_running.load()) return;
    g_running.store(true);
    g_thread = std::thread(thread_proc);
}

} // namespace

void window_start() {
    {
        std::lock_guard<std::mutex> lock(g_lifeMutex);
        g_closed = false;
    }
    if (env_on("BVR_XRSIM_PREVIEW")) g_wantPreview.store(true);
    if (env_on("BVR_XRSIM_INPUT")) g_wantInput.store(true);
    if (env_on("BVR_XRSIM_PREVIEW_FULL")) g_wantFull.store(true);
    if (g_wantPreview.load() || g_wantInput.load()) ensure_thread();
}

void window_stop() {
    std::lock_guard<std::mutex> lock(g_lifeMutex);
    g_closed = true;
    if (!g_running.exchange(false)) return;
    if (!g_thread.joinable()) return;
    // Bounded: the caller is the game's thread inside xrDestroyInstance, and a
    // user32 call on the window thread that waits on the game's own window must
    // not hang the teardown. A thread that misses the deadline is left to finish.
    if (WaitForSingleObject(g_thread.native_handle(), 2000) == WAIT_OBJECT_0) {
        g_thread.join();
    } else {
        XRSIM_LOG("xrsim: the window thread did not stop within 2 s - detached");
        g_thread.detach();
    }
    g_threadId.store(0);
}

void window_detach_thread_at_process_exit() {
    if (g_thread.joinable()) g_thread.detach();
    if (g_hookThread.joinable()) g_hookThread.detach();
}

void window_set_preview(bool on) {
    g_wantPreview.store(on);
    if (on) ensure_thread();
}
void window_set_eye(int mode) { g_eyeMode.store(mode % 3); }
void window_set_full(bool on) { g_wantFull.store(on); }
void window_set_legend(bool on) { g_wantLegend.store(on); }
void window_set_input(bool on) {
    g_wantInput.store(on);
    if (on) ensure_thread();
}
void window_reload_keymap() { g_reloadKeymap.store(true); }
void window_accept_injected(bool on) { g_acceptInjected.store(on); }

HWND window_preview_target(int* eyeMode) {
    if (!g_previewShown.load()) return nullptr;
    if (eyeMode) *eyeMode = g_eyeMode.load();
    return g_hwnd.load();
}

bool window_preview_on() { return g_previewShown.load(); }
bool window_input_on() {
    if (!g_hookAlive.load()) return false;
    std::lock_guard<std::mutex> lock(g_inMutex);
    return g_inputOn;
}
int window_eye_mode() { return g_eyeMode.load(); }

bool window_consume(ManualFrame& out, ManualParams& params) {
    if (!g_running.load()) return false;
    std::lock_guard<std::mutex> lock(g_inMutex);
    if (!g_everActive) return false;
    out = g_in;
    params = g_params;
    for (uint32_t& p : g_in.presses) p = 0;
    g_in.mouseDx = g_in.mouseDy = g_in.wheel = 0.0f;
    return true;
}

} // namespace xrsim
