# 2026-08-23 - a diagnostic switch must announce what it takes with it

The master switch was added to A/B the blur and it worked. It also silently
disabled the arm hide and the hands gate, which share the module - so the next
report ("arms still don't hide") came from a run with the module off, on a build
that did not contain the arm fix at all. Two questions confounded by one switch.

It now says so in the panel, in colour, and logs once when a scene starts while
it is off. **A switch that changes more than its label implies costs exactly the
session it was built to save.**
