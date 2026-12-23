#!/usr/bin/env python3
"""extension_pack.py - make, build, list and check an extension art pack.

Extension art fills the black sides of the fixed 640 x 480 screens in the
wide views (docs/widescreen.md). The pack holds only the new pixels, the
strip left and the strip right of each image, and for a picture whose
sides fade out, an inset: columns inside the image at each side,
repainted (version 2 packs). Never any of the original's pixels.

All the screens at once:

  mkdir shots
  ./sanitarium --extension-shots=shots
      one 854 x 480 shot (black sides) and palette per fixed screen, and
      shots/screens.txt, the list
  tools/extension_pack.py generate shots Extension.pak
      fills every shot's sides (procedural ambient fill, see `fill`) into
      shots/filled/, or takes shots/<name>.art.ppm in its place when there
      is one (hand-made or outpainted art; its record in
      shots/<name>.art.txt, whose line "inset LEFT RIGHT" after the first
      gives the insets), and builds the pack with a record of how each strip was made

Sprites cut at the 4:3 edge (a cable, a lit screen) can have strips of
their own, drawn beside the sprite in the wide views:

  ./sanitarium --extension-shots=shots         (those on a puzzle's first frame)
  ./sanitarium <a play> --aspect=16:9 --extension-sprites=shots
      shots/<id>_<frame>.spr.ppm, .mask.pgm and .pal per frame, and
      shots/sprites.txt, the list
  then for each frame with art: shots/<id>_<frame>.sprite.ppm, the frame
  widened by its strips (LEFT + width + RIGHT wide, its height), with
  shots/<id>_<frame>.sprite.pgm (0 where see-through) and
  shots/<id>_<frame>.sprite.txt (the record, and a line "strips LEFT
  RIGHT"); `generate` takes them after the screens.

One image by hand:

  1. A shot of the screen in the wide view, with its palette:
       ./sanitarium <how to reach it> --aspect=16:9 --shot=s.ppm --palette=s.pal
     (16:9 gives the widest strips; 16:10 uses their inner part.)
  2. Paint or outpaint the black sides of s.ppm with any tool, keeping
     the size (854 x 480), or `fill s.ppm s.pal painted.ppm`.
  3. Build the pack; the strips are mapped to the palette:
       tools/extension_pack.py build Extension.pak --method="how" 0x80140000:0:s.ppm:s.pal ...
     and put Extension.pak in the data folder (or point
     SANITARIUM_EXTENSION at it).

  tools/extension_pack.py fill shot.ppm shot.pal painted.ppm
  tools/extension_pack.py list Extension.pak     (with the record)
  tools/extension_pack.py check Extension.pak

The format is in src/extension.c. Python 3, standard library only.
"""

import os
import struct
import sys

MAGIC = b"SANX"
VERSION = 1                     # strips only
VERSION_INSET = 2               # strips and insets (u8 left, u8 right at entry 0x0E)
HEADER = 12
ENTRY = 20
BASE_WIDTH = 640
NOTE_MAGIC = b"NOTE"            # the record, after the last strip

# The procedural ambient fill. Every number here goes into the pack's
# record, so a strip can be made again.
FILL = {
    "edge_columns": 6,          # the image's outermost columns averaged
    "row_radius": 24,           # the box blur over rows, run 3 times
    "side_mix": 0.3,            # of the side's mean colour in each row's
    "dark_share": 0.1,          # the darkest share of the image's pixels ...
    "dark_scale": 0.6,          # ... their mean, scaled: the tone it fades to
    "fall_power": 1.6,          # (1 - distance / width) ** power
    "vignette": 0.35,           # darker towards the top and bottom
    "dither": 10.0,             # 8 x 8 ordered dither, RGB units peak to peak
}
FILL_METHOD = "procedural ambient fill (tools/extension_pack.py fill: %s)" % ", ".join(
    "%s %s" % (k, v) for k, v in FILL.items())


