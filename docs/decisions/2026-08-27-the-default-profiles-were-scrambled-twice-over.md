# 2026-08-27 (session 68) - the default profiles were scrambled twice over

`seed_default_profiles()` wrote bare aggregate initialisers in the order given by
the comment above it - trim, pos, animOn, view, grip, model - while `WeaponProfile`
declares grip BEFORE view and `animOn` AFTER both. Every field past `posUp` was
silently assigned to the wrong member. The Wrench ended up with `animOn = -16.70`:
nonzero, so its animation gate read as ON, which is the one thing it must not be.

Underneath it, a stale duplicate block re-assigned all eight weapons with FIVE
values each. Aggregate init zero-fills the remainder, so grip, view, `animOn` and
the model trims all went to zero and the second block won. **A fresh install had
no recoil on any weapon and no placement on any of them.**

Neither bug could be seen by anyone whose `weapons.ini` already overrode every
field by name - which is every machine this has ever been tested on. The tester's
own tuning file was hiding the shipping defaults.

Now designated initialisers, which cannot drift out of order again. **When a
struct's field order is load-bearing for a literal, name the fields** - the
compiler is the only reader that will reliably notice.
