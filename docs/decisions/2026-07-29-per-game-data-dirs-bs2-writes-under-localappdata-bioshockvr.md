# 2026-07-29 - per-game data dirs - BS2 writes under `%LOCALAPPDATA%\BioshockVR\bs2\`, BS1's flat layout is FROZEN

**2026-07-29 (session 24, M10): per-game data dirs - BS2 writes under
`%LOCALAPPDATA%\BioshockVR\bs2\`, BS1's flat layout is FROZEN.** The alternative
(subfolders for both, with a migration) was rejected: BS1 is released at v0.4.1, an
external tester is mid-crash-investigation, and the calibration inis
(vrpreset/hands/weapons) must not move or be clobberable by a BS2 session. Mechanism:
`log::init(subdir)` appends the game-layer-supplied subfolder; empty keeps the BS1
strings byte-identical. Two data-dir bypasses (command.txt in the BS1 poller,
framedump in core's frame inspector) were rerouted through `log::data_dir()` so every
future consumer inherits the subdir automatically. Rule going forward: NOTHING
composes `%LOCALAPPDATA%\BioshockVR` by hand; everything asks `log::data_dir()`.
