"""The main menu's sign: an STL -> assets/models/menu-sign/menu_sign.glb.

    py tools/menu-sign/sign-from-stl.py <in.stl> <out.glb> [--turn X,Y,Z] [--smooth 35] [--draft]

The file holds the mesh, its colours and its normals (green down). The STL's front has to look along +Z with its text
running along +X; --turn rotates it there, in degrees, about X, then Y, then Z. The mesh comes out 100 units wide, its
relief deepened, with the letters' faces at z = 0. --draft makes the textures at half size, in a quarter of the time.

The textures are made here, from the shape alone: worn, rusted bronze on what stands proud, a dark green panel with blue
and rust runs behind it, and the shade the relief casts, which the lamp in the shader does not. Nothing in them comes
from the game. The front has the upper part of the sheet; the lower part is bare metal for the walls between the levels.
"""
import argparse
import json
import math
import random
import struct
import zlib
from collections import defaultdict

WIDTH_UU = 100.0
PANEL_Z = 1.1    # the height of the panel behind the letters, in the fitted STL
LETTER_Z = 3.5
DEPTH = 1.9      # how much the relief on the panel is deepened
TW, TH = 1536, 768


def read_stl(path):
    data = open(path, "rb").read()
    count = struct.unpack_from("<I", data, 80)[0] if len(data) >= 84 else 0
    if len(data) == 84 + 50 * count:
        return [[struct.unpack_from("<3f", data, 84 + 50 * i + 12 + 12 * k) for k in range(3)] for i in range(count)]
    points = [tuple(map(float, l.split()[1:4])) for l in data.decode("ascii").splitlines() if l.split()[:1] == ["vertex"]]
    if not points or len(points) % 3:
        raise SystemExit(f"{path}: not an STL")
    return [points[i:i + 3] for i in range(0, len(points), 3)]


def turned(tris, degrees):
    for axis, angle in enumerate(degrees):
        if not angle:
            continue
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        a, b = (axis + 1) % 3, (axis + 2) % 3

        def turn(p):
            q = list(p)
            q[a], q[b] = p[a] * c - p[b] * s, p[a] * s + p[b] * c
            return tuple(q)
        tris = [[turn(p) for p in t] for t in tris]
    return tris


def fitted(tris):
    lo = [min(p[k] for t in tris for p in t) for k in range(3)]
    hi = [max(p[k] for t in tris for p in t) for k in range(3)]
    scale = WIDTH_UU / (hi[0] - lo[0])
    mid = [(lo[k] + hi[k]) / 2 for k in range(3)]
    return [[tuple((p[k] - mid[k]) * scale for k in range(3)) for p in t] for t in tris]


def face_normal(t):
    u, v = [t[1][k] - t[0][k] for k in range(3)], [t[2][k] - t[0][k] for k in range(3)]
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])  # length: twice the area


def unit(n):
    l = math.sqrt(sum(x * x for x in n)) or 1.0
    return tuple(x / l for x in n)


def corner_normals(tris, smooth):
    """Faces that meet at less than `smooth` degrees share a normal; sharper edges stay sharp."""
    limit = math.cos(math.radians(smooth))
    key = lambda p: tuple(round(x * 1000) for x in p)
    area = [face_normal(t) for t in tris]
    flat = [unit(n) for n in area]
    at = defaultdict(list)
    for i, t in enumerate(tris):
        for p in t:
            at[key(p)].append(i)
    out = []
    for i, t in enumerate(tris):
        row = []
        for p in t:
            total = [0.0, 0.0, 0.0]
            for j in at[key(p)]:
                if sum(flat[i][k] * flat[j][k] for k in range(3)) >= limit:
                    for k in range(3):
                        total[k] += area[j][k]
            row.append(unit(total))
        out.append(row)
    return out


def deepened(tris):
    z = lambda v: (PANEL_Z + (v - PANEL_Z) * DEPTH if v > PANEL_Z else v) - (PANEL_Z + (LETTER_Z - PANEL_Z) * DEPTH)
    return [[(p[0], p[1], z(p[2])) for p in t] for t in tris]


