# 2026-07-31 - cb0 layout offsets are PER-GAME constants, published by the adapter, with a self-correcting hunt as backstop

**2026-07-31 Â· session 32 Â· cb0 layout offsets are PER-GAME constants, published by the adapter,
with a self-correcting hunt as backstop.** The screen-ray helper's float index was hardcoded to
BS1's 12 in both core (`hud_capture.cpp`) and the offline decoder. BS2's is 16 - same shape, four
floats later - so the live watch decoded nothing on BS2 and the offline decoder decoded zero
blocks. The offset is now `bvr::hud::set_ray_block_offset()`, published from
`bioshock2r/patterns.h` at adapter init, keeping engine constants in the per-game patterns header
as the project rule requires. Core also widened its cb0 copy window from 80 to 1344 bytes (a
block past float 19 was previously not even COPIED, so no offset could have rescued it) with
per-slot length tracking, and gained a hunt that only runs after the configured offset fails
repeatedly, adopting and LOGGING what it finds so a wrong constant names its own correction. BS1
is unaffected by construction (offset 12 validates on the first sample, so the hunt never runs)
and was regression-checked: WORLD tanH=1.191754 at 2048x2048, bit-identical to the banked
session-28 value.
