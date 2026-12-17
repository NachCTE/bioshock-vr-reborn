# Desktop window frame rate (2026-12-17)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::desktop_present::set_window_fps(fps)` in the adapter's `init()` (BS1: `-fpscap N`, else `[Bioshock1R] DesktopWindowFps`, default 0; `xrsim-launch.ps1` passes `-fpscap 10`)

**Core default:** 0: the desktop window is presented every frame, as before

**Why it might not transfer:** It skips the game's own Present on frames that already went to the headset, and flushes the context instead. BS1's headset frames come from copies made before that Present; a game whose eye frames depend on Present itself (a flip it reads back, a frame counter it keeps there) would lose them. Check that the headset image is untouched with the window at a low rate. Simulator-tested on BS1.
