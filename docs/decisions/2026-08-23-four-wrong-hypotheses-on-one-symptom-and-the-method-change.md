# 2026-08-23 (session 64) - four wrong hypotheses on one symptom, and the method change

A report of "things 10-15 feet away go fuzzy while walking, sharp once you stop"
drew four consecutive explanations from me, each a plausible mechanism, each
wrong, each costing a headset run:

1. a per-eye yaw disagreement from the comfort adjustment landing after
   `apply_eye_offset` and the second-pass stash;
2. ~470 `VirtualQuery` calls a second on the game thread from `is_memory_valid`
   in the per-frame read path;
3. and two earlier ones in the same shape.

**Both fixes were real and both are kept** - the adjustment genuinely did belong
before the eye offset, and a syscall per read genuinely did violate this tree's
"no per-frame memory scan" rule. Neither was the cause. That is the tell: they
were defects found by *reading code and asking what could produce this feeling*,
which is a search that always returns something and rarely returns the answer.

**The disproof that mattered was a switch, not an argument.** A master enable on
the whole scripted module, unticked in a headset, left the blur untouched - which
cleared the entire module in one run after four rounds of theory had not. Any
module that can plausibly be blamed for a perceptual symptom should have one.

**The method change: bisect revisions, do not reason about mechanisms.**
`tools/build-bisect.ps1` builds any set of revisions into `build/bisect/<label>/`
via git worktrees, so the working tree is never checked out and swapping revision
is copying one DLL. Three builds - `main` (v0.8.2), the s63 tip, and HEAD -
localise a regression to a SESSION in three runs, and the F10 toggles
(`vrcam headbob off`, `vrstereo off`) split it further inside the guilty one for
free.

The general rule, written for whoever hits the next perceptual bug: **a symptom
described in feelings is not debuggable by reading code.** Get it bracketed to a
revision range first, by measurement, and only then read.
