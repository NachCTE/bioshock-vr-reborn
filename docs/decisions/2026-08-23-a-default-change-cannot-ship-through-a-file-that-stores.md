# 2026-08-23 - a default change cannot ship through a file that stores the old default

`CineDrive::Off` failed to become the BS1 default twice, the same way in different
clothes. First it was set in the adapter's `init()`, which runs BEFORE
`load_vr_preset_values()` - the preset simply overwrote it. Then it was applied
after the load but only when the preset had no `cineDrive` line, which does
nothing when the preset HAS one, and every preset saved before 2026-08-23 carries
`cineDrive=1` from the old default.

**A stored value that happens to equal the old default is indistinguishable from
a deliberate choice**, so no has-the-key logic can fix this. It needs a schema
version, which is the ordinary answer: `presetVersion` is written on every save,
and a preset older than the version that introduced a default has that key
discarded. Anything chosen after this ships is saved at the current version and
wins normally.

Worth applying to any future default change that touches a preset-backed value -
there are ~50 of them, and this is the first time one has moved.
