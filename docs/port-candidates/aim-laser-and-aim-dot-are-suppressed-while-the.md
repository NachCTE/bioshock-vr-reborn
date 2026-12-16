# Aim laser and aim dot are suppressed while the panel is open

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_runtime.cpp` `build_laser_from` / `build_aim_dot_slot`

**Risk to BS2 / Infinite:** All three games. The beam lands on the panel and fights the cursor for the same pixels. Suppression only - the user's `laserOn` setting is untouched. The CROSSHAIR half of this is BS1-only (`bioshock1r/camera.cpp` `assert_crosshair`), because it goes through that game's engine SET handler; BS2/Infinite would each need their own.
