"""Fit the owner's Quest controller art into the BS1 controls screen (assets/ui/icons/quest-controllers.png).

The game's controls screen (ControlsContainer.swf) draws a photo of an Xbox pad from one 1024 x 1024 bitmap, of which
the top-left 768 x 768 is on screen, with fixed label lines pointing into it. The mod replaces that bitmap with this
art plus a button icon at the end of each line (button_icons.cpp, kControlsAnchors). This keys the art's flat dark
background out (icon-atlas.py's keyer), scales it to SCALE and places it with its bottom at the canvas' bottom, so
the space above the controllers stays free for the trigger and grip icons.

    py tools/controls-art.py <art.png> assets/ui/icons/quest-controllers.png [--preview <frame.png> <atlas.png> out.png]

--preview pastes the result and the icons (the default face mapping) into a rendered frame of the screen (FFDec,
tools/flash-export.ps1) where the game draws its bitmap: bitmap pixel + (576, 156) in the 16:9 layout.
"""
import argparse
import importlib.util
import pathlib

import numpy as np
from PIL import Image

SIZE, SCALE, BOTTOM = 768, 0.82, 760

# Keep in step with button_icons.cpp kControlsAnchors: icon centre (bitmap pixels) and atlas cell.
ANCHORS = [(166, 172, 4), (135, 253, 6), (596, 172, 5), (627, 253, 7), (338, 405, 12), (267, 521, 11),
           (601, 339, 3), (653, 387, 1), (584, 446, 0), (543, 389, 2)]
ICON = 56


def keyer():
    spec = importlib.util.spec_from_file_location("icon_atlas", pathlib.Path(__file__).with_name("icon-atlas.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.key_row


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("art")
    ap.add_argument("out")
    ap.add_argument("--preview", nargs=3, metavar=("FRAME", "ATLAS", "OUT"))
    args = ap.parse_args()
    rgba = keyer()(np.asarray(Image.open(args.art).convert("RGB")).astype(float))
    ys, xs = np.where(rgba[..., 3] > 0)
    rgba = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    pm = np.dstack([rgba[..., :3] * rgba[..., 3:] / 255, rgba[..., 3]]).round().astype(np.uint8)
    h, w = pm.shape[:2]
    w2, h2 = round(w * SCALE), round(h * SCALE)
    small = np.asarray(Image.fromarray(pm, "RGBA").resize((w2, h2), Image.LANCZOS)).astype(float)
    a = small[..., 3:]
    small[..., :3] = np.where(a > 0, small[..., :3] * 255 / np.maximum(a, 1), 0)
    art = Image.new("RGBA", (SIZE, SIZE))
    art.paste(Image.fromarray(np.clip(small, 0, 255).round().astype(np.uint8), "RGBA"), ((SIZE - w2) // 2, BOTTOM - h2))
    art.save(args.out, optimize=True)
    if args.preview:
        frame = Image.open(args.preview[0]).convert("RGBA")
        frame.alpha_composite(art, (576, 156))
        atlas = Image.open(args.preview[1]).convert("RGBA")
        for x, y, cell in ANCHORS:
            icon = atlas.crop((cell * 128, 0, cell * 128 + 128, 128)).resize((ICON, ICON), Image.LANCZOS)
            frame.alpha_composite(icon, (576 + x - ICON // 2, 156 + y - ICON // 2))
        frame.save(args.preview[2])


if __name__ == "__main__":
    main()
