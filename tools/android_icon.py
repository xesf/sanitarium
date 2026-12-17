#!/usr/bin/env python3
"""The Android launcher icon, made with the standard library only.

    tools/android_icon.py default [--out platforms/android/res]
        The committed icon: an original design drawn here from shapes (a
        bandaged head with one glowing eye, on a sepia vignette). It holds
        no game art.

    tools/android_icon.py data [--data data] [--out build/android/icon-res]
        An icon cut from the owner's own game data: the face of the main
        menu's background (RES.001 entry 0x00, frame 0, palette 0x11),
        cropped round its eyes. Written under build/ only, never into the
        repo; platforms/android/build.sh uses it when it is there.

Both write an adaptive icon (Android 8: background and foreground
layers, 108 dp, in mipmap-<density>/) and the old single icons for
older launchers (ic_launcher.png, rounded square; ic_launcher_round.png,
round), 48 dp.
"""

import argparse
import math
import os
import struct
import sys
import zlib

DENSITIES = {"mdpi": 1.0, "hdpi": 1.5, "xhdpi": 2.0, "xxhdpi": 3.0, "xxxhdpi": 4.0}
ADAPTIVE_DP = 108   # the layers' canvas; the launcher's mask shows the middle 72 dp
LEGACY_DP = 48
MASTER = 432        # the layers are drawn once at this size (xxxhdpi)

# ---------------------------------------------------------------------------
# Images: lists of rows of (r, g, b, a) floats 0..1.


def blank(size, colour=(0.0, 0.0, 0.0, 0.0)):
    return [[colour] * size for _ in range(size)]


def resize(img, size):
    """Area average (box filter) to a smaller square size."""
    src = len(img)
    if src == size:
        return img
    scale = src / size
    out = []
    for y in range(size):
        y0, y1 = y * scale, (y + 1) * scale
        row = []
        for x in range(size):
            x0, x1 = x * scale, (x + 1) * scale
            acc = [0.0, 0.0, 0.0, 0.0]
            total = 0.0
            for sy in range(int(y0), min(src, int(math.ceil(y1)))):
                wy = min(y1, sy + 1) - max(y0, sy)
                for sx in range(int(x0), min(src, int(math.ceil(x1)))):
                    wx = min(x1, sx + 1) - max(x0, sx)
                    w = wx * wy
                    r, g, b, a = img[sy][sx]
                    # Premultiplied, so transparent pixels add no colour.
                    acc[0] += r * a * w
                    acc[1] += g * a * w
                    acc[2] += b * a * w
                    acc[3] += a * w
                    total += w
            a = acc[3] / total
            row.append((acc[0] / acc[3], acc[1] / acc[3], acc[2] / acc[3], a) if acc[3] > 0
                       else (0.0, 0.0, 0.0, 0.0))
        out.append(row)
    return out


def over(top, bottom):
    out = []
    for rt, rb in zip(top, bottom):
        row = []
        for (r, g, b, a), (r2, g2, b2, a2) in zip(rt, rb):
            oa = a + a2 * (1 - a)
            if oa <= 0:
                row.append((0.0, 0.0, 0.0, 0.0))
            else:
                row.append(((r * a + r2 * a2 * (1 - a)) / oa, (g * a + g2 * a2 * (1 - a)) / oa,
                            (b * a + b2 * a2 * (1 - a)) / oa, oa))
        out.append(row)
    return out


def crop_centre(img, fraction):
    """The middle `fraction` of a square image (the part a mask shows)."""
    n = len(img)
    k = int(round(n * fraction))
    o = (n - k) // 2
    return [row[o:o + k] for row in img[o:o + k]]


def mask(img, shape):
    """Cuts a legacy icon: 'square' (rounded, 8 % margin) or 'round'."""
    n = len(img)
    out = []
    for y in range(n):
        row = []
        for x in range(n):
            u, v = (x + 0.5) / n * 2 - 1, (y + 0.5) / n * 2 - 1
            if shape == "round":
                d = math.hypot(u, v) - 0.92
            else:
                q = 0.92 - 0.22
                dx, dy = max(abs(u) - q, 0), max(abs(v) - q, 0)
                d = math.hypot(dx, dy) - 0.22
            cover = min(1.0, max(0.0, 0.5 - d * n / 2))
            r, g, b, a = img[y][x]
            row.append((r, g, b, a * cover))
        out.append(row)
    return out


