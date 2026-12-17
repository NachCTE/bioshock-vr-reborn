# 2026-07-29 - a loading screen is not a deadlock

**2026-07-29 (session 23): a loading screen is not a deadlock.** The reentry watchdog's
signature (stereo on, game thread inside a hooked call, builds and presents both
frozen for 1.2 s) is satisfied HONESTLY by a level load, so the first load after
VR PRESET 1 auto-disabled stereo and left the user in flat-per-eye VR until they
pressed the preset a second time - user-reported, then reproduced flat. The watchdog
now stands down while `hud::screen_only()` is true, and an auto-off records that IT
was the cause and re-arms once builds and presents advance again with the game thread
outside our detours for 500 ms. A deliberate `vrstereo off` / `reentry unhook` clears
that flag, so the watchdog can never resurrect a state the user turned off.
Coverage consciously reduced: the main menu also trips `screen_only`, so deadlock
detection is inert there. Judged acceptable because the event kicks are opt-in
(`wdkick` defaults off) and the auto-off "recovery" never actually recovered - its own
message told the user to kill the game.
