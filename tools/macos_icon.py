#!/usr/bin/env python3
"""The macOS app's icon (.icns), made with the standard library only, from
the same drawing as the Android and Windows ones (android_icon.py): our
own, no game art.

    tools/macos_icon.py [--out platforms/macos/sanitarium.icns]
"""

import argparse
import struct

import android_icon as icon
from windows_icon import png

# The icon types that hold a PNG, and their sizes (@2x ones share a size).
TYPES = (("icp4", 16), ("icp5", 32), ("ic11", 32), ("icp6", 64), ("ic12", 64), ("ic07", 128),
         ("ic08", 256), ("ic13", 256))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="platforms/macos/sanitarium.icns")
    args = ap.parse_args()
    bg = icon.render(icon.default_background, icon.MASTER, 1)
    fg = icon.render(icon.default_foreground, icon.MASTER, 3, with_px=True)
    img = icon.crop_centre(icon.over(fg, bg), 72 / icon.ADAPTIVE_DP)
    images = {size: png(icon.mask(icon.resize(img, size), "square")) for size in {s for _, s in TYPES}}
    body = b"".join(kind.encode() + struct.pack(">I", 8 + len(images[size])) + images[size]
                    for kind, size in TYPES)
    with open(args.out, "wb") as f:
        f.write(b"icns" + struct.pack(">I", 8 + len(body)) + body)
    print("icon written to", args.out)


if __name__ == "__main__":
    main()