def write_png(path, img):
    n = len(img)
    raw = bytearray()
    for row in img:
        raw.append(0)
        for r, g, b, a in row:
            raw += bytes(max(0, min(255, int(round(c * 255)))) for c in (r, g, b, a))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))

# ---------------------------------------------------------------------------
# The default icon: shapes as signed distances, drawn supersampled. The
# canvas is -1 .. 1 over the 108 dp layer; the launcher shows about the
# middle 0.67 of it, so the head stays within radius 0.55.


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def smooth(edge, d, px):
    """Coverage of a shape whose distance is d, with a one pixel edge."""
    return min(1.0, max(0.0, 0.5 - d / px))


def head(u, v):
    # A slightly narrow oval, a touch lower than the middle.
    return math.hypot(u / 0.43, (v - 0.04) / 0.53) - 1.0


def band(u, v, y, tilt, half):
    # A bandage strip: a band across the head, tilted.
    return abs(v - y - tilt * u) - half


def default_background(u, v):
    r = math.hypot(u, v * 1.1)
    centre = (0.36, 0.22, 0.12)   # a dim sepia glow
    edge = (0.09, 0.05, 0.035)
    c = mix(centre, edge, min(1.0, r / 1.1) ** 1.3)
    # Cell bars behind the head: dark verticals with a lit left edge.
    k = (u + 1.0) / 0.25
    f = k - math.floor(k)
    if f < 0.16:
        c = mix(c, (0.02, 0.015, 0.01), 0.85)
    elif f < 0.21:
        c = mix(c, (0.55, 0.38, 0.22), 0.35)
    return (c[0], c[1], c[2], 1.0)


def default_foreground(u, v, px):
    colour = (0.0, 0.0, 0.0, 0.0)

    def put(c, cover):
        nonlocal colour
        if cover <= 0:
            return
        r, g, b = c
        a0 = colour[3]
        a = cover + a0 * (1 - cover)
        colour = ((r * cover + colour[0] * a0 * (1 - cover)) / a,
                  (g * cover + colour[1] * a0 * (1 - cover)) / a,
                  (b * cover + colour[2] * a0 * (1 - cover)) / a, a)

    dh = head(u, v)
    in_head = smooth(0, dh, px)
    if in_head <= 0 and dh > 3 * px:
        # A soft dark halo round the head, so it reads on any wallpaper.
        halo = max(0.0, 1 - dh / 0.10) * 0.55
        put((0.02, 0.01, 0.01), halo)
        return colour
    # The head: dark, a little lighter on its left (lit from the left).
    shade = 0.10 + 0.08 * max(0.0, -u / 0.43)
    put((shade * 1.2, shade * 0.85, shade * 0.65), in_head)
    # The bandages: five strips, the gap between the 2nd and 3rd at the
    # eyes' height; each strip shaded across its width.
    strips = [(-0.30, 0.12, 0.055), (-0.13, 0.05, 0.05), (0.13, -0.07, 0.06),
              (0.38, 0.10, 0.05)]
    for y, tilt, half in strips:
        d = max(band(u, v, y, tilt, half), dh)
        cover = smooth(0, d, px)
        if cover > 0:
            t = (v - y - tilt * u) / half          # -1 .. 1 across the strip
            light = 0.78 + 0.16 * (1 - t * t) - 0.18 * max(0.0, u / 0.43)
            put((0.86 * light, 0.78 * light, 0.62 * light), cover)
            # A thin fold line along the strip.
            fold = smooth(0, abs(t + 0.25) * half - 0.006, px) * 0.35
            put((0.45, 0.36, 0.26), fold * cover)
    # The eye in the gap, on the left of the face: an amber almond with
    # a slit pupil and a glow.
    ex, ey = -0.13, -0.015
    du, dv = (u - ex) / 0.125, (v - ey) / 0.05
    almond = abs(du) + dv * dv * 1.9 - 1.0
    glow = max(0.0, 1 - math.hypot(u - ex, (v - ey) * 1.6) / 0.24)
    put((1.0, 0.62, 0.12), glow * glow * 0.45 * in_head)
    cover = smooth(0, almond * 0.05, px)
    if cover > 0:
        heat = max(0.0, 1 - math.hypot(du, dv * 1.4))
        put(mix((0.85, 0.42, 0.05), (1.0, 0.86, 0.35), heat), cover)
        pupil = smooth(0, abs(u - ex) - 0.012, px) * smooth(0, abs(v - ey) - 0.045, px)
        put((0.08, 0.02, 0.0), pupil)
    # The other eye, shut under a strip's edge: only a red line.
    d = max(abs(v - 0.02 - 0.0 * u) - 0.006, abs(u - 0.15) - 0.07)
    put((0.55, 0.06, 0.04), smooth(0, d, px) * 0.8)
    # A crack down the bandages from the brow, blood red.
    pts = [(0.06, -0.56), (0.10, -0.42), (0.05, -0.31), (0.11, -0.19), (0.08, -0.09)]
    best = 9.0
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        ax, ay = u - x0, v - y0
        bx, by = x1 - x0, y1 - y0
        t = max(0.0, min(1.0, (ax * bx + ay * by) / (bx * bx + by * by)))
        best = min(best, math.hypot(ax - bx * t, ay - by * t))
    put((0.50, 0.05, 0.04), smooth(0, best - 0.009, px) * in_head)
    return colour