def write_glb(path, tris, normals, box, front, pictures):
    """`front`: the part of the texture's height the front has. `pictures`: the colours and the normals, PNG files."""
    low, high = min(p[2] for t in tris for p in t), max(p[2] for t in tris for p in t)
    index, points, norms, uvs, order = {}, [], [], [], []
    for t, n in zip(tris, normals):
        f = unit(face_normal(t))
        wall = abs(f[2]) < 0.3
        along = 0 if abs(f[1]) > abs(f[0]) else 1
        for k in range(3):
            p, m = t[k], n[k]
            if wall:
                uv = ((p[along] + 50.0) / WIDTH_UU, front + 0.01 + (1 - front - 0.02) * (high - p[2]) / (high - low))
            else:
                uv = ((p[0] - box[0]) / (box[1] - box[0]), front * (box[3] - p[1]) / (box[3] - box[2]))
            v = (round(p[0], 4), round(p[1], 4), round(p[2], 4), round(m[0], 3), round(m[1], 3), round(m[2], 3),
                 round(uv[0], 5), round(uv[1], 5))
            if v not in index:
                index[v] = len(points)
                points.append(v[:3])
                norms.append(v[3:6])
                uvs.append(v[6:])
            order.append(index[v])
    if len(points) > 65535:
        raise SystemExit(f"{len(points)} vertices do not fit 16-bit indices. Simplify the STL first.")
    n = len(points)
    blob = b"".join(struct.pack("<3f", *p) for p in points) + b"".join(struct.pack("<3f", *p) for p in norms)
    blob += b"".join(struct.pack("<2f", *p) for p in uvs) + struct.pack(f"<{len(order)}H", *order)
    views = [(0, 12 * n), (12 * n, 12 * n), (24 * n, 8 * n), (32 * n, 2 * len(order))]
    for picture in pictures:
        blob += b"\0" * (-len(blob) % 4)
        views.append((len(blob), len(picture)))
        blob += picture
    blob += b"\0" * (-len(blob) % 4)
    doc = {
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "Sign"}],
        "materials": [{"name": "Sign", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}, "normalTexture": {"index": 1}}],
        "textures": [{"source": 0}, {"source": 1}],
        "images": [{"bufferView": 4, "mimeType": "image/png"}, {"bufferView": 5, "mimeType": "image/png"}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [{"buffer": 0, "byteOffset": o, "byteLength": l} for o, l in views],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": n, "type": "VEC3",
             "min": [min(p[k] for p in points) for k in range(3)], "max": [max(p[k] for p in points) for k in range(3)]},
            {"bufferView": 1, "componentType": 5126, "count": n, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": n, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5123, "count": len(order), "type": "SCALAR"}],
    }
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    return n, len(order) // 3


def relief(tris, box, w, h):
    """The front's height, in units, at every texel of w x h. Outside the sign: the panel's."""
    low = min(p[2] for t in tris for p in t)
    grid = [low - 1.0] * (w * h)
    for t in tris:
        if face_normal(t)[2] <= 0:
            continue
        q = [((p[0] - box[0]) / (box[1] - box[0]) * w, (box[3] - p[1]) / (box[3] - box[2]) * h, p[2]) for p in t]
        d = (q[1][1] - q[2][1]) * (q[0][0] - q[2][0]) + (q[2][0] - q[1][0]) * (q[0][1] - q[2][1])
        if abs(d) < 1e-9:
            continue
        ax, bx = (q[1][1] - q[2][1]) / d, (q[2][1] - q[0][1]) / d
        for y in range(max(0, int(min(p[1] for p in q))), min(h, int(max(p[1] for p in q)) + 1)):
            ay = (q[2][0] - q[1][0]) * (y + .5 - q[2][1]) / d
            by = (q[0][0] - q[2][0]) * (y + .5 - q[2][1]) / d
            for x in range(max(0, int(min(p[0] for p in q))), min(w, int(max(p[0] for p in q)) + 1)):
                a, b = ax * (x + .5 - q[2][0]) + ay, bx * (x + .5 - q[2][0]) + by
                if a < -1e-6 or b < -1e-6 or a + b > 1 + 1e-6:
                    continue
                z = a * q[0][2] + b * q[1][2] + (1 - a - b) * q[2][2]
                if z > grid[y * w + x]:
                    grid[y * w + x] = z
    return grid


