# A real pad's buttons left out in VR (2026-10-20)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_ignore_real_buttons_in_vr(true)`

**Core default:** a real/virtual XInput pad's buttons are merged with the VR pad

**Why it might not transfer:** BS1 opts in: a virtual pad (Virtual Desktop / Steam Input / ViGEm emulation) reported RB held from the first packet and held the weapon grip down for a whole headset session. Sticks and triggers still merge; with no VR input live the real pad is merged in full. Another game opts in only if nobody plays it with a real pad and VR controllers together.
