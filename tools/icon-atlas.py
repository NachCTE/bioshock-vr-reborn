"""Cut the stylized button-icon sheet into the atlas the BS1 mod embeds (assets/ui/icons/buttons-stylized.png).

The sheet (the owner's art, 2026-12-14) is three rows of the same 15 icons on flat grey backgrounds, in the order of
button_glyphs.h's Icon enum: A B X Y, LT RT LG RG, L R sticks, L3 R3, menu, L R thumb rests. This keys the TOP row
(flat dark background) out: the background is what is connected to the row's border and close to its grey, so dark
paint inside an icon stays. Edge pixels get a partial alpha from their distance to the grey, and their colour has the
grey taken back out. Every icon is scaled by the same factor (relative sizes kept), centred in a 128 x 128 cell.

    py -m pip install pillow numpy
    py tools/icon-atlas.py <sheet.png> assets/ui/icons/buttons-stylized.png [--preview out.png]
"""
import argparse
from collections import deque

import numpy as np
from PIL import Image

CELL, MARGIN, COUNT = 128, 3, 15
ROW = (0, 158)  # the dark row's band in the sheet (pixels)
KEY, EDGE = 14.0, 60.0  # colour distance: below KEY is background, above EDGE fully opaque


def key_row(rgb):
    h, w, _ = rgb.shape
    bg = np.median(np.concatenate([rgb[0], rgb[-1], rgb[:, 0], rgb[:, -1]]), axis=0)
    dist = np.sqrt(((rgb - bg) ** 2).sum(2))
    outside = np.zeros((h, w), bool)
    q = deque((y, x) for y in range(h) for x in (0, w - 1)) + deque((y, x) for x in range(w) for y in (0, h - 1))
    while q:
        y, x = q.popleft()
        if outside[y, x] or dist[y, x] >= KEY:
            continue
        outside[y, x] = True
        for ny, nx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
            if 0 <= ny < h and 0 <= nx < w and not outside[ny, nx]:
                q.append((ny, nx))
    # Pixels touching the background get alpha from how far their colour is from the grey; the rest are opaque.
    near = np.zeros_like(outside)
    near[1:] |= outside[:-1]; near[:-1] |= outside[1:]; near[:, 1:] |= outside[:, :-1]; near[:, :-1] |= outside[:, 1:]
    alpha = np.where(outside, 0.0, 1.0)
    edge = near & ~outside
    alpha[edge] = np.clip((dist[edge] - KEY) / (EDGE - KEY), 0.0, 1.0)
    a = np.maximum(alpha, 1e-3)[..., None]
    colour = np.clip((rgb - (1 - a) * bg) / a, 0, 255)
    return np.dstack([colour, alpha * 255])


def columns(alpha):
    used = (alpha > 0).any(0)
    runs, start = [], None
    for x, v in enumerate(list(used) + [False]):
        if v and start is None:
            start = x
        elif not v and start is not None:
            if x - start > 8:
                runs.append((start, x))
            start = None
    return runs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("sheet")
    ap.add_argument("out")
    ap.add_argument("--preview")
    args = ap.parse_args()
    rgb = np.asarray(Image.open(args.sheet).convert("RGB")).astype(float)[ROW[0]:ROW[1]]
    rgba = key_row(rgb)
    runs = columns(rgba[..., 3])
    if len(runs) != COUNT:
        raise SystemExit(f"found {len(runs)} icons in the top row, expected {COUNT}")
    boxes = []
    for x0, x1 in runs:
        ys = np.where((rgba[:, x0:x1, 3] > 0).any(1))[0]
        boxes.append((x0, ys[0], x1, ys[-1] + 1))
    scale = (CELL - 2 * MARGIN) / max(max(b[2] - b[0], b[3] - b[1]) for b in boxes)
    atlas = Image.new("RGBA", (CELL * COUNT, CELL))
    for i, (x0, y0, x1, y1) in enumerate(boxes):
        tile = rgba[y0:y1, x0:x1]
        # Premultiply for the resize so the keyed-out grey cannot bleed back into the edges.
        pm = Image.fromarray(np.dstack([tile[..., :3] * tile[..., 3:] / 255, tile[..., 3]]).round().astype(np.uint8), "RGBA")
        w, h = max(1, round((x1 - x0) * scale)), max(1, round((y1 - y0) * scale))
        small = np.asarray(pm.resize((w, h), Image.LANCZOS)).astype(float)
        a = small[..., 3:]
        small[..., :3] = np.where(a > 0, small[..., :3] * 255 / np.maximum(a, 1), 0)
        cell = Image.fromarray(np.clip(small, 0, 255).round().astype(np.uint8), "RGBA")
        atlas.paste(cell, (i * CELL + (CELL - w) // 2, (CELL - h) // 2))
    atlas.save(args.out, optimize=True)
    if args.preview:
        sheet = Image.new("RGBA", (atlas.width, CELL * 3))
        for r, grey in enumerate((40, 197, 120)):
            bg = Image.new("RGBA", atlas.size, (grey, grey, grey, 255))
            sheet.paste(Image.alpha_composite(bg, atlas), (0, r * CELL))
        sheet.save(args.preview)


if __name__ == "__main__":
    main()
