# 2026-12-30 - BS1's F10 panel gets no second picture of the hands

Status: proposed, for the owner to accept or reject (issue 208).

No preview code is added.
The F10 panel already shows the hands and the equipped weapon: BS1 draws the game's own hands over the open panel (`2026-12-30-bs1-f10-menu-redesign.md`).
They are the real models at the real size and place, so a change on the Hands page shows on them.

## Why the first preview was taken out

The first preview (commit `493cdac7`, `2026-12-28-the-hands-preview-redraws-what-the-game-draws.md`) redrew the game's hand and weapon draws into a picture at the top of the Hands tab.
It was reverted the same morning (commit `fcc4807c`).
The recorded reason is that the picture was of little use beside the hands themselves.
Nothing about a crash or a cost is recorded.

That reason is about what the picture showed, not about how it was made.
It applies to any preview of the hands and the equipped weapon, and more so now that they are drawn over the panel.

## Seen

Simulator, Release build of `main` at `a28e70a1`, a late-game save, F10 opened with `vroverlay on`.
Both hands and the held gun were drawn in front of the panel, lit by the game, with their textures.
With no level loaded the controller models were drawn there instead.
Not checked in the headset for this record.

## Options

| Option | Shows | Cost | Verdict |
|---|---|---|---|
| Nothing new | Held hands and weapon, live, over the panel | none | proposed |
| Crop the held-gun capture (issue 208, option 1) | The same, flat, from the player's eye, as dark as the room | small | repeats what was reverted, and looks worse |
| Redraw the live draws again (the revert of the revert) | The same, from a side camera | about 700 lines, already written | what was reverted |
| Read the equipped weapon's mesh from the packages, rest pose | The same gun, without its hands | a skeletal mesh reader, textures and a renderer in the process | still beside the gun itself |
| Read any weapon's mesh from the packages | Weapons the player is not holding | the above, for every weapon | the only one that adds something, and nobody has asked for it |

## What the package reader would take

- The first-person guns are skeletal meshes in `Build\Final\BakedScripts\pc\ShockGame.U`, one file that every install has.
- `camera_model.cpp` reads a static mesh and one texture by name; it has no skeletal mesh reader and no way from a mesh's material to its texture.
- The skeletal mesh layout is measured and written in Python (`tools\bsmesh\skelmesh.py`, on top of `vpackage.py`), so the C++ port is known work.
- A rest-pose picture should need no Havok reader, because the stored vertices are in mesh space; nobody has tried drawing them that way in the mod.
- Ammunition and upgrade parts are separate static meshes, so a gun as the player knows it is more than one mesh.
- A preview of a gun that is not held cannot show the settings in effect the way the real hands do.

## What the owner decides

- Accept: issue 208 is met by the hands drawn over the panel, and it can be closed.
- Or say that a preview of weapons that are not held is wanted, and what it is for.
  That is a new, larger task: the package reader first, then an untextured rest pose of one gun as its first slice.
