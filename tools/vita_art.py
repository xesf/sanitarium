#!/usr/bin/env python3
"""The Vita's LiveArea pictures, made with the standard library only from
the same drawings as the Android icon (android_icon.py): our own, no game
art.

    tools/vita_art.py [--out platforms/vita/sce_sys]

The Vita installs a package only when its pictures are PNGs with a
palette of 8 bits, not interlaced, of these sizes: icon0.png 128 x 128,
bg.png 840 x 500, startup.png 280 x 158.
"""

import argparse
import math
import os
import struct
import zlib

import android_icon as icon

SAMPLES = 2


def picture(width, height, centre, scale, glow=1.0):
    """The bandaged head with its centre at `centre` (0 .. 1 across), the
    drawing's own square `scale` pictures high, on the bars behind it."""
    side = height * scale
    px = 2.0 / side
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            acc = [0.0, 0.0, 0.0]
            for sy in range(SAMPLES):
                for sx in range(SAMPLES):
                    u = ((x + (sx + 0.5) / SAMPLES) - centre * width) * 2 / side
                    v = ((y + (sy + 0.5) / SAMPLES) - 0.5 * height) * 2 / side
                    back = icon.default_background(u, v)
                    front = icon.default_foreground(u, v, px)
                    a = front[3]
                    for i in range(3):
                        acc[i] += front[i] * a + back[i] * glow * (1 - a)
            n = SAMPLES * SAMPLES
            row.append(tuple(min(255, int(c / n * 255 + 0.5)) for c in acc))
        rows.append(row)
    return rows


def median_cut(rows, count):
    """The `count` colours that stand for the picture's."""
    seen = {}
    for row in rows:
        for c in row:
            seen[c] = seen.get(c, 0) + 1
    boxes = [list(seen)]
    while len(boxes) < count:
        def spread(box):
            return max(max(c[i] for c in box) - min(c[i] for c in box) for i in range(3)) if len(box) > 1 else 0

        at = max(range(len(boxes)), key=lambda i: spread(boxes[i]) * math.log(1 + sum(seen[c] for c in boxes[i])))
        box = boxes[at]
        if spread(box) == 0:
            break
        axis = max(range(3), key=lambda i: max(c[i] for c in box) - min(c[i] for c in box))
        box.sort(key=lambda c: c[axis])
        half = max(1, len(box) // 2)
        boxes[at:at + 1] = [box[:half], box[half:]]
    colours = []
    for box in boxes:
        n = sum(seen[c] for c in box)
        colours.append(tuple(int(sum(c[i] * seen[c] for c in box) / n + 0.5) for i in range(3)))
    return colours


def write_png(path, rows):
    """An 8 bit palette PNG, dithered a little so that the glow has no
    steps."""
    height, width = len(rows), len(rows[0])
    colours = median_cut(rows, 256)
    nearest = {}

    def index(c):
        if c not in nearest:
            nearest[c] = min(range(len(colours)), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, colours[i])))
        return nearest[c]

    raw = bytearray()
    carry = [[0.0] * 3 for _ in range(width + 2)]
    for row in rows:
        raw.append(0)
        below = [[0.0] * 3 for _ in range(width + 2)]
        for x, c in enumerate(row):
            want = tuple(max(0, min(255, int(c[i] + carry[x + 1][i] + 0.5))) for i in range(3))
            k = index(want)
            raw.append(k)
            for i in range(3):
                e = (want[i] - colours[k][i]) / 16
                carry[x + 2][i] += e * 7
                below[x][i] += e * 3
                below[x + 1][i] += e * 5
                below[x + 2][i] += e
        carry = below

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    palette = b"".join(bytes(c) for c in colours).ljust(768, b"\0")
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0))
                + chunk(b"PLTE", palette) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="platforms/vita/sce_sys", help="the folder to write to")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    write_png(os.path.join(args.out, "icon0.png"), picture(128, 128, 0.5, 1.45))
    # The gate with its button covers the middle: the head at the right.
    write_png(os.path.join(args.out, "bg.png"), picture(840, 500, 0.80, 1.25, 0.75))
    write_png(os.path.join(args.out, "startup.png"), picture(280, 158, 0.5, 1.5))
    print("pictures written to", args.out)


if __name__ == "__main__":
    main()
