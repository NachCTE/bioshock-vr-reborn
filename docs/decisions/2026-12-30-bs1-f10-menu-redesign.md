# 2026-12-30 - BS1's F10 panel gets a wide, sidebar layout

Status: accepted by the owner on 2026-12-30.

## Intent

The F10 panel is confusing and its options are grouped oddly.
The goal is a larger 16:9 panel with clear groups and a modern look, still curved, still standing in the world where it opened, and movable.
No setting is lost, renamed on disk or changed in value.

## Non-goals

- BioShock 2 and Infinite keep their panels. BS2 has its own `menu_view`, so only shared core code needs care.
- The game's own menus stay as they are (issue #137).
- The launcher keeps its look.
- No new UI library and no new font files.
- The panel text stays in English.

## Approaches

1. Rewrite the view over the existing settings model, on a wide canvas. Chosen: it gives the new layout and keeps every key and value.
2. Only regroup the tabs. Smaller, but it still looks the same and stays small.
3. A new UI library. A dependency and a rewrite of every binding, for no clear gain.

Style: of three mockups, the owner picked the neutral modern layout (sidebar, rounded cards, sans-serif) with the Rapture colours (deep teal, brass, ivory).

## Layout

- Header: title, Recenter, Height, level (Basic/Advanced/Debug), Close. The free space of the header is the drag handle.
- Left sidebar: the categories.
- Content: two columns of cards, scrolling on its own. One column when the text size leaves no room for two.
- Footer: Text size and the status note.
- Toggles are drawn as switches. Sliders keep their value text and get `-` and `+` buttons.
- A two or three way choice is a segmented control, a longer one a combo.
- Disabled rows keep their reason under them.

## Categories

The first open lands on Controls and later opens return to the last category, as today.

| Category | Cards (in order) |
|---|---|
| Controls | Your controllers, Turning, Controller shortcuts, Buttons, Motion wrench, Grab and hand-over, Eye tracking |
| Comfort | Viewpoint (with Height and Recenter mode), Movement, Camera motion, World scale, Cutscenes and special cameras |
| Hands | Hand and weapon size, Move the hand, Arms (with shoulders, arm length and elbows), Hands in the world, Research camera, Stored values |
| Weapons & Plasmids | Weapon and plasmid dial, Reload (animation and manual), Two-handed grip, Recoil and haptics, Dual plasmids, Gun + plasmid, Plasmid effect |
| Aim | Aim style, Aim color (laser colours included), Reticle, Aim laser, Reticle visibility, Aim origin and alignment |
| HUD & Menus | HUD placement, HUD pieces, HUD on the hands, Adjust a piece, Menus, Flat screen |
| Graphics | Rendering method, Resolution, DLSS, Field of view, Temporal diagnostics |
| System | Settings backup, Startup, Main menu, Cheats |
| Debug (Debug level only) | Runtime switches and status, Storage, implementation and diagnostic sections, captures |

- The Hand selector shows only when the page has a row it changes, and sits above the first such card.
- A card with no visible row at the current level is not drawn.
- Cards are open, except a long one (more than about eight rows, such as HUD pieces or Research camera), which starts closed with a "Show all" button and expands in place.
- There are no sub-views and no back button.
- "Animation snapshots" stays in Debug, and the legacy hand sections go under Hands (they never show with the current hand mode).
- The backup buttons move from every page to System.

## Panel in the headset

- BS1 asks the core for a 1600x900 canvas in place of the headset's eye size.
- The panel spans 55 degrees across at the HUD's depth, as a cylinder centred on the head, with the flat quad as the fallback.
- Holding the trigger on the header moves the panel: the ray's yaw turns it around the player and its height follows the ray.
- The pose is still latched at each open, in front of the player, plus the offset left by the last drag (kept for the session, not saved).
At a later open that offset is limited to 40 degrees of turn and 30 of height, so the panel cannot open out of view.
The panel is worked like the game's menus: the game's hands (or the controllers) are drawn over it and a beam from the gun's hand points, in place of the arrow. 
SteamVR draws a quad over every projection layer, so there the panel is flat and drawn into the eye images, under the hands.
The in-image aim laser is hidden while the panel is open.
- The panel is opaque, so it can cover the hands, the gun or the HUD while they are being tuned; the player drags it aside once.
- Body text is about 1 degree tall and rows at least 2 degrees, at Text size 100%.
- The desktop mirror shows the canvas letterboxed, and the real mouse maps into the same rectangle.
- All of this is opt-in from the BS1 adapter. BS2 also uses the separate layer and must not change.

## Code

- `menu_model.cpp`: new `Tab` values and new `tab`/`section` on the rows. The `Setting` enum, the keys, ranges and conditions do not change.
- `menu_view.cpp`: rewritten around an explicit card order per category.
- `menu_theme`: gains a flat skin that the panel turns on. The launcher also compiles this file and must look as before.
- `menu_backend.cpp`: the page hooks (`page_shown`, `diagnostics`) follow the new categories.
- `overlay.cpp`, `openxr_runtime.cpp`: the additive canvas size, panel width and move calls.
- `src/tools/f10_preview`: follows the new names and layout.

## Verification

- A host check that every key in the catalogue is unchanged and that every row visible before is on some page at each level.
- `overlay-geometry` host suite for the move and the mirror rectangle.
- `bvr_f10_preview` captures of every page at each level and at Text size 80% and 150%.
- Simulator: open, point, click, drag the header, scroll, close, with the cylinder and with `-NoCylinder`.
- The headset for text size, comfort and the drag.

## Separate from this change

Found while reading the panel, each in its own commit or issue, and none verified in the game yet:

- `release/preset-bs1/menu-settings.ini` ships `ViewLevel` as Debug.
- The same preset's `Laser` row may reset the saved aim style at each load.
- The HUD status, element rectangles and dial status panels are never drawn. This change leaves them hidden.
