#pragma once

#include "core/hooks/pattern_scan.h"

#include <windows.h>

namespace bvr::game {

// SteamVR puts the game's window on its theater screen until the headset switches to VR. Hides the 343x82 splash, which
// it stretches into a banner, and makes the game window black instead of white until its first frame. That window must
// stay visible: Steam closes its own menu in the headset when it appears.
// A windowed game window is also an ordinary one: half the desktop's height, free to drag, and the game running when it
// loses the focus, with the mouse never locked in it. The engine still renders at the size it asked for. One per process.
class StartupWindows {
public:
    StartupWindows(int splashDialogId, const wchar_t* windowClass)
        : splashDialogId_(splashDialogId), windowClass_(windowClass) {}

    // Before the game creates its splash. Hooks queued by the caller go in with these, all at once: each separate
    // enable takes about 65 ms, and the game shows the splash meanwhile.
    void install(const bvr::pattern_scan::ProcessImage& image);

    // The game's window is windowed, so the engine renders at the size it asked for rather than at the window's.
    static bool decoupled();
    // The engine renders at w x h from now on, as after a resize, while the window stays as it is. The window's thread.
    static void render_at(int w, int h);

private:
    static LRESULT CALLBACK SplashProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp);
    static HWND WINAPI CreateDialogDetour(HINSTANCE inst, LPCWSTR name, HWND parent, DLGPROC proc, LPARAM param);
    static HWND WINAPI CreateWindowDetour(DWORD ex, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w, int h,
                                          HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);

    int splashDialogId_;
    const wchar_t* windowClass_;
};

} // namespace bvr::game
