# Modifier + menu = context help

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `bvr::input::set_menu_modifier_context_help(true)`

**Core default:** tap = START, long press = BACK, modifier ignored

**Why it might not transfer:** `BACK = ShowContextHelp` comes from BS1's flat-verified pad audit. Infinite's audited retail map does not bind BACK the same way, so this one is likelier to be wrong there than right. The long-press route to BACK still works with this off, so nothing is unreachable meanwhile.