def read_ppm(path):
    data = open(path, "rb").read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    if fields[0] != b"P6" or int(fields[3]) != 255:
        raise SystemExit("%s: not a binary PPM (P6, 8 bits)" % path)
    width, height = int(fields[1]), int(fields[2])
    pixels = data[pos + 1:pos + 1 + width * height * 3]
    if len(pixels) != width * height * 3:
        raise SystemExit("%s: short pixel data" % path)
    return width, height, pixels


def write_ppm(path, width, height, pixels):
    with open(path, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (width, height))
        f.write(bytes(pixels))


def read_palette(path):
    pal = open(path, "rb").read()
    if len(pal) != 768:
        raise SystemExit("%s: a palette is 768 bytes (256 x RGB)" % path)
    return [tuple(pal[3 * i:3 * i + 3]) for i in range(256)]


def nearest_in(colours, cache, rgb):
    """The nearest of `colours` (a list of (index, (r, g, b)))."""
    hit = cache.get(rgb)
    if hit is None:
        r, g, b = rgb
        hit = min(colours, key=lambda c: (c[1][0] - r) ** 2 + (c[1][1] - g) ** 2 + (c[1][2] - b) ** 2)
        cache[rgb] = hit
    return hit


def nearest(palette, cache, rgb):
    return nearest_in(list(enumerate(palette)), cache, tuple(rgb))[0]


# ---------------------------------------------------------------------
# fill: the procedural ambient fill

def box_blur(values, radius):
    """A running mean over a list of (r, g, b), clamped at the ends."""
    n = len(values)
    out = []
    for i in range(n):
        lo, hi = max(0, i - radius), min(n, i + radius + 1)
        s = [0.0, 0.0, 0.0]
        for v in values[lo:hi]:
            s[0] += v[0]
            s[1] += v[1]
            s[2] += v[2]
        k = hi - lo
        out.append((s[0] / k, s[1] / k, s[2] / k))
    return out


