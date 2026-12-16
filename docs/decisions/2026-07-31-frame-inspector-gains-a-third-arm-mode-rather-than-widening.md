# 2026-07-31 - `frame_inspector` gains a third arm mode rather than widening mode 2

**2026-07-31 (session 36) · `frame_inspector` gains a third arm mode rather than widening mode 2.**
Mode 2 reads back the bound VS b0 once per distinct *buffer object*, which is correct for a
Map/WRITE_DISCARD engine that renames its constant buffer on every upload. UE3 titles need not
behave that way - BioShock Infinite reuses a handful of objects and rewrites them with
`UpdateSubresource` - so mode 2 both under-samples and misattributes there. Mode 3 (`dumpframe
cb`) captures the payload from the `UpdateSubresource` call parameter instead: no staging buffer,
no `Map` stall, no readback race, every stage and slot, at the buffer's real size. Kept strictly
additive (new mode word, appended dump sections, event-line tail after `stk=`) because BS2 is
developed in these files in parallel; the additivity is *tested* by running the previous decoder
against a mode-3 dump, not asserted.
