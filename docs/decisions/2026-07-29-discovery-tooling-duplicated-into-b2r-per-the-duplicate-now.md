# 2026-07-29 - discovery tooling DUPLICATED into b2r per the duplicate-now policy - value-scan command routes verbatim, the vtable heap scanner with one deliberate divergence

**2026-07-29 (session 25, M10): discovery tooling DUPLICATED into b2r per the
duplicate-now policy - value-scan command routes verbatim, the vtable heap scanner
with one deliberate divergence.** The memscan-family/dumpframe routes are ~70 lines of
address-free forwarding copied into b2r's dispatcher; moving the dispatcher to a
shared home was re-rejected because it would edit released bioshock1r/camera.cpp and
add a shared TU for no behavioral gain (stays on the seam-leak list). The b2r copy of
`scan_for_vtable_object` is BS1's shape plus a NEW `vtscan <hexRva>` probe command
(one-shot candidate-vtable verifier, logs every live match), and the b2r settings
locator bakes in 3-miss DORMANCY from day one - BS1's settings scanner predates the
session-22 dormancy lesson and only rate-limits. Re-arm signal: view-state changes.
