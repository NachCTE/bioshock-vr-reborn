# Port candidates: BioShock 1 behaviours not yet tested on BS2 / Infinite

**What this folder is for.** The repo's standing rule is that a BS1 change either
stays in `src/game/bioshock1r/`, or - if it genuinely has to live in
`src/core/` - **defaults to the pre-existing behaviour, with the game that wants
the new behaviour opting in from its own adapter**. That rule is good, and it has
a cost: every such change leaves a switch nobody will ever find again, buried in
one adapter's `init()` and one commit message.

This folder is the index of those switches. **One file per BS1-proven behaviour that BS2
or Infinite could plausibly want but has never been tested with.** Each file says
the exact line that turns it on, so adopting one after a headset session is a
one-line change rather than an archaeology session.

**Nothing here is a bug list.** These are all deliberate, working defaults. A file
graduates out of this folder when the behaviour has been in a headset for that game
and either shipped or been rejected - record which, and why, in that game's
`ENGINE_NOTES.md`.

**Adding a file is part of making the change**, not a follow-up chore. If a commit
adds a core default that only one game opts into, it adds the file too.
Name it `<slug>.md` after the behaviour, start it with `# <behaviour> (<date>)` and the `Kind:` line, and copy the fields of a file of the same kind.

---

## How to adopt one

1. Read the "Why it might not transfer" field first. Several of these are BS1
   compensations for BS1-specific defects, and the hard rules are explicit that
   BS2 and Infinite are not bound by BS1's methods - **test whether the defect
   even exists there before porting the fix.**
2. Add the opt-in line to that game's adapter `init()`.
3. Test in a headset. The simulator can prove a value took; it cannot answer
   comfort, scale or judder.
4. Delete the file and record the verdict in the game's `ENGINE_NOTES.md`.

---

## Core switches BS1 opts into (BS2 / Infinite keep the old default)

**BS2 opts into these since 2026-12-15:** the native F10 quad, the F10 panel driven by the controller, the HUD panel in
the UI's shape, the fourth flick direction, modifier + menu as context help, the both-sticks tap, the start-up logo skip,
the flick threshold 0.5 and the scene leader latch; since 2026-12-17 also the anchored cinema screens. What each does there is in `docs/bioshock2/ENGINE_NOTES.md`,
"BS1 behaviours on BS2". The files stay for Infinite.

One file per entry in this folder, with the line `Kind: a core switch BS1 opts into`; `grep -l "^Kind: a core switch" docs/port-candidates/*.md` lists them.

## Core behaviours that are global today (already affect all three games)

These went into core WITHOUT a per-game gate, so BS2 and Infinite are already
running them. Listed because "already shipped, never tested there" is a risk of
its own, not because anything needs turning on.

One file per entry in this folder, with the line `Kind: a core behaviour that is global today`; `grep -l "^Kind: a core behaviour" docs/port-candidates/*.md` lists them.

## BS1-only work that BS2 / Infinite would have to reimplement

Not switches - code that lives in the BS1 adapter only. A problem that several games share gets an abstraction
in core with an implementation per adapter (`CLAUDE.md`). Listed so the work is findable.

One file per entry in this folder, with the line `Kind: BS1-only work that BS2 and Infinite would have to reimplement`; `grep -l "^Kind: BS1-only work" docs/port-candidates/*.md` lists them.

---

## Log

Frozen on 2026-12-16, when the table became one file per entry; a change to an entry is recorded in its own commit.

- **2026-08-22** - file created. Seeded from s63's core changes and from the
  adapter opt-ins that predate it. The `JumpOnR3` / Infinite `XToggleZoom`
  interaction was found while writing it, and fixed rather than recorded.
- **2026-08-23 (s64)** - `StickPrecomp` moved from the "already global" table to the opt-in table. The old row said *default on*, which was wrong: it defaults **off** in core and only BioShock 1 turns it on, with the rest of the BRVR control defaults. Nothing changed in the code to make that true - the row was simply describing a global that never existed.
- **2026-08-23 (s64)** - the pre-compensation itself MOVED, from `openxr_input.cpp` (the XR stick read) to `xinput_bridge.cpp` (immediately after the head-relative rotation, and only when a rotation happened). It had been compensating the un-rotated direction, so the game bent the rotated one anyway. Behaviour for anyone with the switch off - BS2 and Infinite - is bit-identical, which is what makes the core edit admissible. See `docs/ARCHITECTURE.md`.


### 2026-10-12: default-off desktop presentation policy
