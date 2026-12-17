# 2026-07-31 - A verified write is not an honoured one; acceptance is the observable effect

**2026-07-31 Â· session 32 Â· A verified write is not an honoured one; acceptance is the
observable effect.** The BS1-shaped BS2 resolution port wrote its keys, re-read them, and logged
"verified" while the engine rendered a different resolution entirely. Read-back proves the FILE
took the value and nothing more. This is the same failure class as `-> HANDLED` from the Exec
seam (session 30) and it now has two instances, so treat it as a standing rule: for any write
that leaves our address space, the acceptance criterion must be a measured downstream EFFECT (the
backbuffer at first Present, the ammo counter, the visible behaviour), never the write's own
confirmation.
