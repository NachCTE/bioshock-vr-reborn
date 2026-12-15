# bioshock-vr - Claude session guide

Native VR mod for BioShock Remastered, BioShock 2 Remastered and BioShock Infinite: a 32-bit DLL
injected via an `xinput1_3.dll` proxy shim, hooking the game's D3D11 renderer and the engine's
camera/aim paths, driven by an OpenXR session (Quest 3 via Virtual Desktop/VDXR or Steam
Link/SteamVR). Architecture is a game-agnostic VR core plus per-game adapters; the adapter
registry picks by host exe name (`BioshockHD.exe` -> bioshock1r, `Bioshock2HD.exe` -> bioshock2r,
`BioShockInfinite.exe` -> bioshockinf).

The two remasters are Vengeance (UE2.5). **BioShock Infinite is Unreal Engine 3 build 6829** - a
different engine, so no number transfers, and even shapes are suspect.

**This repo is a fork** (`origin` = NachCTE/bioshock-vr-reborn) of VR-Stereo-Hub/bioshock-trilogy-vr
(`upstream`). Its trunk is **`main`**: branch every session off `main` and merge back into it locally
when the work is tested. `upstream` is a source to pull from (its `staging` carries BioVRDev's BS1
work), never a PR target. See "Branches" below. The old per-game branches (`bioshock-2`,
`bioshock-infinite`) are historical; do not start work on them.

One commit is one logical change.

## Hard rules

- **NEVER commit game-derived content**: no decompiled UnrealScript, no extracted assets, no
  RenderDoc captures, nothing from the game folder. `tools/uscript/` is gitignored for a reason.
  Summarize findings in the per-game ENGINE_NOTES instead of pasting game code.
- **No direct quotes in code or the repo.** Comments, docs, commit messages and logs describe what a tester
  or reviewer reported in our own words; they never quote a person verbatim.
- **Commit messages**: plain conventional commits (`feat:`/`fix:`/`docs:`/`build:`/`tools:`/`chore:`),
  imperative, subject ≤72 chars. No trailers.
- **32-bit (Win32) only.** All three games are x86. The CMake guard will stop you; don't fight it.
- **No code from UEVR** (all-rights-reserved - concepts only). REFramework (MIT) may be adapted
  with an attribution comment in the file.
- Engine addresses/signatures live ONLY in the per-game `src/game/<title>/patterns.cpp/.h`, and
  every one is documented in that game's `docs/<game>/ENGINE_NOTES.md` with its derivation method.
  NEVER copy a number between games - same engine tree, different link; derive fresh.
- **BS2 is NOT bound by BS1's methods** (user directive, 2026-07-29 session 24). Much of BS1's
  machinery - the foreground/viewmodel FOV counter-modeling, weapon scaling compensation, aim-seam
  workarounds - exists because of BS1-specific limitations, not because it is the right design.
  If BS2's build affords a better or more native method (it has a native FOV slider, native
  dual-wield, ProcessEvent-by-name event hooking), USE THE BETTER METHOD. Before porting any BS1
  compensation machinery to BS2, first test whether BS2 needs it at all.
- **The same gate applies to Infinite, harder** - it is a different engine (UE3 build 6829), so
  no number transfers and even shapes are suspect. Check what UE3 does natively, test whether the
  BS1/BS2 defect even EXISTS, and only then port compensation machinery, and only the parts proven
  necessary. A mono screenshot is not a sufficient check for a lens question.
- **NEVER run BioShock Infinite while BioShock 2 is running** (user directive, 2026-07-31
  session 34). BS2 development runs in parallel and only one game can own the headset at a time.
  Check `Get-Process Bioshock2HD` before any test that launches or drives Infinite; if it is
  running, WAIT or POSTPONE the test - do not close the other game. Building, installing,
  packaging and tailing logs do NOT contend and must keep working while BS2 runs. The `-Game bsi`
  harness scripts enforce this via `tools/lib/assert-no-conflict.ps1`.
- **KEEP THE PER-GAME MODS DECOUPLED. Duplicate code is fine** (user directive, 2026-07-31
  session 34; the same was said for the BioShock Infinite mod). Copy a BS1 behaviour into
  `bioshock2r/` and adapt it rather than promoting it to `src/core/` or parameterising the BS1
  version - BS1 is the headset-accepted baseline and must not be put at risk to serve BS2, and
  BS1 regressions cost headset time to even detect. Put something in `src/core/` only when it is
  genuinely game-agnostic AND new; if a core change is unavoidable, keep it purely additive so
  no BS1 path changes behaviour. Consolidation and de-duplication are deferred to a dedicated
  "healing" session in the polish milestone.

