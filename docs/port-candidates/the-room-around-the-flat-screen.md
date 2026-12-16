# The room around the flat screen (2026-10-22/24)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::vr::set_room_snapshot(true)`, and the adapter publishes `set_room_world_yaw` each camera frame (BS1: `room_capture.cpp`; per-level files and the capture sweep are BS1's)

**Core default:** off: loading screens and menus in the dark, as before

**Why it might not transfer:** A cubemap of the last room, under the flat screen (a cube layer, or a stereo projection backdrop where the runtime has none - Virtual Desktop). Needs the adapter's world yaw, a map name for per-level files, and the eye processor's depth (`provide_room_depth`) for stereo. Headset-seen on BS1 only.