def render(fn, size, samples, with_px=False):
    img = []
    step = 2.0 / size
    sub = [((i + 0.5) / samples - 0.5) * step for i in range(samples)]
    for y in range(size):
        row = []
        v0 = (y + 0.5) * step - 1
        for x in range(size):
            u0 = (x + 0.5) * step - 1
            acc = [0.0, 0.0, 0.0, 0.0]
            for dy in sub:
                for dx in sub:
                    c = fn(u0 + dx, v0 + dy, step / samples) if with_px else fn(u0 + dx, v0 + dy)
                    a = c[3]
                    acc[0] += c[0] * a
                    acc[1] += c[1] * a
                    acc[2] += c[2] * a
                    acc[3] += a
            n = samples * samples
            a = acc[3] / n
            row.append((acc[0] / acc[3], acc[1] / acc[3], acc[2] / acc[3], a) if acc[3] > 0
                       else (0.0, 0.0, 0.0, 0.0))
        img.append(row)
    return img

# ---------------------------------------------------------------------------
# The icon from the game data: read as src/resource.c and src/graphic.c do.


def read_pack(path):
    with open(path, "rb") as f:
        d = f.read()
    n = struct.unpack_from("<I", d, 0)[0]
    offs = struct.unpack_from("<%dI" % n, d, 4)
    ends = sorted(set([o for o in offs if o] + [len(d)]))
    return [d[o:ends[ends.index(o) + 1]] if o else None for o in offs]


def d3gr_frame(g, index):
    assert g[:4] == b"D3GR", "not a D3GR graphic"
    base = struct.unpack_from("<I", g, 0x08)[0]
    o = base + struct.unpack_from("<I", g, 0x1C + 4 * index)[0]
    h, w = struct.unpack_from("<HH", g, o + 0x0C)
    return w, h, g[o + 16:o + 16 + w * h]


def d3gr_palette(g):
    assert struct.unpack_from("<I", g, 0x04)[0] & 0x2000, "no palette"
    o = struct.unpack_from("<I", g, 0x0C)[0]
    count, first = struct.unpack_from("<HB", g, o)
    pal = [(0.0, 0.0, 0.0)] * 256
    for i in range(count):
        r, gg, b = g[o + 4 + 3 * i:o + 7 + 3 * i]
        pal[first + i] = (r / 63.0, gg / 63.0, b / 63.0)
    return pal


def find_file(folder, name):
    for f in os.listdir(folder):
        if f.lower() == name.lower():
            return os.path.join(folder, f)
    sys.exit("no %s in %s" % (name, folder))


MENU_GRAPHIC = 0x00     # RES.001: the menu's background
MENU_FRAME = 1          # frame 1: the eyes lit (the icons stay outside the crop)
MENU_PALETTE = 0x11     # RES.001: the menu's palette
FACE = (312, 232, 150)  # the face round its eyes: centre x, y and side


