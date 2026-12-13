#include "game/bioshock1r/startup_windows.h"

#include "core/util/log.h"
#include "game/bioshock1r/patterns.h"

#include <windows.h>
#include <MinHook.h>

#include <algorithm>

namespace bvr::b1r::startup_windows {
namespace {

using CreateDialogFn = HWND(WINAPI*)(HINSTANCE, LPCWSTR, HWND, DLGPROC, LPARAM);
using CreateWindowFn = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                     LPVOID);
CreateDialogFn g_createDialog = nullptr;
CreateWindowFn g_createWindow = nullptr;
WNDPROC g_splashProc = nullptr;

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
    HWND wnd = g_createWindow(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (wnd && !IS_INTRESOURCE(cls) && !wcscmp(cls, patterns::kGameWindowClass)) paint_game_window(wnd);
    return wnd;
}

} // namespace

void install() {
    void *dialog = nullptr, *window = nullptr;
    if (MH_CreateHookApiEx(L"user32.dll", "CreateWindowExW", reinterpret_cast<void*>(&CreateWindowDetour),
                           reinterpret_cast<void**>(&g_createWindow), &window) != MH_OK ||
        MH_CreateHookApiEx(L"user32.dll", "CreateDialogParamW", reinterpret_cast<void*>(&CreateDialogDetour),
                           reinterpret_cast<void**>(&g_createDialog), &dialog) != MH_OK ||
        MH_EnableHook(window) != MH_OK || MH_EnableHook(dialog) != MH_OK)
        BVR_LOG("[b1r] start-up windows: hook failed, they stay as the game has them");
}

} // namespace bvr::b1r::startup_windows
