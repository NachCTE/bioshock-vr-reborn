# F10 panel on a 16:9 canvas, dragged by its header (2026-12-30)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in lines:** `bvr::overlay::set_panel_layout(1600, 900, 55.0f)` in `init()`, and `bvr::overlay::drag_panel(held)` every frame from the panel while its drag handle is held.

**Core default:** the canvas is the headset's eye size, the panel is as wide as the view, and it stands where it opened.

**Why it might not transfer:** both need the separate layer (BS2 has it, `native-f10-quad.md`), and the canvas only suits a panel laid out for 16:9. BS2's own panel is laid out for the eye's shape, so it needs a new view first. The text size, comfort and drag are headset questions that BS1 has not answered yet either.
