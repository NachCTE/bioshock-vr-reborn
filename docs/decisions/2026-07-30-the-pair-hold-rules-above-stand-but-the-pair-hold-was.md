# 2026-07-30 - the pair-hold rules above stand, but the pair-hold was NOT the alt-tab cause - and shipping it as one is the lesson

**2026-07-30 (session 28): the pair-hold rules above stand, but the pair-hold was NOT
the alt-tab cause - and shipping it as one is the lesson.** The entry above reasoned from
code structure to a plausible mechanism and fixed it. The instrument shipped alongside it
then measured the real thing: `SUBMISSION IDLE (reason=pace guard: session not FOCUSED |
state=VISIBLE everFocused=1 pairOpen=0 ...)` repeating with no FOCUSED line until the VR
toggle. `pairOpen=0` on every line - the hold was never set. The structural fixes remain
correct and worth having; the attribution was wrong, and it was wrong for the same reason
the FOV hypothesis was wrong two commits earlier: a mechanism that explains the symptom is
not evidence that it caused it. Rule: when a fix is derived from reading code rather than
from a measurement, say so in the commit and ship the instrument that can refute it in the
same build. That is what made the third attempt at this bug class the one that worked.
