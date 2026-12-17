#!/usr/bin/env python3
"""extension_pack.py - build, list and check an extension art pack.

Extension art fills the black sides of the fixed 640 x 480 screens in the
wide views (docs/widescreen.md). The pack holds only the new pixels, the
strip left and the strip right of each image: never any of the original.

Making one image's strips:

  1. A shot of the screen in the wide view, with its palette:
       ./sanitarium <how to reach it> --aspect=16:9 --shot=s.ppm --palette=s.pal
     (16:9 gives the widest strips; 16:10 uses their inner part.)
  2. Paint or outpaint the black sides of s.ppm with any tool, keeping
     the size (854 x 480). The middle 640 columns are not read.
  3. Build the pack; the strips are mapped to the palette:
       tools/extension_pack.py build Extension.pak 0x80140000:0:s.ppm:s.pal ...
     and put Extension.pak in the data folder (or point
     SANITARIUM_EXTENSION at it).

  tools/extension_pack.py list Extension.pak
  tools/extension_pack.py check Extension.pak

The format is in src/extension.c. Python 3, standard library only.
"""

import struct
import sys

MAGIC = b"SANX"
VERSION = 1
HEADER = 12
ENTRY = 20
BASE_WIDTH = 640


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


def read_palette(path):
    pal = open(path, "rb").read()
    if len(pal) != 768:
        raise SystemExit("%s: a palette is 768 bytes (256 x RGB)" % path)
    return [tuple(pal[3 * i:3 * i + 3]) for i in range(256)]


def nearest(palette, cache, rgb):
    index = cache.get(rgb)
    if index is None:
        r, g, b = rgb
        index = min(range(256), key=lambda i: (palette[i][0] - r) ** 2 + (palette[i][1] - g) ** 2
                    + (palette[i][2] - b) ** 2)
        cache[rgb] = index
    return index


def strip(pixels, width, height, x0, x1, palette, cache):
    out = bytearray()
    for y in range(height):
        row = y * width * 3
        for x in range(x0, x1):
            p = row + 3 * x
            out.append(nearest(palette, cache, bytes(pixels[p:p + 3])))
    return bytes(out)


def build(out_path, specs):
    entries = []
    for spec in specs:
        try:
            ident, frame, ppm, pal = spec.split(":")
            ident, frame = int(ident, 0), int(frame, 0)
        except ValueError:
            raise SystemExit("an image is ID:FRAME:wide.ppm:palette.pal, not %r" % spec)
        width, height, pixels = read_ppm(ppm)
        if width <= BASE_WIDTH:
            raise SystemExit("%s: %d wide, no sides beside the 640 middle" % (ppm, width))
        left = (width - BASE_WIDTH) // 2
        right = width - BASE_WIDTH - left
        palette, cache = read_palette(pal), {}
        data = strip(pixels, width, height, 0, left, palette, cache)
        data += strip(pixels, width, height, left + BASE_WIDTH, width, palette, cache)
        entries.append((ident, frame, height, left, right, data))
        print("%#010x frame %d: %d x %d, strips %d and %d" % (ident, frame, width, height, left, right))
    offset = HEADER + ENTRY * len(entries)
    head = bytearray(MAGIC + struct.pack("<II", VERSION, len(entries)))
    body = bytearray()
    for ident, frame, height, left, right, data in entries:
        head += struct.pack("<IIHHHHI", ident, frame, height, left, right, 0, offset + len(body))
        body += data
    with open(out_path, "wb") as f:
        f.write(head + body)
    print("%s: %d images, %d bytes" % (out_path, len(entries), len(head) + len(body)))


def entries_of(path):
    data = open(path, "rb").read()
    if len(data) < HEADER or data[:4] != MAGIC:
        raise SystemExit("%s: not an extension pack" % path)
    version, count = struct.unpack_from("<II", data, 4)
    if version != VERSION:
        raise SystemExit("%s: version %d, not %d" % (path, version, VERSION))
    if HEADER + ENTRY * count > len(data):
        raise SystemExit("%s: %d entries do not fit" % (path, count))
    out = []
    for i in range(count):
        out.append(struct.unpack_from("<IIHHHHI", data, HEADER + ENTRY * i))
    return data, out


def list_pack(path):
    _, entries = entries_of(path)
    for ident, frame, height, left, right, _, offset in entries:
        print("%#010x frame %d: height %d, strips %d and %d, at %d" % (ident, frame, height, left, right, offset))


def check(path):
    data, entries = entries_of(path)
    seen, ok = set(), True
    for ident, frame, height, left, right, zero, offset in entries:
        size = height * (left + right)
        if offset + size > len(data):
            print("%#010x frame %d: pixels past the end of the file" % (ident, frame))
            ok = False
        if (ident, frame) in seen:
            print("%#010x frame %d: twice" % (ident, frame))
            ok = False
        if zero != 0:
            print("%#010x frame %d: reserved field not 0" % (ident, frame))
            ok = False
        seen.add((ident, frame))
    print("%s: %d images, %s" % (path, len(entries), "ok" if ok else "errors"))
    return 0 if ok else 1


def main(argv):
    if len(argv) >= 3 and argv[1] == "build":
        build(argv[2], argv[3:])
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
