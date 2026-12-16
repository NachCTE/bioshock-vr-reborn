# 2026-07-29 - core/adapter seam-leak inventory (the M10 acceptance criterion), and the policy: duplicate-in-b2r now, unify once BS2 stabilizes

**2026-07-29 (session 24, M10): core/adapter seam-leak inventory (the M10 acceptance
criterion), and the policy: duplicate-in-b2r now, unify once BS2 stabilizes.**
Bringing up the second adapter surfaced these leaks, each consciously NOT fixed this
session to keep released BS1 code untouched (fixing them means refactoring v0.4.1
paths in the same session that brings up a new game):
1. The command-file seam lives in each ADAPTER, not core - a skeleton adapter has no
   commands until its first engine hook fires (BS2's poller now ticks from the
   ProcessEvent detour; BS1's from CalcView). The poll/parse/dispatch mechanics are
   duplicated, and core-owned commands (memscan family, dumpframe, vrinput, vrpace)
   are BS1-only vocabulary until the dispatcher moves to a shared home.
2. The vrpreset/hands/weapons serializer persists CORE state (vr, input, hud) from
   BS1 adapter code - b2r deliberately writes no ini at all until this is resolved.
3. The strict-gameplay predicate, 1 Hz heartbeat shape, and the whole 6DOF head-drive
   math (recenter latch, integer yaw residual, dual-frame position rotation) are
   duplicated in b2r/camera.cpp - candidates for game/shared once BS2's copy has
   survived in-headset use.
4. `ue_math.h` moved to `game/shared/` (pure engine math, no addresses) with
   temporary `bvr::b1r`/`bvr::b2r` using-aliases so adapter code keeps unqualified
   spellings - a shared game-layer namespace convention is still owed.
5. `IGameAdapter` remains the 4-method seam (capabilities/init/setFov/drawDebugUi);
   the documented 9-method target in this file's earlier sections is aspirational.
   BS2 confirms the pull-based reality works for a second game; the doc gap stays
   until the interface actually grows.
Docs restructure that goes with all this: game-specific knowledge bases moved to
per-game folders (docs/bioshock1/, docs/bioshock2/ - ENGINE_NOTES + TESTING each);
project-wide docs (STATUS/ROADMAP/ARCHITECTURE/RESEARCH) stay at docs/ root.
