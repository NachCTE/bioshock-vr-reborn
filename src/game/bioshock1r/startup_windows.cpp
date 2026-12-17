#include "game/bioshock1r/startup_windows.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"

#include <windows.h>
#include <intrin.h>
#include <MinHook.h>

#include <algorithm>
#include <cstring>

namespace bvr::b1r::startup_windows {
namespace {

using CreateDialogFn = HWND(WINAPI*)(HINSTANCE, LPCWSTR, HWND, DLGPROC, LPARAM);
using CreateWindowFn = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                     LPVOID);
using MoveWindowFn = BOOL(WINAPI*)(HWND, int, int, int, int, BOOL);
using GetClientRectFn = BOOL(WINAPI*)(HWND, LPRECT);
CreateDialogFn g_createDialog = nullptr;
CreateWindowFn g_createWindow = nullptr;
MoveWindowFn g_moveWindow = nullptr;
GetClientRectFn g_getClientRect = nullptr;
WNDPROC g_splashProc = nullptr;
WNDPROC g_gameProc = nullptr;
HWND g_gameWindow = nullptr;
bvr::pattern_scan::ProcessImage g_image{};
SIZE g_asked{}; // the window the engine thinks it has, frame included
SIZE g_frame{}; // what the engine's own style adds around the render, so g_asked less this is the render's shape
bool g_userSized = false; // dragged to a size of the user's own, which the engine's SetRes keeps

LRESULT CALLBACK SplashProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_WINDOWPOSCHANGING) reinterpret_cast<WINDOWPOS*>(lp)->flags &= ~SWP_SHOWWINDOW;
    return CallWindowProcW(g_splashProc, wnd, msg, wp, lp);
}

HWND WINAPI CreateDialogDetour(HINSTANCE inst, LPCWSTR name, HWND parent, DLGPROC proc, LPARAM param) {
    HWND wnd = g_createDialog(inst, name, parent, proc, param);
    if (wnd && !g_splashProc && name == MAKEINTRESOURCEW(patterns::kSplashDialogId) && inst == GetModuleHandleW(nullptr))
        g_splashProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&SplashProc)));
    return wnd;
}

// The engine asks for a window as large as the eye render. The swapchain keeps that size whatever the window is (Present
// stretches), so the window takes half the height of the desktop in the same proportions.
void desktop_size(int& w, int& h) {
    g_asked = {w, h};
    RECT work{};
    if (w <= 0 || h <= 0 || !SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) return;
    const int height = (work.bottom - work.top) / 2;
    if (h <= height) return;
    w = MulDiv(w, height, h);
    h = height;
}

bool windowed(DWORD style) { return (style & WS_CAPTION) == WS_CAPTION; }

// Present stretches the frame over the client area, so a drag keeps the render's proportions. The edge or corner being
// dragged moves; the opposite one stays put.
void keep_proportions(HWND wnd, WPARAM edge, RECT& r) {
    const int rw = g_asked.cx - g_frame.cx, rh = g_asked.cy - g_frame.cy;
    if (rw <= 0 || rh <= 0) return;
    RECT win{}, client{};
    GetWindowRect(wnd, &win);
    g_getClientRect(wnd, &client);
    const int fw = (win.right - win.left) - client.right, fh = (win.bottom - win.top) - client.bottom;
    int cw = r.right - r.left - fw, ch = r.bottom - r.top - fh;
    if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM) cw = MulDiv(ch, rw, rh);
    else ch = MulDiv(cw, rh, rw);
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT) r.top = r.bottom - ch - fh;
    else r.bottom = r.top + ch + fh;
    if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT) r.left = r.right - cw - fw;
    else r.right = r.left + cw + fw;
}

// The engine hides the cursor and locks it inside the window, so nobody could drag the window or leave it. A VR game has
// no use for mouse look.
void __fastcall SetMouseCaptureDetour(void*, void*, int, int, int) {}

LRESULT CALLBACK GameProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (windowed(GetWindowLongW(wnd, GWL_STYLE))) {
        // The engine stops its frames and the game when it hears that the focus is gone.
        if (msg == WM_KILLFOCUS || (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE)) return 0;
        // It would render at the window's size.
        if (msg == WM_SIZE) return 0;
        if (msg == WM_SIZING) {
            g_userSized = true;
            keep_proportions(wnd, wp, *reinterpret_cast<RECT*>(lp));
            return TRUE;
        }
    }
    // A sizing border, whatever style the engine gives the window later.
    if (msg == WM_STYLECHANGING && wp == GWL_STYLE) {
        auto* change = reinterpret_cast<STYLESTRUCT*>(lp);
        if (windowed(change->styleNew)) change->styleNew |= WS_THICKFRAME;
    }
    return CallWindowProcW(g_gameProc, wnd, msg, wp, lp);
}

// The engine's SetRes.
BOOL WINAPI MoveWindowDetour(HWND wnd, int x, int y, int w, int h, BOOL repaint) {
    if (wnd && wnd == g_gameWindow && windowed(GetWindowLongW(wnd, GWL_STYLE))) {
        desktop_size(w, h);
        RECT at{};
        if (g_userSized && GetWindowRect(wnd, &at)) w = at.right - at.left, h = at.bottom - at.top;
    }
    return g_moveWindow(wnd, x, y, w, h, repaint);
}

