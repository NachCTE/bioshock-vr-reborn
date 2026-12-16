# Decisions

One file per non-obvious design decision, named `YYYY-MM-DD-<slug>.md` after the day it was made.
The date in the name, not a sequence number, keeps two PRs from picking the same name.
`ls docs/decisions/` lists them by date.

These were the decision log at the bottom of `docs/ARCHITECTURE.md` until 2026-12-16.
A code comment that cites "the ARCHITECTURE decision log" with a date means the file here with that date.

## Adding one

Add a new file in the same commit as the code the decision shapes.
Start it with `# YYYY-MM-DD - <the decision in one line>`, then say what was decided, why, and what was rejected.
Write one sentence per line.
A later decision that reverses an earlier one is a new file that names the old one; the old file stays as it was.
