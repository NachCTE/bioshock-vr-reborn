# 2026-07-31 - a pre-existing `command.txt` is skipped at startup, not executed

**2026-07-31 - session 35 - a pre-existing `command.txt` is skipped at startup, not executed.**
The poller's first poll adopts the file's write time and logs what it ignored. A command file
left over from a previous run is stale by definition, and applying it at boot is a trap the
testing notes record as having bitten BS1 three times, once producing a false result that was
then chased as a real one. The subtlety, found by running it: prime on the FIRST POLL, not on the
first sighting of a file - a game that starts with no `command.txt` (the documented hygiene) would
otherwise swallow the first real command, which is exactly what the first build did.