## Branches

```
feature branch --(local merge)--> main --> push origin
upstream/staging, upstream/main --(pull in when wanted)--> feature branch
```

- `main` is the fork's trunk. Feature branches merge into it locally once tested; no PRs needed.
- `main` and the `v*` release tags are protected by GitHub rulesets ("Protect main", "Protect release
  tags", 2026-12-14). Contributors reach `main` only through a pull request with one approval, with every
  review thread resolved, and an approval given after the last push. Nobody can force-push or delete `main`,
  and nobody can create, move or delete a `v*` tag. Repository admins bypass both rulesets, so the owner's
  local merge and push still works.
- The upstream repo's PR/staging process (CONTRIBUTING.md, docs/ORG-PRACTICES.md) belongs to its
  maintainers and does not apply here. Do not open PRs against `upstream`.
- Upstream work comes in by merging or cherry-picking `upstream/*` into a feature branch, then
  re-testing in the simulator. That includes porting any RVAs it adds to the current game build.

## Session protocol

- **START**: read `docs/STATUS.md`, then the current milestone in `docs/ROADMAP.md`, then
  `git log --oneline -10`. **ALWAYS BRANCH FROM `main`** - every game ships from the same
  trunk; there is no per-game branch to hunt for. **Working on Infinite?** Same `main`, but
  the ladder is `docs/bioshockinfinite/ROADMAP.md` (milestones I0-I11 after the 2026-08-05
  BS2-shaped restructure), which is separate from M0-M10.
- Touching engine internals? Read the game's `docs/<game>/ENGINE_NOTES.md` first
  (`docs/bioshock1/`, `docs/bioshock2/` or `docs/bioshockinfinite/`). New findings go there, in
  the same commit as the code that uses them.
- **Before deriving an address, an offset or a behaviour, check `docs/TOOLS.md`** and use the
  tool that applies: headless IDA, the UnrealScript corpus, UModel + Blender, FFDec, host
  tests, the simulator. Static before runtime, runtime before headset. Run
  `.\tools\tool-paths.ps1` (with `-Init` if it reports the file MISSING) so the session
  knows which tools this machine has.
- **Validate in the SIMULATOR before handing a build to the user.** `tools\xrsim-launch.ps1`
  runs the game against `bvr_xrsim32.dll`, a simulated 32-bit OpenXR runtime that presents as a
  Quest 3, so head/hand poses, every controller button, deterministic frame stepping and per-eye
  compositor captures - **including the quad layers a window screenshot can never show** (the
  aim laser, the HUD panel) - are all scriptable with no headset. Asking the user to put the
  Quest 3 on for something the simulator could have answered is a wasted test session.
  Catalog: `docs/VERIFICATION.md`. Perceptual questions - comfort, judder, world scale, "does
  the weapon swim" - still need the headset, and still belong in the F10 overlay.
- Non-obvious design choices get a dated entry in the decision log at the bottom of
  `docs/ARCHITECTURE.md`.
- **Captures are deleted once analysed** (2026-10-22). An F10 capture (`%LOCALAPPDATA%\BioshockVR\dumps\afw-*`,
  the `hud-*` frames, a `poserec-*` recording) runs to hundreds of MB; a session's worth filled gigabytes. Read
  what a capture says (the raw frames, the pose files, the recording's table), write the finding into the
  docs, then delete the capture folder. Nothing from a capture is committed.
- **END**: rewrite the "Current state" and "Next steps" sections of `docs/STATUS.md`, append a
  dated session-log entry, tick `docs/ROADMAP.md` boxes, commit, push. A session that ends
  without pushing STATUS.md is a failed handoff.

## Build / install / test

```powershell
.\tools\build.ps1            # Debug build. CMake is NOT on PATH - script finds the VS-bundled one via vswhere
.\tools\build.ps1 -Release
.\tools\build.ps1 -Install [-Game bs1|bs2|bsi]   # build + copy DLLs to that game's folder (default bs1)
.\tools\install.ps1 [-Game bs1|bs2|bsi]          # copy already-built DLLs
.\tools\tail-log.ps1 [-Game bs1|bs2|bsi]         # follow the game's log (see data dirs below)

.\tools\xrsim-selftest.ps1                   # is the SIMULATED OpenXR runtime healthy?
.\tools\xrsim-launch.ps1 -Game bs1           # launch against the simulator (no headset needed)
.\tools\xrsim-cmd.ps1 "head rot 30 0 0"      # drive the simulated head/hands/controls
.\tools\xrsim-shot.ps1 -Out shot             # per-eye compositor capture + JSON to assert on

.\tools\tool-paths.ps1 [-Init]               # where IDA, Blender, UModel, ... are on this machine (local file)
.\tools\ida-run.ps1 -Game bs1 -Stage         # headless IDA (docs/IDA_WORKFLOW.md); then: ida-run.ps1 -Game bs1 <script.py>
.\tools\model-export.ps1 -Game bs1 -List <pkg>   # UModel; blender-run.ps1 for headless Blender (docs/MODEL_WORKFLOW.md)
.\tools\bsmesh-export.ps1 -Game bs1 -Package <map> -Mesh <name> [-Check]   # a BS1 rig + Havok clips -> .glb for Blender
.\tools\uscript-export.ps1 -Game bs1         # the local UnrealScript corpus (tools\uscript\bs1\)
.\tools\host-test.ps1                        # pure-logic suites in tools\tests\, no game
.\tools\lint.ps1                             # static checks before a commit
```

**The tools are catalogued in `docs/TOOLS.md`.** The scripts are ours and committed; their
OUTPUT (decompiles, databases, extracted meshes, UI movies, script corpora) is game-derived
and never is. Paid and third-party programs are referenced by path through the local tool
file, never copied into the tree.

**THE EXE PATHS BELOW ARE ONE MACHINE'S LAYOUT, NOT THE TRUTH.** Since 65f02fa the
scripts resolve each game per-machine from the Steam library folders, so `-Game bs1`
finds it wherever it is. Do not hardcode these, and do not trust them when a script
disagrees - on the machine this was last verified on, BS1 lives under
`C:\Program Files (x86)\Steam\`, not `K:`. The **appids** and the **data dirs** are
the parts that are actually fixed.

- BioShock 1: `<steam library>\steamapps\common\BioShock Remastered\Build\Final\BioshockHD.exe`
  (32-bit, D3D11, no DRM; Steam appid 409710). Launch through Steam; add `-allowconsole` to
  launch options for the Tab console. Data dir: `%LOCALAPPDATA%\BioshockVR\`.
- BioShock 2: `D:\SteamLibrary\steamapps\common\BioShock 2 Remastered\Build\Final\Bioshock2HD.exe`
  (appid 409720). Data dir: `%LOCALAPPDATA%\BioshockVR\bs2\` - the games never share files.
- BioShock Infinite:
  `D:\SteamLibrary\steamapps\common\BioShock Infinite\Binaries\Win32\BioShockInfinite.exe`
  (appid 8870; note UE3's `Binaries\Win32\`, not `Build\Final\`). Data dir:
  `%LOCALAPPDATA%\BioshockVR\bsi\`. **See the BS2-conflict rule in Hard rules before testing.**
- Full test procedures (incl. Quest 3 / Virtual Desktop setup): `docs/bioshock1/TESTING.md`;
  BS2 deltas in `docs/bioshock2/TESTING.md`, Infinite deltas in
  `docs/bioshockinfinite/TESTING.md`. The harness scripts
  (`game-cmd`/`game-shot`/`game-click`) take `-Game bs2|bsi`; `boot.ps1` is BS1-only.
- Clean clone needs `git clone --recursive` (submodules in `third_party/`).

## Repo map

- `src/proxy/` - thin xinput1_3 forwarding shim that loads the real mod DLL
- `src/core/` - game-agnostic VR core (framework, hooks, gfx, vr, stereo, input, ui, util)
- `src/game/` - `igame_adapter.h` + `adapter_registry.cpp` (host-exe dispatch) + per-game
  adapters (`bioshock1r/`, `bioshock2r/`, `bioshockinf/` from I1) + `shared/` (engine math,
  no addresses)
- `third_party/` - pinned submodules: minhook, imgui, OpenXR-SDK
- `tools/` - build/install/uninstall/log scripts, `lib/` shared helpers, `ida/` IDAPython
  scripts, `blender/` Blender scripts, `tests/` host test suites, `uscript-export/` the UELib
  batch decompiler's source, `uscript/` decompile workspace (gitignored)
- `docs/` - the project's brain; see index below

## Docs index

| File | Purpose |
|---|---|
| `CONTRIBUTING.md` | Upstream's branch, commit and PR rules - NOT this fork's (see "Branches") |
| `docs/ORG-PRACTICES.md` | Upstream `VR-Stereo-Hub` org settings - reference only |
| `docs/STATUS.md` | **Session handoff**: current state, next steps, blockers, session log |
| `docs/KNOWN-ISSUES.md` | **Known issues + review findings** per game: what is open, what was fixed and in which session, cleanup deferred to the healing session |
| `docs/ROADMAP.md` | BS1/BS2 milestones M0–M10 with acceptance criteria and checkboxes |
| `docs/ARCHITECTURE.md` | Module design, core/adapter contract, stereo strategy, decision log |
| `docs/RESEARCH.md` | All research findings with sources (engine, prior art, VR runtimes, legal) |
| `docs/PORT-CANDIDATES.md` | **BS1 behaviours BS2/Infinite have never been tested with**, and the exact one-line opt-in for each. Add a row in the same commit as any core default only one game opts into |
| `docs/CONTROLS.md` | **Controller config**: `BioshockVR.ini` reference, which keys are live vs planned, hardware notes that decide the d-pad modifier |
| `docs/VERIFICATION.md` | **Verification catalog**: intent -> tool -> command -> how to read the result. The simulated OpenXR runtime, the command seam, screenshots, img-diff, frame dumps, record/replay - and what still needs a human in the headset |
| `docs/RELEASING.md` | **Releases**: the GitHub Actions build, release-please and the nightly builds, and what each needs in the repo settings |
| `docs/TOOLS.md` | **The tool catalog, by question**: the local tool file, static RE, game content, host tests, running-process diagnostics, debug programs. Check it before deriving anything |
| `docs/IDA_WORKFLOW.md` | **Headless IDA**: staging each game's exe, the md5 provenance check, the one-question script shape (RVAs, per-game anchors), where IDA sits in the order of work, traps |
| `docs/MODEL_WORKFLOW.md` | **UModel + headless Blender, our BS1 rig/Havok converter, FFDec, the UnrealScript corpus**: what extracts per game, commands, workspace, traps |
| `docs/MODDING_SDKS.md` | **The Unofficial BioShock SDK and CodeRed** (third-party, cloned to the gitignored `external\`): compiling new classes toward Remastered, CodeRed for Infinite, the open questions |
| `docs/bioshock1/WEAPON_WHEEL.md` | The weapon and plasmid wheels as a hand dial (the Dishonored VR design, ported): behaviours, stages, the open-state seam, order of work |
| `docs/bioshock1/GUN_PLASMID.md` | BS1 gun and plasmid at once (branch `feat/bs1-gun-plasmid`): what it does, how, what is open |
| `docs/bioshock1/HAVOK_AND_PACKAGES.md` | BS1's package, skeletal-mesh and Havok packfile formats, and how each was derived |
| `docs/bioshock1/ENGINE_NOTES.md` | BS1 reverse-engineering knowledge base: signatures, offsets, class layouts, hook points; also holds the full derivation recipes |
| `docs/bioshock1/TESTING.md` | How to install, launch, verify each milestone; VR setup; crash triage |
| `docs/bioshock2/ENGINE_NOTES.md` | BS2 knowledge base: verified RVAs, the ProcessEvent CalcView seam, BS1 deltas |
| `docs/bioshock2/TESTING.md` | BS2 install/launch/harness deltas + M3 checklists |
| `docs/bioshockinfinite/ROADMAP.md` | **Infinite milestones I0–I11** (separate ladder from M0–M10) |
| `docs/bioshockinfinite/ENGINE_NOTES.md` | Infinite (UE3) knowledge base: PE identity, injection vector, UE3 reflection evidence, the cheat/Exec surfaces, carried-over rules |
| `docs/bioshockinfinite/TESTING.md` | Infinite install/launch/harness deltas + the BS2-conflict rule |
