# 2026-07-31 - BS1's square-backbuffer policy does NOT apply to BS2, and the resolution lane is per-game in FILE as well as in shape

**2026-07-31 Â· session 32 Â· BS1's square-backbuffer policy does NOT apply to BS2, and the
resolution lane is per-game in FILE as well as in shape.** BS1's settled policy (set the ASPECT
with the resolution lane, leave the FOV option alone, because a square backbuffer fills a
roughly-square headset eye) is now explicitly scoped to BS1. Measured on BS2: a 2048x2048
backbuffer renders the scene into a 2048x1421 viewport with a black band, collapses the world
horizontal from 100 to 67.7 deg, and produces a ray block whose two vertical encodings disagree -
i.e. the projection stops being a consistent perspective off 16:9. On BS2 the resolution lane is
therefore a SHARPNESS lever at 16:9, not an aspect-matching one, until a bisection finds which
aspects (if any) BS2 renders full-height. Also per-game: BS2's viewport lives in `Shared.ini`
`[SharedOptions] ViewportX/Y`, and the `[WinDrv.WindowsClient]` keys BS1's whole lane writes are
IGNORED by BS2 (they are an output the game rewrites from its live state). `game_ini` is
duplicated per adapter rather than shared, following the recorded duplicate-now seam policy - a
third consumer should trigger the extraction, and the generic part (section-scoped ini editing
with backup + temp + ReplaceFileW + read-back) is what would move.
