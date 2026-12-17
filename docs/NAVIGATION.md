# Doc navigation: what to read, and how much of it

The knowledge base is ~2 MB of Markdown. Read the wrong way it
costs a whole context window before any work starts; read the right way a
session start is under 5,000 tokens. This file is the router.

**It is information, not instruction.** Nothing here tells anyone how to work -
it says what is in which file and how each one is organised, so the answer can
be found without opening the file that contains it.

---

## The one rule

**Grep an anchor, read a window. Never open a doc whole above ~400 lines.**

Sizes, measured 2026-12-16:

| File | Lines | Bytes |
|---|---:|---:|
| `bioshockinfinite/ENGINE_NOTES.md` | 4,419 | 291 K |
| `bioshock2/ENGINE_NOTES.md` | 2,758 | 178 K |
| `bioshock1/engine/*.md` (14 topic files) | 119 to 1,558 each | 9 K to 125 K each |
| `bioshockinfinite/TESTING.md` | 1,408 | 88 K |
| `VERIFICATION.md` | 689 | 46 K |
| `bioshock1/TESTING.md` | 615 | 39 K |
| `bioshock2/TESTING.md` | 539 | 32 K |
| `RESEARCH.md` | 357 | 26 K |
| `TROUBLESHOOTING.md` | 292 | 15 K |
| `ARCHITECTURE.md` | 235 | 15 K |
| `bioshock1/ENGINE_NOTES.md` (the index) | 216 | 14 K |
| `archive/STATUS.md` (frozen) | 17,119 | 1.1 M |

---

## Starting a session

```
gh issue list -R NachCTE/bioshock-vr-reborn -l backlog  # open work: https://github.com/users/NachCTE/projects/3
git log --oneline -10
```

That is the whole start. Recent sessions' summaries are in the merged PRs and the merge commits' bodies.
The old session log is frozen in `archive/STATUS.md`; `grep -n "session 3[0-9]" docs/archive/STATUS.md` finds a past session when a code comment cites one.

---

## Routing by intent

