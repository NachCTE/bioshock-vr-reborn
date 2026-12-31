# 2026-12-30 - our own pause menu is an option, off by default

Issue #80, stage 2 of our own VR menu.
Whether BS1 needs a second pause menu is an open question, so it is a setting (F10 > HUD & Menus > VR pause menu) that is off by default.
Off, the Menu button and the game's Flash pause menu are untouched.

## What it is

On, the Menu button in normal play opens a page on the F10 panel: Resume, Save game, Load game, Game options and map, VR settings, Quit to main menu.
The panel, the pointer and the pause (`menu_pause`) are the F10 menu's; nothing in `src/core/` changed.
The page takes Menu only while the player has control: no game menu, wheel or scripted scene up, and not at the main menu.
Everywhere else Menu reaches the game as before, so bathysphere rides and scenes keep the game's pause menu.

Every action closes the page first and runs on the game thread once the pause is given back.

- Save is `savegame`, which writes a new file each time, so it asks no question. It greys out while the game's `SaveGameOptionDisabled` is set.
- Load lists the `.bsb` files in `Documents\BioshockHD\BioShock\SaveGames` and runs `LOADGAME` after a confirmation.
- Quit is `open entry` after a confirmation.
- Game options and map hands a Menu press on to the game, which opens its own pause menu.

## Not done

- The keyboard's Escape still opens the game's menu.
- The stick does not move a highlight; the page is worked with the pointer, and B or Menu closes it.
- No level names or pictures in the load list; a save is named by when it was written.
- Quit to Windows stays in the game's menu.