def bayer8():
    m = [[0]]
    while len(m) < 8:
        n = len(m)
        m = [[4 * m[y % n][x % n] + (0, 2, 3, 1)[(y // n) * 2 + (x // n)] for x in range(2 * n)]
             for y in range(2 * n)]
    return [[(v + 0.5) / 64.0 - 0.5 for v in row] for row in m]


def fill(width, height, pixels, palette):
    """New side pixels for a shot: returns the painted shot (RGB). The
    sides are made from statistics of the image (row means of its edge,
    blurred over many rows, and its dark tone), never from its pixels."""
    left = (width - BASE_WIDTH) // 2
    right = width - BASE_WIDTH - left
    x0, x1 = left, left + BASE_WIDTH

    def px(x, y):
        p = 3 * (y * width + x)
        return pixels[p], pixels[p + 1], pixels[p + 2]

    # The colours the image itself uses: the strips use only those.
    used = set()
    lum = []
    for y in range(height):
        for x in range(x0, x1):
            c = px(x, y)
            used.add(c)
            lum.append((c[0] * 299 + c[1] * 587 + c[2] * 114, c))
    colours = [(i, c) for i, c in enumerate(palette) if c in used]
    seen, unique = set(), []
    for i, c in colours:
        if c not in seen:
            seen.add(c)
            unique.append((i, c))
    colours = unique

    # Its dark tone: the mean of its darkest pixels, darker still.
    lum.sort(key=lambda t: t[0])
    dark_n = max(1, int(len(lum) * FILL["dark_share"]))
    dark = [sum(t[1][k] for t in lum[:dark_n]) / dark_n * FILL["dark_scale"] for k in range(3)]

    # Each side's row means of the outermost columns, blurred over rows.
    def edge_means(cols):
        rows = []
        for y in range(height):
            s = [0, 0, 0]
            for x in cols:
                c = px(x, y)
                s[0] += c[0]
                s[1] += c[1]
                s[2] += c[2]
            rows.append((s[0] / len(cols), s[1] / len(cols), s[2] / len(cols)))
        mean = [sum(r[k] for r in rows) / height for k in range(3)]
        for _ in range(3):
            rows = box_blur(rows, FILL["row_radius"])
        mix = FILL["side_mix"]
        return [tuple(r[k] * (1 - mix) + mean[k] * mix for k in range(3)) for r in rows]

    n = FILL["edge_columns"]
    left_edge = edge_means(range(x0, x0 + n))
    right_edge = edge_means(range(x1 - n, x1))

    out = bytearray(pixels)
    dither = bayer8()
    cache = {}

    def paint(x, y, edge, distance, span):
        t = min(1.0, distance / float(span))
        fall = (1.0 - t) ** FILL["fall_power"]
        v = (y - (height - 1) / 2.0) / ((height - 1) / 2.0)
        vig = 1.0 - FILL["vignette"] * v * v
        d = dither[y & 7][x & 7] * FILL["dither"]
        rgb = []
        for k in range(3):
            c = (dark[k] + (edge[k] - dark[k]) * fall) * vig + d
            rgb.append(min(255, max(0, int(round(c)))))
        _, c = nearest_in(colours, cache, tuple(rgb))
        p = 3 * (y * width + x)
        out[p:p + 3] = bytes(c)

    for y in range(height):
        for x in range(left):
            paint(x, y, left_edge[y], x0 - 1 - x, left)
        for x in range(x1, width):
            paint(x, y, right_edge[y], x - x1, right)
    return out


def fill_file(shot, pal, painted):
    width, height, pixels = read_ppm(shot)
    if width <= BASE_WIDTH:
        raise SystemExit("%s: %d wide, no sides beside the 640 middle" % (shot, width))
    write_ppm(painted, width, height, fill(width, height, pixels, read_palette(pal)))


# ---------------------------------------------------------------------
# build, list, check

def strip(pixels, width, height, x0, x1, palette, cache):
    out = bytearray()
    for y in range(height):
        row = y * width * 3
        for x in range(x0, x1):
            p = row + 3 * x
            out.append(nearest(palette, cache, pixels[p:p + 3]))
    return bytes(out)


def make_entry(ident, frame, ppm, pal, inset=(0, 0)):
    """The strips of a wide image, and with `inset` (left, right) its
    repainted columns inside the 640 middle at each side (they must be
    new art in the PPM, not the original's pixels)."""
    width, height, pixels = read_ppm(ppm)
    if width <= BASE_WIDTH:
        raise SystemExit("%s: %d wide, no sides beside the 640 middle" % (ppm, width))
    li, ri = inset
    if not (0 <= li <= 255 and 0 <= ri <= 255 and li + ri <= BASE_WIDTH):
        raise SystemExit("%s: insets of %d and %d columns do not fit" % (ppm, li, ri))
    left = (width - BASE_WIDTH) // 2
    right = width - BASE_WIDTH - left
    palette, cache = read_palette(pal), {}
    data = strip(pixels, width, height, 0, left + li, palette, cache)
    data += strip(pixels, width, height, left + BASE_WIDTH - ri, width, palette, cache)
    print("%#010x frame %d: %d x %d, strips %d and %d%s" % (
        ident, frame, width, height, left, right, ", insets %d and %d" % inset if li or ri else ""))
    return ident, frame, height, left, right, li | ri << 8, data


def read_pgm(path):
    data = open(path, "rb").read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    if fields[0] != b"P5" or fields[3] != b"255":
        raise SystemExit("%s: not an 8 bit PGM (P5)" % path)
    width, height = int(fields[1]), int(fields[2])
    return width, height, data[pos + 1:pos + 1 + width * height]


def make_sprite_entry(ident, frame, ppm, pgm, pal, left, right, inset=(0, 0)):
    """The strips of a sprite: the columns left and right of the frame in
    its widened art, and `inset` (left, right) of the frame's own outer ones, colour 0 where the mask is 0 (see-through), else the
    nearest of the palette's other colours."""
    width, height, pixels = read_ppm(ppm)
    mw, mh, mask = read_pgm(pgm)
    if (mw, mh) != (width, height) or left < 0 or right < 0 or left + right >= width:
        raise SystemExit("%s: %d x %d with strips %d and %d, mask %d x %d" % (
            ppm, width, height, left, right, mw, mh))
    palette, cache = read_palette(pal), {}
    colours = list(enumerate(palette))[1:]
    data = bytearray()
    for x0, x1 in ((0, left + inset[0]), (width - right - inset[1], width)):
        for y in range(height):
            for x in range(x0, x1):
                if mask[y * width + x] == 0:
                    data.append(0)
                else:
                    p = 3 * (y * width + x)
                    data.append(nearest_in(colours, cache, tuple(pixels[p:p + 3]))[0])
    print("%#010x frame %d: sprite %d x %d, strips %d and %d" % (
        ident, frame, width - left - right, height, left, right))
    return ident, frame, height, left, right, inset[0] | inset[1] << 8, bytes(data)


def write_pack(out_path, entries, notes):
    offset = HEADER + ENTRY * len(entries)
    version = VERSION_INSET if any(e[5] for e in entries) else VERSION
    head = bytearray(MAGIC + struct.pack("<II", version, len(entries)))
    body = bytearray()
    for ident, frame, height, left, right, inset, data in entries:
        head += struct.pack("<IIHHHHI", ident, frame, height, left, right, inset, offset + len(body))
        body += data
    text = "\n".join(notes).encode("utf-8")
    with open(out_path, "wb") as f:
        f.write(head + body + NOTE_MAGIC + struct.pack("<I", len(text)) + text)
    print("%s: %d entries, %d bytes" % (out_path, len(entries), len(head) + len(body) + 8 + len(text)))


def build(out_path, args):
    entries, notes, method = [], [], "not recorded"
    for arg in args:
        if arg.startswith("--method="):
            method = arg[len("--method="):]
            continue
        try:
            parts = arg.split(":")
            ident, frame, ppm, pal = parts[:4]
            ident, frame = int(ident, 0), int(frame, 0)
            inset = tuple(int(v) for v in parts[4].split(",")) if len(parts) == 5 else (0, 0)
            if len(inset) != 2:
                raise ValueError
            if len(parts) not in (4, 5):
                raise ValueError
        except ValueError:
            raise SystemExit("an image is ID:FRAME:wide.ppm:palette.pal[:LEFT,RIGHT insets], not %r" % arg)
        entries.append(make_entry(ident, frame, ppm, pal, inset))
        notes.append("%#010x:%d %s" % (ident, frame, method))
    write_pack(out_path, entries, notes)


def generate(shots, out_path):
    listing = os.path.join(shots, "screens.txt")
    filled = os.path.join(shots, "filled")
    os.makedirs(filled, exist_ok=True)
    entries, notes = [], []
    for line in open(listing):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        spec, _, what = line.partition(" ")
        ident, frame, ppm, pal = spec.split(":")
        ident, frame = int(ident, 0), int(frame, 0)
        name = os.path.splitext(ppm)[0]
        art = os.path.join(shots, name + ".art.ppm")
        pal = os.path.join(shots, pal)
        inset = (0, 0)
        if os.path.exists(art):
            record = os.path.join(shots, name + ".art.txt")
            lines = open(record).read().splitlines() if os.path.exists(record) else []
            method = lines[0].strip() if lines else "hand-made, no record"
            for extra in lines[1:]:
                if extra.startswith("inset "):
                    inset = tuple(int(v) for v in extra.split()[1:3])
            painted = art
        else:
            painted = os.path.join(filled, ppm)
            fill_file(os.path.join(shots, ppm), pal, painted)
            method = FILL_METHOD
        entries.append(make_entry(ident, frame, painted, pal, inset))
        notes.append("%#010x:%d %s (%s)" % (ident, frame, method, what.strip()))
    sprites = os.path.join(shots, "sprites.txt")
    for line in open(sprites) if os.path.exists(sprites) else []:
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        spec, _, what = line.partition(" ")
        fields = spec.split(":")
        ident, frame = int(fields[0], 0), int(fields[1], 0)
        name = os.path.join(shots, "%08X_%d" % (ident, frame))
        if not os.path.exists(name + ".sprite.ppm"):
            continue
        lines = open(name + ".sprite.txt").read().splitlines()
        strips = [l for l in lines[1:] if l.startswith("strips ")]
        if not strips:
            raise SystemExit("%s.sprite.txt: no line \"strips LEFT RIGHT\"" % name)
        left, right = (int(v) for v in strips[0].split()[1:3])
        insets = [l for l in lines[1:] if l.startswith("inset ")]
        inset = tuple(int(v) for v in insets[0].split()[1:3]) if insets else (0, 0)
        entries.append(make_sprite_entry(ident, frame, name + ".sprite.ppm", name + ".sprite.pgm",
                                         name + ".pal", left, right, inset))
        notes.append("%#010x:%d sprite: %s (%s)" % (ident, frame, lines[0].strip(), what.strip()))
    write_pack(out_path, entries, notes)


def entries_of(path):
    data = open(path, "rb").read()
    if len(data) < HEADER or data[:4] != MAGIC:
        raise SystemExit("%s: not an extension pack" % path)
    version, count = struct.unpack_from("<II", data, 4)
    if version not in (VERSION, VERSION_INSET):
        raise SystemExit("%s: version %d, not %d or %d" % (path, version, VERSION, VERSION_INSET))
    if HEADER + ENTRY * count > len(data):
        raise SystemExit("%s: %d entries do not fit" % (path, count))
    out = []
    for i in range(count):
        out.append(struct.unpack_from("<IIHHHHI", data, HEADER + ENTRY * i))
    return data, version, out


def notes_of(data, entries):
    end = max([HEADER + ENTRY * len(entries)] + [e[6] + e[2] * (e[3] + e[4] + (e[5] & 255) + (e[5] >> 8)) for e in entries])
    if data[end:end + 4] != NOTE_MAGIC:
        return None
    (n,) = struct.unpack_from("<I", data, end + 4)
    return data[end + 8:end + 8 + n].decode("utf-8", "replace")


def list_pack(path):
    data, version, entries = entries_of(path)
    print("version %d" % version)
    for ident, frame, height, left, right, inset, offset in entries:
        print("%#010x frame %d: height %d, strips %d and %d%s, at %d" % (
            ident, frame, height, left, right,
            ", insets %d and %d" % (inset & 255, inset >> 8) if inset else "", offset))
    notes = notes_of(data, entries)
    print("record:" if notes else "no record")
    if notes:
        print(notes)


def check(path):
    data, version, entries = entries_of(path)
    seen, ok = set(), True
    for ident, frame, height, left, right, inset, offset in entries:
        size = height * (left + right + (inset & 255) + (inset >> 8))
        if offset + size > len(data):
            print("%#010x frame %d: pixels past the end of the file" % (ident, frame))
            ok = False
        if (ident, frame) in seen:
            print("%#010x frame %d: twice" % (ident, frame))
            ok = False
        if inset != 0 and version != VERSION_INSET:
            print("%#010x frame %d: an inset in a version %d pack" % (ident, frame, version))
            ok = False
        if (inset & 255) + (inset >> 8) > BASE_WIDTH:
            print("%#010x frame %d: the insets overlap" % (ident, frame))
            ok = False
        seen.add((ident, frame))
    if ok and notes_of(data, entries) is None:
        print("no record of how the strips were made")
    print("%s: %d images, %s" % (path, len(entries), "ok" if ok else "errors"))
    return 0 if ok else 1


def main(argv):
    if len(argv) >= 3 and argv[1] == "build":
        build(argv[2], argv[3:])
        return 0
    if len(argv) == 5 and argv[1] == "fill":
        fill_file(argv[2], argv[3], argv[4])
        return 0
    if len(argv) == 4 and argv[1] == "generate":
        generate(argv[2], argv[3])
        return 0
    if len(argv) == 3 and argv[1] == "list":
        list_pack(argv[2])
        return 0
    if len(argv) == 3 and argv[1] == "check":
        return check(argv[2])
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
