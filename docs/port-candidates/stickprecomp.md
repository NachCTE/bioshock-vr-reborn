# `StickPrecomp` - undo the game's per-axis movement deadzone

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** rides on `bvr::input::set_pad_brvr_defaults(true)`; the state itself is `bvr::input::set_stick_precomp(bool)` / `set_game_stick_deadzone(float)` (`xinput_bridge.h`)

**Core default:** **off** (`g_stickPrecomp{false}`)

**Why it might not transfer:** The 0.225 band is BS1's, read off its own `User.ini` bindings. **It only matters at all if the movement stick is being ROTATED** - it exists to stop head-relative locomotion bending the walk direction, and with `moveDirInstant` off it is a no-op. BS2's bindings need reading; Infinite is UE3 and the whole shape is suspect. A wrong value here bends the walk rather than fixing it.
