# 2026-07-23 - IGameAdapter introduced incrementally

**2026-07-23 · IGameAdapter introduced incrementally.** DR-4 ships `capabilities`/`init`/
`setFov`/`drawDebugUi` only; `onCalcView`, `execConsole`, aim/hands/re-entry land with the
milestone that consumes them (M3+). Each deferred method needs type design (`CameraOverride`,
`Pose`, `GameState`, ...) that the consuming milestone should inform - stubbing them now would
be speculation. The interface is in-process only, so growing it later is a one-line change
per adapter. The full target shape stays documented above.