| What you need | Where | How to get it |
|---|---|---|
| Current state, next step | the [GitHub Project](https://github.com/users/NachCTE/projects/3), the only record of open work | `gh project item-list 3 --owner NachCTE -L 300 --format json` |
| Where a milestone stands | the Project's Steps view (Infinite: the Infinite view) | `ROADMAP.md` says how the board is organised |
| A milestone's full acceptance criteria | `archive/ROADMAP.md`, `archive/bioshockinfinite/ROADMAP.md` (frozen) | grep `^## M<n>` / `^## I<n>`, read that section |
| An offset, address, signature, class layout | BS1: `bioshock1/engine/`; BS2, Infinite: `<game>/ENGINE_NOTES.md` | grep the field or function name |
| Why a module is shaped the way it is | `ARCHITECTURE.md` | small enough to read whole |
| A past design decision and what settled it | `decisions/YYYY-MM-DD-<slug>.md` | `ls docs/decisions/`, or grep a keyword |
| How to verify something without a headset | `VERIFICATION.md` § 1 *decision table* | `sed -n '22,57p'` first - it routes onward |
| What still needs a human in a headset | `VERIFICATION.md` § 6 | `sed -n '567,$p'` |
| Install / launch / test a game | `<game>/TESTING.md` | grep the milestone or symptom |
| Whether a BS1 behaviour is safe to turn on for BS2/Infinite | `port-candidates/` | `ls`, then read the file; each carries the opt-in line |
| A user-reported bug | `TROUBLESHOOTING.md` | small enough to read whole |
| Prior art, legal, runtime research | `RESEARCH.md` | grep the topic |
| What shipped in a version | `releases/vX.Y.Z.md`; up to v0.8.3, `archive/RELEASE_NOTES.md` | read the file |
| Which tool answers a question (IDA, Blender, UModel, FFDec, host tests, profilers) | `TOOLS.md` | read whole - it is the catalog, ~150 lines |
| How to run headless IDA, and its traps | `IDA_WORKFLOW.md` | read whole before the first script |
| What a game's packages, UI movies and scripts give offline | `MODEL_WORKFLOW.md` § 2 | the per-game table first |
| BS1's hands vs Dishonored's, end to end, and the port plan (P1-P7) | `bioshock1/HANDS_DISHONORED.md` | ~280 lines; section 1 is the verdict, 5 the plan |
| BS1's arm IK (the Dishonored solver): what it does, how it was validated, the headset test | `bioshock1/ARM_IK.md` | ~170 lines, the test is at the top |
| BS1's package, skeletal-mesh and Havok formats (what `bsmesh-export` reads) | `bioshock1/HAVOK_AND_PACKAGES.md` | ~150 lines, read the section you need |
| BS1 DLSS/DLAA and the alternate frame warp: design, offline numbers, headset questions | `bioshock1/TEMPORAL.md` | ~120 lines, read whole |
| BS1's held-gun mechanics (manual reload, two-handed grip, pump, hand-over): every piece of state and latch, every game override, the open bugs, and the redesign | `bioshock1/HELD_GUN_AUDIT.md` | ~590 lines; 1.6 is the bug list, Part 2 the design |
| What every combination does: gun x hold x rounds x type x hand x magazine/shell x stage x input, per gun, with what is done and what step 3-6 changes | `bioshock1/HELD_GUN_MATRIX.md` | ~200 lines; section 1 is the six rules, 8 the gaps |
| The plan for the three guns still reloading the game's way (launcher, crossbow, chem thrower) and the crossbow reticle, chem spray and launcher-splitting faults: what each reload physically is, the causes, the steps | `bioshock1/MANUAL_RELOAD_PLAN.md` | ~130 lines; section 1 the clip facts, 2 the faults, 4 the steps |
| The Unofficial BioShock SDK, compiling new classes, CodeRed for Infinite | `MODDING_SDKS.md` | ~190 lines; the open-questions table is last |

---

## Per-file: how each one is organised

### `bioshock1/ENGINE_NOTES.md` and `bioshock1/engine/` - the BS1 knowledge base
`ENGINE_NOTES.md` is the build reference and the index: every section title, grouped by topic file.
The 14 topic files under `engine/` hold the sections, in the order they were written within each topic.
Grep the identifier across the folder: `grep -rn "kSkelInstBones" docs/bioshock1/engine/`.

### `bioshock2/ENGINE_NOTES.md`, `bioshockinfinite/ENGINE_NOTES.md`
One file each, topic sections first and then chronological sessions, so a topic added later is not findable by browsing headings.
Grep the identifier.

Every entry carries its derivation. **Never copy a number between games** -
same engine tree, different link.

### `ARCHITECTURE.md`
Seven sections: Overview · The core/adapter contract · Per-frame orchestration ·
Stereo strategy · Input · VR runtime · Decision log (a pointer to `decisions/`).

### `ROADMAP.md`
How the Project board is organised (label, fields, sub-issues, blocked-by, views) and the names of milestones M0-M10.
Infinite's milestone names are in `bioshockinfinite/ROADMAP.md` (I0-I11); where any milestone stands is on the board.

### `VERIFICATION.md`
Section 1 is a decision table mapping intent → tool → command. Read that first;
it tells you which of the remaining sections you need. Sections 2-5 are the
simulated runtime, the agent workflow, numeric thresholds and failure modes.
Section 6 is what only a headset can answer.

### `<game>/TESTING.md`
Install, launch, per-milestone checklists, crash triage. BS1 is the full
version; BS2 and Infinite are deltas against it.

---

## Where things get written

| New knowledge | Goes to |
|---|---|
| A measured offset, address or layout | BS1: the section it belongs to in `bioshock1/engine/<topic>.md`; BS2, Infinite: `<game>/ENGINE_NOTES.md`; with its derivation |
| A design decision someone might reverse | a new `decisions/YYYY-MM-DD-<slug>.md` |
| A core default only one game opts into | a new `port-candidates/<slug>.md` |
| A falsified approach | Next to the claim it kills, with the measurement that killed it |
| Session outcome | the PR description, or the merge commit's body |
| Open work, a next step | a new `backlog` issue on the Project, with Game, Area, Kind and Step set |
| A task finished | `Closes #N` in the PR that finishes it |

A falsified approach is worth as much as a fix and is the thing most often lost.
Write down what killed it, not just that it died.

New prose is one sentence per line, so a rewrapped paragraph does not touch its neighbours.
