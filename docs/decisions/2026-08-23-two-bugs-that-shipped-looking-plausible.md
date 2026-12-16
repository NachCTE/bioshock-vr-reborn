# 2026-08-23 (session 64 part 2, corrected) - two bugs that shipped looking plausible

The first cut of the comfort work built cleanly, logged convincingly and did
almost nothing. Both causes are worth writing down because neither is visible in
a diff and both are easy to write again.

**GetTickCount64 cannot see a frame.** It has ~15.6 ms resolution and CalcView
runs at ~118/s, so most frames are 8.5 ms apart and the counter does not move
between them. The rotation freeze computed `dt` from it and treated `dt == 0` as
"I was not called last frame, re-arm the reference" - which fired on roughly
every other frame, re-armed constantly, and therefore never accumulated a single
unit of the offset the whole feature exists to accumulate. It logged its own
"freeze ON" line happily. **Anything differencing per-frame state needs QPC**;
`GetTickCount64` is fine for the throttles it is used for elsewhere in this tree
and wrong for anything at frame cadence.

**A comfort filter must not live inside the head-drive block.** Both the freeze
and the scripted-scene turn were applied inside `if (loc && rot && driveHead)`,
which is skipped precisely when the game owns the camera - i.e. during the
scripted scenes they exist to handle. The right stick did nothing during a scene
because the code that would have turned the camera was never reached. The
accumulators now advance in `scripted::observe()`, which runs on every CalcView
unconditionally, and the result is applied in the unconditional `if (rot)` block.

**The general shape:** a feature gated on a condition that is false exactly when
the feature is needed. Worth checking for directly whenever a comfort or
scripted-scene behaviour is added, because it reads as correct at every step.
