#!/usr/bin/env python3
"""The iOS app's icons (.png), made with the standard library only, from
the same drawing as the other platforms' (android_icon.py): our own, no
game art. Square and opaque: iOS cuts the corners.

    tools/ios_icon.py [--out platforms/ios]
"""

import argparse
import os

import android_icon as icon

# The names CFBundleIconFiles looks for, and their sizes.
FILES = (("Icon60x60@2x.png", 120), ("Icon60x60@3x.png", 180), ("Icon76x76@2x~ipad.png", 152),
         ("Icon83.5x83.5@2x~ipad.png", 167))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="platforms/ios")
    args = ap.parse_args()
    bg = icon.render(icon.default_background, icon.MASTER, 1)
    fg = icon.render(icon.default_foreground, icon.MASTER, 3, with_px=True)
    img = icon.crop_centre(icon.over(fg, bg), 72 / icon.ADAPTIVE_DP)
    for name, size in FILES:
        icon.write_png(os.path.join(args.out, name), icon.resize(img, size))
    print("icons written to", args.out)


if __name__ == "__main__":
    main()