def blurred(grid, r, w, h):
    """A box blur, across and then down."""
    for size, lines, step, jump in ((w, h, 1, w), (h, w, w, 1)):
        out = [0.0] * len(grid)
        for line in range(lines):
            row = grid[line * jump:line * jump + size * step:step]
            pad = [row[0]] * (r + 1) + row + [row[-1]] * r
            total, sums = 0.0, [0.0]
            for v in pad:
                total += v
                sums.append(total)
            n = 2 * r + 1
            out[line * jump:line * jump + size * step:step] = [(sums[i + n + 1] - sums[i + 1]) / n for i in range(size)]
        grid = out
    return grid


def noise(cell_x, cell_y, rng, w, h):
    """Smooth value noise, 0 to 1."""
    gw, gh = w // cell_x + 2, h // cell_y + 2
    g = [[rng.random() for _ in range(gw)] for _ in range(gh)]
    ease = lambda t: t * t * (3 - 2 * t)
    xs = [(x // cell_x, ease(x % cell_x / cell_x)) for x in range(w)]
    out = []
    for y in range(h):
        a, b, v = g[y // cell_y], g[y // cell_y + 1], ease(y % cell_y / cell_y)
        r = [i + (j - i) * v for i, j in zip(a, b)]
        out += [r[i] + (r[i + 1] - r[i]) * u for i, u in xs]
    return out


def rough(cell, rng, w, h):
    """Noise with four finer layers on it, 0 to 1: the ragged shape of corrosion."""
    layers = [noise(max(1, cell >> k), max(1, cell >> k), rng, w, h) for k in range(5)]
    return [min(1.0, max(0.0, 0.5 + 1.7 * (0.40 * a + 0.24 * b + 0.16 * c + 0.12 * d + 0.08 * e - 0.5))) for a, b, c, d, e in zip(*layers)]


def over(v, start, width):
    """0 below `start`, 1 from `start` + `width`."""
    return min(1.0, max(0.0, (v - start) / width))


def shadow(height, w, h, unit_px):
    """1 where the light from above and the left reaches, 0 in the relief's shade. The light drops a unit per 0.8 along."""
    dx, dy, drop = 0.55, 0.83, 1 / (0.8 * unit_px)
    top = max(height)
    out = [1.0] * len(height)
    reach = int((top - PANEL_AT) / drop) + 1
    steps = [(int(round(dx * i)), int(round(dy * i)), drop * i) for i in range(2, reach, 2)]
    for y in range(h):
        for x in range(w):
            z = height[y * w + x]
            for sx, sy, rise in steps:
                if z + rise > top or sx > x or sy > y:
                    break
                if height[(y - sy) * w + x - sx] > z + rise:
                    out[y * w + x] = 0.0
                    break
    return blurred(out, max(1, round(unit_px * 0.18)), w, h)


def runs(proud, w, h, rng):
    """Runs down the panel, 0 to 1: they start under what stands on it, and thin out."""
    out = [0.0] * (w * h)
    x = 0
    while x < w:
        wide = rng.randint(max(1, w // 512), max(2, w // 128))
        if rng.random() < 0.5:
            length, strength, left = 0, 0.0, 0
            for y in range(1, h):
                i = y * w + min(x, w - 1)
                if proud[i - w] and not proud[i]:
                    length = left = rng.randint(h // 14, h // 4)
                    strength = rng.uniform(0.35, 1.0)
                if proud[i]:
                    left = 0
                if left > 0:
                    v = strength * (left / length) ** 0.7
                    for k in range(wide):
                        if x + k < w:
                            out[y * w + x + k] = v * (1 - abs(2 * (k + .5) / wide - 1) ** 2)
                    left -= 1
        x += wide
    return blurred(out, 1, w, h)


def mix(a, b, t):
    return tuple(i + (j - i) * t for i, j in zip(a, b))


PANEL_AT = -(LETTER_Z - PANEL_Z) * DEPTH  # the panel, with the letters' faces at 0


def paint(tris, box, fh):
    """The two textures' texels: colour, and tangent-space normals."""
    rng = random.Random(1960)
    w, px = TW, TW / WIDTH_UU
    raw = relief(tris, box, w, fh)
    height = [max(z, PANEL_AT - 1.5) for z in raw]
    proud = [z > PANEL_AT + 0.8 for z in height]
    lit = shadow(height, w, fh, px)
    wide, near = blurred(height, round(px * 1.6), w, fh), blurred(height, round(px * 0.45), w, fh)
    edge = max(2, round(px * 0.32))
    soft = blurred(blurred(height, edge, w, fh), edge, w, fh)
    grime, spots = noise(w // 11, w // 14, rng, w, fh), noise(w // 60, w // 70, rng, w, fh)
    pits, grain = noise(w // 340, w // 340, rng, w, fh), noise(w // 1000, w // 1000, rng, w, fh)
    drip, rusty = runs(proud, w, fh, rng), runs(proud, w, fh, rng)
    rust, soot, chips = rough(w // 16, rng, w, fh), rough(w // 9, rng, w, fh), rough(w // 64, rng, w, fh)
    speck = [rng.random() for _ in range(w * fh)]
    seam = blurred([min(z, PANEL_AT + 0.1) for z in height], round(px * 0.6), w, fh)

    # The small shape: rounded edges on the metal, dents and pits. Steps between levels are the mesh's own.
    small = []
    for z, s, g, o, n, up, q, c in zip(height, soft, grime, spots, pits, proud, rust, chips):
        drop = min(1.0, max(0.0, z - s) / 1.1)
        nicks = 0.22 * over(c, 0.62, 0.12) * (0.25 + drop) + 0.05 * over(q, 0.56, 0.10)
        small.append(-1.5 * drop * drop + 0.05 * o + 0.022 * n * (0.3 + g) - nicks if up else
                     1.2 * (z - s) * (z - s < 0.12) + 0.10 * o + 0.03 * n + 0.09 * q + 0.05 * c)
    gain = px * 0.55
    colour, normal = [], []
    for y in range(fh):
        for x in range(w):
            i = y * w + x
            z = height[i]
            l, r = i - (x > 0), i + (x < w - 1)
            u, d = i - w * (y > 0), i + w * (y < fh - 1)
            gx = ((small[r] if abs(height[r] - z) < .3 else small[i]) - (small[l] if abs(height[l] - z) < .3 else small[i]))
            gy = ((small[d] if abs(height[d] - z) < .3 else small[i]) - (small[u] if abs(height[u] - z) < .3 else small[i]))
            nx, ny = -gx * gain, -gy * gain
            k = 1 / math.sqrt(nx * nx + ny * ny + 1)
            nx, ny, nz = nx * k, ny * k, k
            normal.append((nx, ny, nz))

            shade = (0.42 + 0.58 * lit[i]) * (1 - min(0.6, 0.16 * max(0.0, wide[i] - z))) * (1 - min(0.5, 0.35 * max(0.0, near[i] - z)))
            shape = max(0.25, 0.78 * nz - 0.42 * nx - 0.62 * ny + 0.12)
            wear = min(1.0, max(0.0, 0.55 * max(0.0, z - soft[i]) + 1.7 * (spots[i] * 0.5 + pits[i] * 0.5 - 0.62)))
            if proud[i]:
                c = mix((112, 97, 84), (74, 62, 54), min(1.0, max(0.0, 2.2 * (grime[i] - 0.45))))
                c = mix(c, (186, 168, 146), wear)
                eaten = over(rust[i] + 0.25 * over(near[i] - z, 0.0, 0.8), 0.57, 0.12)
                if z < 0.4 and y > 0.585 * fh:  # the city: colder, with the old paint left in patches
                    c = mix(c, (128, 126, 120), 0.6)
                    c = mix(c, (150, 146, 138), 0.5 * over(chips[i], 0.45, 0.3))
                    c = mix(c, (30, 52, 88), 0.8 * over(0.62 * chips[i] + 0.38 * rust[i], 0.59, 0.035))
                    eaten *= 0.5
                c = mix(c, mix((92, 60, 41), (56, 40, 31), over(chips[i], 0.3, 0.4)), 0.62 * eaten)
                c = mix(c, (40, 33, 29), 0.55 * over(soot[i], 0.58, 0.25))
            else:
                c = mix((56, 74, 68), (26, 36, 35), min(1.0, max(0.0, 1.8 * (grime[i] - 0.3))))
                c = mix(c, (84, 92, 74), min(0.6, max(0.0, 3 * (spots[i] * 0.6 + pits[i] * 0.4 - 0.62))))
                c = mix(c, mix((90, 66, 44), (54, 44, 34), chips[i]), 0.6 * over(rust[i], 0.54, 0.2))
                c = mix(c, (88, 50, 28), 0.7 * rusty[i])
                c = mix(c, (14, 18, 17), 0.6 * over(soot[i], 0.55, 0.25))
                c = mix(c, (46, 60, 146), 0.95 * drip[i] * (0.6 + 0.4 * over(chips[i], 0.3, 0.3)))
                c = mix(c, (140, 136, 112), 0.4 * (speck[i] > 0.96 - 0.14 * over(rust[i], 0.45, 0.3)))
                c = mix(c, (12, 16, 16), min(0.75, max(0.0, 5 * (seam[i] - z - 0.035))))
            f = shade * shape * (0.90 + 0.20 * grain[i])
            colour.append(tuple(max(0, min(255, round(v * f * 1.15))) for v in c))

    # The walls' metal: dark at the bottom, where the panel is.
    rows = TH - fh
    streak, dirt = noise(w // 200, max(2, rows // 3), rng, w, rows), noise(w // 40, rows // 4, rng, w, rows)
    for y in range(rows):
        deep = min(1.0, max(0.12, 1.05 - 1.5 * y / rows))
        for x in range(w):
            i = y * w + x
            c = mix((104, 90, 78), (62, 53, 47), dirt[i])
            f = deep * (0.75 + 0.4 * streak[i])
            colour.append(tuple(max(0, min(255, round(v * f))) for v in c))
            normal.append((0.0, 0.0, 1.0))
    return colour, [tuple(round(127.5 + 127.5 * v) for v in n) for n in normal]


def png(pixels):
    rows = [bytes(v for p in pixels[y * TW:(y + 1) * TW] for v in p) for y in range(TH)]
    data = b"\2" + rows[0] + b"".join(b"\2" + bytes((a - b) & 255 for a, b in zip(r, up)) for up, r in zip(rows, rows[1:]))
    chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", TW, TH, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(data, 9)) + chunk(b"IEND", b""))


def main():
    global TW, TH
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stl")
    ap.add_argument("out")
    ap.add_argument("--turn", default="0,0,0")
    ap.add_argument("--smooth", type=float, default=35.0)
    ap.add_argument("--draft", action="store_true")
    a = ap.parse_args()
    if a.draft:
        TW, TH = TW // 2, TH // 2
    tris = deepened(fitted(turned(read_stl(a.stl), [float(x) for x in a.turn.split(",")])))
    tris = [t for t in tris if any(abs(x) > 1e-7 for x in face_normal(t))]
    box = [f(p[k] for t in tris for p in t) for k in (0, 1) for f in (min, max)]
    fh = round(TW * (box[3] - box[2]) / (box[1] - box[0]))
    n, count = write_glb(a.out, tris, corner_normals(tris, a.smooth), box, fh / TH, [png(p) for p in paint(tris, box, fh)])
    print(f"{n} vertices, {count} triangles, {box[1] - box[0]:.1f} x {box[3] - box[2]:.1f} units")


if __name__ == "__main__":
    main()
