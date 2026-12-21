# 2026-12-21 - the pause menu opens VR settings

Issue #79: the F10 panel needs a way in from inside the headset, without a keyboard.
While BS1's own pause menu is up, the mod draws a "VR settings" button just below the menu's picture.
The controller beam that already drives the menu points at it, and the trigger (or Touch A) opens the F10 panel.

## What it is

A core quad layer in the menu picture's own space and orientation, centred under it, 0.28 of the picture's width wide and 4:1 in shape.
`set_menu_button(true)` is called by the BS1 adapter on every camera frame the pause menu is up (player-opened, not the main menu's scene, F10 not open).
It expires 500 ms after the last call, so a stale flag cannot leave the button up.
The label is drawn once with GDI into a two-state atlas (normal, hovered with a brighter border) and copied to a swapchain image that stays the shown one.
No CPU copy is kept, and the swapchain is destroyed 2 s after the button was last shown.
The hit test intersects the menu pointer's hand ray with the quad in the quad's own frame, the same way the picture is tested.
BS1's pad filter turns a press edge on the hovered button into `overlay::set_visible(true)`, and eats the trigger and A until they are let go, so the menu never sees a click.
It takes one layer; one stays free for F10 and the cap of 16 is respected.

## Why a separate quad

The pause menu is a Flash movie the game draws.
Drawing into it would mean editing the movie or patching the game's draw, which carries the risk of the game-derived content rules and of breaking the menu.
A quad next to the picture needs neither, and it lives in the core as an additive call that BS2 and Infinite never make.

## Rejected

- Editing the pause movie to add a real button: game content edits, and a new asset to ship per language.
- A button on the HUD capture itself: the capture is the movie's pixels, so the menu's own mouse would have to learn a new target.
- A controller chord or a bumper binding alone: not discoverable from the menu.

## Known limits

Sub-pages of the pause menu (Load Game, options) report the same panel kind, so the button shows there too.
The beam's drawn length is the menu pointer's fixed miss length, so it may stop short of or pass the button by a little.