// The engine's frame is as large as the window's client area, or as the render if that is smaller: the small window put
// the start-up logos in a corner of the frame.
BOOL WINAPI GetClientRectDetour(HWND wnd, LPRECT rect) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - reinterpret_cast<uintptr_t>(g_image.base);
    const BOOL ok = g_getClientRect(wnd, rect);
    if (ok && wnd && wnd == g_gameWindow && caller < g_image.size && windowed(GetWindowLongW(wnd, GWL_STYLE)))
        *rect = {0, 0, g_asked.cx, g_asked.cy};
    return ok;
}

void fill_black(HWND wnd) {
    RECT area{};
    GetClientRect(wnd, &area);
    HDC dc = GetDC(wnd);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    ReleaseDC(wnd, dc);
}

// It is created visible, has no background brush and ignores WM_ERASEBKGND.
void paint_game_window(HWND wnd) {
    fill_black(wnd);
    // It can be larger than the screen, and what is off the screen does not get painted.
    constexpr UINT kMoveOnly = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE;
    RECT at{};
    GetWindowRect(wnd, &at);
    const int x = std::min<int>(at.left, GetSystemMetrics(SM_CXSCREEN) - (at.right - at.left));
    const int y = std::min<int>(at.top, GetSystemMetrics(SM_CYSCREEN) - (at.bottom - at.top));
    if (x == at.left && y == at.top) return;
    SetWindowPos(wnd, nullptr, x, y, 0, 0, kMoveOnly);
    fill_black(wnd);
    SetWindowPos(wnd, nullptr, at.left, at.top, 0, 0, kMoveOnly);
}

HWND WINAPI CreateWindowDetour(DWORD ex, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w, int h,
                               HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    const bool game = !IS_INTRESOURCE(cls) && !wcscmp(cls, patterns::kGameWindowClass);
    if (game && windowed(style)) {
        RECT frame{};
        if (AdjustWindowRectEx(&frame, style, FALSE, ex)) g_frame = {frame.right - frame.left, frame.bottom - frame.top};
        desktop_size(w, h);
        style |= WS_THICKFRAME;
    }
    HWND wnd = g_createWindow(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (wnd && game) {
        paint_game_window(wnd);
        g_gameWindow = wnd;
        g_gameProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&GameProc)));
    }
    return wnd;
}

// The engine starts with the mouse as the active device, and any key press brings it back, so the menus showed their
// cursor in the headset until the controllers were read. The jump over the cursor becomes unconditional.
bool hide_menu_cursor(const bvr::pattern_scan::ProcessImage& image) {
    uint8_t* test = const_cast<uint8_t*>(image.base) + patterns::kMovieCursorTestRva;
    if (!bvr::pattern_scan::is_memory_valid(test, sizeof patterns::kMovieCursorTest) ||
        memcmp(test, patterns::kMovieCursorTest, sizeof patterns::kMovieCursorTest) != 0)
        return false;
    uint8_t* jump = test + sizeof patterns::kMovieCursorTest - 1;
    DWORD old = 0;
    if (!VirtualProtect(jump, 1, PAGE_EXECUTE_READWRITE, &old)) return false;
    *jump = 0xEB;
    VirtualProtect(jump, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), jump, 1);
    return true;
}

} // namespace

void install(const bvr::pattern_scan::ProcessImage& image) {
    g_image = image;
    uint8_t* capture = const_cast<uint8_t*>(image.base) + patterns::kSetMouseCaptureRva;
    if (!bvr::pattern_scan::is_memory_valid(capture, sizeof patterns::kSetMouseCaptureHead) ||
        memcmp(capture, patterns::kSetMouseCaptureHead, sizeof patterns::kSetMouseCaptureHead) != 0 ||
        MH_CreateHook(capture, reinterpret_cast<void*>(&SetMouseCaptureDetour), nullptr) != MH_OK ||
        MH_QueueEnableHook(capture) != MH_OK)
        BVR_LOG("[b1r] the engine's mouse capture is not hooked, the cursor stays locked in the game window");
    void *dialog = nullptr, *window = nullptr, *move = nullptr, *client = nullptr;
    if (MH_CreateHookApiEx(L"user32.dll", "CreateWindowExW", reinterpret_cast<void*>(&CreateWindowDetour),
                           reinterpret_cast<void**>(&g_createWindow), &window) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "CreateDialogParamW", reinterpret_cast<void*>(&CreateDialogDetour),
                           reinterpret_cast<void**>(&g_createDialog), &dialog) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "MoveWindow", reinterpret_cast<void*>(&MoveWindowDetour),
                           reinterpret_cast<void**>(&g_moveWindow), &move) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "GetClientRect", reinterpret_cast<void*>(&GetClientRectDetour),
                           reinterpret_cast<void**>(&g_getClientRect), &client) != MH_OK ||
        // All at once: each separate enable takes about 65 ms, and the game shows the splash meanwhile.
        MH_QueueEnableHook(window) != MH_OK || MH_QueueEnableHook(dialog) != MH_OK ||
        MH_QueueEnableHook(move) != MH_OK || MH_QueueEnableHook(client) != MH_OK || MH_ApplyQueued() != MH_OK)
        BVR_LOG("[b1r] start-up windows: hook failed, they stay as the game has them");
    if (!hide_menu_cursor(image)) BVR_LOG("[b1r] the menu's mouse cursor is not hidden");
}

} // namespace bvr::b1r::startup_windows
