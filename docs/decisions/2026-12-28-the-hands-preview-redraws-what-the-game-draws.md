# 2026-12-28 - the hands preview redraws what the game draws

The F10 Hands tab shows the two hands and what they hold (issue 208).
Nothing from the game can be shipped, so the picture has to come from the player's own running game.

While the tab is open, each of the game's draws of the first-person hands and weapon is drawn once more into a texture of the mod's own (`held_preview.cpp`).
The vertices, the indices and the colour texture are the ones the game has bound; the shaders, the light and the camera are ours.
The camera stands by the hand's grip frame, so the picture keeps still while the hands move, and the size and offset settings below it show in it at once.
Each hand has its own half of the picture.
With the tab closed nothing is drawn and the textures are freed.

It shows only what the player holds now, in the pose it is held in.
A gun that is not equipped has no picture.

Rejected:
- Cropping the held gun out of the eye image: it moves with the hands, it is seen from the player's eye, which is mostly the back of the gun, and it is as dark as the room.
- Reading the skeletal meshes from the player's packages: it could show every weapon, but it needs the package, mesh and texture formats read inside the game's process, and it would show a rest pose instead of what the settings do.
