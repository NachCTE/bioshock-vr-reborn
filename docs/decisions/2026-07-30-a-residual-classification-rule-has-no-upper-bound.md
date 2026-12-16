# 2026-07-30 - a residual classification rule has no upper bound, and one had already shipped

**2026-07-30 (session 30): a residual classification rule has no upper bound, and one had
already shipped.** The in-frame effect test was "textureless AND not the bar vertex count",
which is the complement of two things rather than a description of one. The live census had
already recorded a 1493-vertex textureless draw - a tessellated vector shape, not a
full-screen fill - and the residual rule was rendering it into the eye image. It is now a
positive bound (`vertexCount <= 8`, retunable via `vrcine effects verts <n>`), and anything
outside it goes back to the panel. Same shape as the session-29 bar fingerprint decision: the
vertex count is a named, live-retunable constant and every other count still logs once, so a
wrong bound shows up as data instead of as a silent miss.