def data_layers(folder):
    pack = read_pack(find_file(folder, "RES.001"))
    pal = d3gr_palette(pack[MENU_PALETTE])
    w, h, px = d3gr_frame(pack[MENU_GRAPHIC], MENU_FRAME)
    cx, cy, side = FACE
    x0, y0 = cx - side // 2, cy - side // 2
    face = [[pal[px[(y0 + y) * w + x0 + x]] + (1.0,) for x in range(side)] for y in range(side)]
    # The face fills the part the launcher shows (72 of 108 dp); the
    # layer's outer ring is the face's edge colour, darkened, so the
    # mask never shows a seam. Here the art is the background layer and
    # the foreground is empty.
    inner = int(round(MASTER * 72 / ADAPTIVE_DP))
    face = upscale(face, inner)
    bg = blank(MASTER, (0.02, 0.015, 0.01, 1.0))
    o = (MASTER - inner) // 2
    for y in range(inner):
        for x in range(inner):
            # A soft fade over the outer tenth into the dark ring.
            e = min(x, y, inner - 1 - x, inner - 1 - y) / (inner * 0.1)
            r, g, b, _ = face[y][x]
            t = min(1.0, e)
            base = bg[o + y][o + x]
            bg[o + y][o + x] = (base[0] + (r - base[0]) * t, base[1] + (g - base[1]) * t,
                                base[2] + (b - base[2]) * t, 1.0)
    return bg, blank(MASTER)


def upscale(img, size):
    """Bilinear, for a smaller picture onto a larger square."""
    n = len(img)
    out = []
    for y in range(size):
        fy = min(n - 1.0, max(0.0, (y + 0.5) * n / size - 0.5))
        y0 = int(fy)
        y1 = min(n - 1, y0 + 1)
        ty = fy - y0
        row = []
        for x in range(size):
            fx = min(n - 1.0, max(0.0, (x + 0.5) * n / size - 0.5))
            x0 = int(fx)
            x1 = min(n - 1, x0 + 1)
            tx = fx - x0
            a = mix(img[y0][x0], img[y0][x1], tx)
            b = mix(img[y1][x0], img[y1][x1], tx)
            row.append(mix(a, b, ty))
        out.append(row)
    return out

# ---------------------------------------------------------------------------


ADAPTIVE_XML = """<?xml version="1.0" encoding="utf-8"?>
<!-- Made by tools/android_icon.py. -->
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@mipmap/ic_launcher_background" />
    <foreground android:drawable="@mipmap/ic_launcher_foreground" />
</adaptive-icon>
"""


def write_set(out, bg, fg, previews=None):
    full = over(fg, bg)
    shown = crop_centre(full, 72 / ADAPTIVE_DP)
    for name, scale in DENSITIES.items():
        folder = os.path.join(out, "mipmap-" + name)
        size = int(round(ADAPTIVE_DP * scale))
        write_png(os.path.join(folder, "ic_launcher_background.png"), resize(bg, size))
        write_png(os.path.join(folder, "ic_launcher_foreground.png"), resize(fg, size))
        legacy = int(round(LEGACY_DP * scale))
        small = resize(shown, legacy)
        write_png(os.path.join(folder, "ic_launcher.png"), mask(small, "square"))
        write_png(os.path.join(folder, "ic_launcher_round.png"), mask(small, "round"))
    folder = os.path.join(out, "mipmap-anydpi-v26")
    os.makedirs(folder, exist_ok=True)
    for name in ("ic_launcher.xml", "ic_launcher_round.xml"):
        with open(os.path.join(folder, name), "w") as f:
            f.write(ADAPTIVE_XML)
    if previews:
        os.makedirs(previews, exist_ok=True)
        for size in (192, 96, 48):
            write_png(os.path.join(previews, "round-%d.png" % size), mask(resize(shown, size), "round"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=("default", "data"))
    ap.add_argument("--data", default="data", help="the game's data folder (for 'data')")
    ap.add_argument("--out", help="the res/ folder to write into")
    ap.add_argument("--preview", help="also write round previews (192, 96, 48 px) there")
    ap.add_argument("--samples", type=int, default=3, help="supersampling per side (default 3)")
    args = ap.parse_args()
    if args.kind == "default":
        out = args.out or "platforms/android/res"
        bg = render(default_background, MASTER, 1)
        fg = render(default_foreground, MASTER, args.samples, with_px=True)
    else:
        out = args.out or "build/android/icon-res"
        if os.path.abspath(out).startswith(os.path.abspath("platforms")):
            sys.exit("the icon from the game data stays out of the repo (use build/)")
        bg, fg = data_layers(args.data)
    write_set(out, bg, fg, args.preview)
    print("icon written to", out)


if __name__ == "__main__":
    main()
