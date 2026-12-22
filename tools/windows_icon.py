#!/usr/bin/env python3
"""The Windows program's icon (.ico), made with the standard library only,
from the same drawings as the Android one (android_icon.py).

    tools/windows_icon.py default [--out platforms/windows/sanitarium.ico]
        The committed icon: our own drawing, no game art.

    tools/windows_icon.py data [--data data] [--out build/windows/sanitarium.ico]
        An icon cut from the owner's own game data. Written under build/
        only, never into the repo; `make windows` uses it when the game
        data is there.
"""

import argparse
import os
import struct
import sys
import tempfile

import android_icon as icon

SIZES = (16, 24, 32, 48, 64, 128, 256)
PNG_FROM = 256      # Windows reads PNG at this size; bitmaps below it


def to_bytes(pixel):
    r, g, b, a = (max(0, min(255, int(round(c * 255)))) for c in pixel)
    return r, g, b, a


def bitmap(img):
    """A 32 bit bitmap, bottom up, then its 1 bit mask."""
    n = len(img)
    stride = (n + 31) // 32 * 4
    pixels, mask = bytearray(), bytearray()
    for row in reversed(img):
        bits = bytearray(stride)
        for x, pixel in enumerate(row):
            r, g, b, a = to_bytes(pixel)
            pixels += bytes((b, g, r, a))
            if a == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bits
    head = struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0)
    return head + bytes(pixels) + bytes(mask)


def png(img):
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "icon.png")
        icon.write_png(path, img)
        with open(path, "rb") as f:
            return f.read()


def write_ico(path, img):
    images = []
    for size in SIZES:
        small = icon.mask(icon.resize(img, size), "square")
        images.append(png(small) if size >= PNG_FROM else bitmap(small))
    at = 6 + 16 * len(SIZES)
    out = struct.pack("<HHH", 0, 1, len(SIZES))
    for size, data in zip(SIZES, images):
        out += struct.pack("<BBBBHHII", size & 0xFF, size & 0xFF, 0, 0, 1, 32, len(data), at)
        at += len(data)
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "wb") as f:
        f.write(out + b"".join(images))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=("default", "data"))
    ap.add_argument("--data", default="data", help="the game's data folder (for 'data')")
    ap.add_argument("--out", help="the .ico to write")
    ap.add_argument("--samples", type=int, default=3, help="supersampling per side (default 3)")
    args = ap.parse_args()
    if args.kind == "default":
        out = args.out or "platforms/windows/sanitarium.ico"
        bg = icon.render(icon.default_background, icon.MASTER, 1)
        fg = icon.render(icon.default_foreground, icon.MASTER, args.samples, with_px=True)
    else:
        out = args.out or "build/windows/sanitarium.ico"
        if os.path.abspath(out).startswith(os.path.abspath("platforms")):
            sys.exit("the icon from the game data stays out of the repo (use build/)")
        bg, fg = icon.data_layers(args.data)
    write_ico(out, icon.crop_centre(icon.over(fg, bg), 72 / icon.ADAPTIVE_DP))
    print("icon written to", out)


if __name__ == "__main__":
    main()
