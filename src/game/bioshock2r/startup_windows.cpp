#include "game/bioshock2r/startup_windows.h"

#include "core/util/log.h"

#include <intrin.h>
#include <MinHook.h>

#include <algorithm>

namespace bvr::b2r {
namespace {

using CreateDialogFn = HWND(WINAPI*)(HINSTANCE, LPCWSTR, HWND, DLGPROC, LPARAM);
using CreateWindowFn = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                     LPVOID);
using MoveWindowFn = BOOL(WINAPI*)(HWND, int, int, int, int, BOOL);
using GetClientRectFn = BOOL(WINAPI*)(HWND, LPRECT);
using ClipCursorFn = BOOL(WINAPI*)(const RECT*);
CreateDialogFn g_createDialog = nullptr;
CreateWindowFn g_createWindow = nullptr;
MoveWindowFn g_moveWindow = nullptr;
GetClientRectFn g_getClientRect = nullptr;
ClipCursorFn g_clipCursor = nullptr;
WNDPROC g_splashProc = nullptr;
WNDPROC g_gameProc = nullptr;
HWND g_gameWindow = nullptr;
bvr::pattern_scan::ProcessImage g_image{};
SIZE g_asked{}; // the window the engine thinks it has, frame included
StartupWindows* g_self = nullptr;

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

LRESULT CALLBACK GameProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (windowed(GetWindowLongW(wnd, GWL_STYLE))) {
        // The engine stops its frames and the game when it hears that the focus is gone.
        if (msg == WM_KILLFOCUS || (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE)) return 0;
        // It would render at the window's size.
        if (msg == WM_SIZE) return 0;
    }
    return CallWindowProcW(g_gameProc, wnd, msg, wp, lp);
}

// The engine's SetRes.
BOOL WINAPI MoveWindowDetour(HWND wnd, int x, int y, int w, int h, BOOL repaint) {
    if (wnd && wnd == g_gameWindow && windowed(GetWindowLongW(wnd, GWL_STYLE))) desktop_size(w, h);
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

// The engine locks the mouse inside the window it thinks it has, so nobody could drag the small window or leave it.
BOOL WINAPI ClipCursorDetour(const RECT* rect) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - reinterpret_cast<uintptr_t>(g_image.base);
    if (rect && caller < g_image.size && g_gameWindow && windowed(GetWindowLongW(g_gameWindow, GWL_STYLE)))
        rect = nullptr;
    return g_clipCursor(rect);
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

} // namespace

LRESULT CALLBACK StartupWindows::SplashProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_WINDOWPOSCHANGING) reinterpret_cast<WINDOWPOS*>(lp)->flags &= ~SWP_SHOWWINDOW;
    return CallWindowProcW(g_splashProc, wnd, msg, wp, lp);
}

HWND WINAPI StartupWindows::CreateDialogDetour(HINSTANCE inst, LPCWSTR name, HWND parent, DLGPROC proc, LPARAM param) {
    HWND wnd = g_createDialog(inst, name, parent, proc, param);
    if (wnd && !g_splashProc && name == MAKEINTRESOURCEW(g_self->splashDialogId_) && inst == GetModuleHandleW(nullptr))
        g_splashProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&SplashProc)));
    return wnd;
}

HWND WINAPI StartupWindows::CreateWindowDetour(DWORD ex, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w,
                                               int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    const bool game = !IS_INTRESOURCE(cls) && !wcscmp(cls, g_self->windowClass_);
    if (game && windowed(style)) desktop_size(w, h);
    HWND wnd = g_createWindow(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (wnd && game) {
        paint_game_window(wnd);
        g_gameWindow = wnd;
        g_gameProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&GameProc)));
    }
    return wnd;
}

bool StartupWindows::decoupled() {
    return g_gameWindow && IsWindow(g_gameWindow) && windowed(GetWindowLongW(g_gameWindow, GWL_STYLE));
}

void StartupWindows::render_at(int w, int h) {
    g_asked = {w, h};
    CallWindowProcW(g_gameProc, g_gameWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(w, h));
}

void StartupWindows::install(const bvr::pattern_scan::ProcessImage& image) {
    g_self = this;
    g_image = image;
    void *dialog = nullptr, *window = nullptr, *move = nullptr, *client = nullptr, *clip = nullptr;
    if (MH_CreateHookApiEx(L"user32.dll", "CreateWindowExW", reinterpret_cast<void*>(&CreateWindowDetour),
                           reinterpret_cast<void**>(&g_createWindow), &window) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "CreateDialogParamW", reinterpret_cast<void*>(&CreateDialogDetour),
                           reinterpret_cast<void**>(&g_createDialog), &dialog) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "MoveWindow", reinterpret_cast<void*>(&MoveWindowDetour),
                           reinterpret_cast<void**>(&g_moveWindow), &move) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "GetClientRect", reinterpret_cast<void*>(&GetClientRectDetour),
                           reinterpret_cast<void**>(&g_getClientRect), &client) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "ClipCursor", reinterpret_cast<void*>(&ClipCursorDetour),
                           reinterpret_cast<void**>(&g_clipCursor), &clip) != MH_OK ||
        MH_QueueEnableHook(window) != MH_OK || MH_QueueEnableHook(dialog) != MH_OK ||
        MH_QueueEnableHook(move) != MH_OK || MH_QueueEnableHook(client) != MH_OK || MH_QueueEnableHook(clip) != MH_OK || MH_ApplyQueued() != MH_OK)
        BVR_LOG("start-up windows: hook failed, they stay as the game has them");
}

} // namespace bvr::b2r
