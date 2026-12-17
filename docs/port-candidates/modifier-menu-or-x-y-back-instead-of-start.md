# MODIFIER + menu (or X+Y) = BACK instead of START

Kind: a core behaviour that is global today; BS2 and Infinite already run it.

**Where:** `openxr_input.cpp`, the menu lane

**Risk to BS2 / Infinite:** All three games. BACK is `ShowContextHelp` on BS1; **check what BS2 and Infinite bind BACK to before assuming this is safe there** - on a game where BACK is "leave the level" this would be destructive. The unmodified menu button still pauses, and the long-press fallback is unchanged.
