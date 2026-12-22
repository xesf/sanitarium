#!/usr/bin/env python3
"""Makes the HD movies (data/HDMovies/MOVnnn.hdm): every frame of a movie
at 2x of what the player sees (1280 x 640), upscaled on the owner's
computer from the owner's data. See docs/hd.md, "Movies".

    tools/hd_movies.py run --models MODELS [--cache backup/hd-movies]
                           [--movies 0,1,3,...]
        Exports each movie's frames with the engine (--movie-frames), then
        upscales every frame into CACHE/MOVnnn/v2/NNNNN.jpg. A frame already
        there is not done again, so a stopped run goes on where it was. A
        frame whose pixels and palette repeat an earlier frame's is not
        upscaled; it takes the earlier JPEG (CACHE/MOVnnn/same.txt).

    tools/hd_movies.py build [--cache ...] [--out data/HDMovies]
                             [--movies ...]
        Writes MOVnnn.hdm for each movie whose frames are all in the cache.

    tools/hd_movies.py check [--out data/HDMovies]
        Parses every .hdm and decodes a few frames with Pillow.

Each frame: the 640 x 160 picture (shown with each line twice) is
stretched to 640 x 320 with Lanczos in y only, so the model sees square
pixels; MOV000 is 640 x 320 already. Then it is cleaned: the movies'
checkerboard dither (vertical stripes in the interlaced ones) is
smoothed where its contrast is low, and the palette's bands are blurred
where the picture is nearly flat (`clean`). Then Real-ESRGAN x4plus at
4x, an area filter down to 2x, and the tone restore of tools/hd_pack.py
against the cleaned frame. The result is a baseline JPEG, 4:2:0,
quality 85.

.hdm format (little endian):
    header, 32 bytes:
        char[4] "SANM", u32 version (1), u16 width, u16 height,
        u32 frame count, u32 microseconds a frame (the SMK's),
        u32 movie number, u32 flags (0), u32 reserved (0)
    index, 8 bytes a frame: u32 offset (from the start of the file),
        u32 size. Frames that repeat share an offset.
    data: one baseline JPEG (JFIF) per distinct frame.

Needs numpy, pillow, opencv, torch and spandrel (the .venv-outpaint venv)
for `run`; `build` and `check` need only pillow.
"""

import argparse
import hashlib
import io
import os
import struct
import subprocess
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# Every movie the game plays: the logo (viewer.c), the scenes' scripts
# (opcode 0x2D) and the conversations (the encounters' opcode 23); see
# docs/hd.md. The other numbers up to 48 have no file.
ALL_MOVIES = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 15, 16, 17, 19, 20, 21, 22, 23, 25, 26,
              27, 28, 29, 33, 34, 35, 36, 37, 39, 41, 42, 43, 44, 45, 46, 47, 48]

MAGIC = b"SANM"
VERSION = 1
HEADER_SIZE = 32
OUT_W, OUT_H = 1280, 640
QUALITY = 85


def log(msg, logf=None):
    print(msg, flush=True)
    if logf is not None:
        logf.write(msg + "\n")
        logf.flush()


def export(number, folder, binary):
    """The movie's frames (NNNNN.pgm, NNNNN.pal, frames.txt), once."""
    listing = os.path.join(folder, "frames.txt")
    if os.path.exists(listing):
        return
    os.makedirs(folder, exist_ok=True)
    subprocess.run([binary, "--movie-frames=%d:%s" % (number, folder)], check=True, cwd=ROOT)


def read_listing(folder):
    """(frame numbers, microseconds a frame, kind) from frames.txt."""
    frames, us, kind = [], 66666, "interlaced"
    with open(os.path.join(folder, "frames.txt")) as f:
        head = f.readline()
        parts = head.split(",")
        for p in parts:
            p = p.strip()
            if p.endswith("us a frame"):
                us = int(p.split()[0])
        for k in ("interlaced", "doubled", "plain"):
            if k in head:
                kind = k
        for line in f:
            if line.strip():
                frames.append(int(line.split()[0]))
    return frames, us, kind


def read_frame(folder, f):
    from PIL import Image
    idx = np.array(Image.open(os.path.join(folder, "%05d.pgm" % f)))
    pal_bytes = open(os.path.join(folder, "%05d.pal" % f), "rb").read()
    pal = np.frombuffer(pal_bytes, np.uint8).reshape(256, 3)
    return idx, pal_bytes, pal[idx]


def same_frames(folder, frames):
    """{frame: earlier frame with the same pixels and palette}."""
    seen, same = {}, {}
    for f in frames:
        h = hashlib.sha1()
        h.update(open(os.path.join(folder, "%05d.pgm" % f), "rb").read())
        h.update(open(os.path.join(folder, "%05d.pal" % f), "rb").read())
        d = h.digest()
        if d in seen:
            same[f] = seen[d]
        else:
            seen[d] = f
    return same


def stretch(rgb):
    """640 x 160 to 640 x 320, Lanczos in y only."""
    import cv2
    h, w, _ = rgb.shape
    return cv2.resize(rgb, (w, 2 * h), interpolation=cv2.INTER_LANCZOS4)


# The movies were dithered with a checkerboard at 640 x 320; the
# interlaced ones then lost every other row, which leaves vertical
# stripes of 1 pixel (a strong peak at the Nyquist frequency across, none
# down). The model sharpens them into ridges. So before it:
DITHER_LOW, DITHER_HIGH = 12.0, 28.0    # alternation, levels: below, all smoothed
BAND_SIGMA = 1.2                         # the deband's blur, at 1x
BAND_LOW, BAND_HIGH = 2.0, 5.0           # local contrast: below, all smoothed


def gate(diff, low, high):
    """1 where the largest channel of |diff| is under `low`, 0 over `high`."""
    d = np.abs(diff).max(axis=2, keepdims=True)
    return np.clip((high - d) / (high - low), 0, 1)


def clean(rgb, plain):
    """De-dither, then deband; float in 0..255 out.

    De-dither: a [1 2 1] / 4 filter across (and down for the movies that
    are not interlaced) removes exactly the period-2 pattern. It is mixed
    in only where it changes a pixel by less than DITHER_HIGH, so the film
    scratches (thin lines brighter than that) and real edges stay.
    Deband: a Gaussian blur, mixed in only where the picture is already
    within a palette step or so of it, so the bands of the 8 bit palette
    become gradients and anything with contrast is left alone."""
    import cv2
    f = rgb.astype(np.float32)
    k = np.array([0.25, 0.5, 0.25], np.float32)
    one = np.array([1.0], np.float32)
    low = cv2.sepFilter2D(f, -1, k, k if plain else one, borderType=cv2.BORDER_REFLECT)
    w = gate(f - low, DITHER_LOW, DITHER_HIGH)
    f = low * w + f * (1 - w)
    blur = cv2.GaussianBlur(f, (0, 0), BAND_SIGMA, borderType=cv2.BORDER_REFLECT)
    w = gate(f - blur, BAND_LOW, BAND_HIGH)
    return np.clip(blur * w + f * (1 - w), 0, 255)


def upscale_frame(m, rgb, plain):
    """The frame cleaned (de-dithered, debanded), then through the model
    whole (no tiles: 640 x 320 fits), 4x to 2x by area, then the tone
    restore against the cleaned frame. uint8 out."""
    import cv2
    import torch
    sys.path.insert(0, HERE)
    import hd_pack
    rgb = clean(rgb, plain)
    h, w, _ = rgb.shape
    x = torch.from_numpy(rgb / 255).permute(2, 0, 1)[None].float()
    y = hd_pack.model_4x(m, x)
    up = cv2.resize(y, (2 * w, 2 * h), interpolation=cv2.INTER_AREA) * 255
    up = hd_pack.tone_restore(up, rgb)
    return np.clip(up + 0.5, 0, 255).astype(np.uint8)


def encode_jpeg(rgb):
    from PIL import Image
    b = io.BytesIO()
    Image.fromarray(rgb).save(b, "JPEG", quality=QUALITY, subsampling=2, optimize=True,
                              progressive=False)
    return b.getvalue()


def movie_dir(cache, n):
    return os.path.join(cache, "MOV%03d" % n)


# The frames of each version of the processing go in their own folder,
# so a change never mixes old and new frames. 1: no cleaning (in
# MOVnnn/ itself); 2: de-dither and deband first.
PIPELINE = 2


def jpeg_path(cache, n, frame):
    return os.path.join(movie_dir(cache, n), "v%d" % PIPELINE, "%05d.jpg" % frame)


def cmd_run(args):
    sys.path.insert(0, HERE)
    import hd_pack
    binary = next((b for b in (os.path.join(ROOT, "sanitarium"),
                               os.path.join(ROOT, "sanitarium.exe"),
                               os.path.join(ROOT, "build", "windows", "sanitarium.exe"),
                               os.path.join(ROOT, "build", "linux", "sanitarium"))
                   if os.path.isfile(b) and (os.name == "nt") == b.endswith(".exe")), None)
    if binary is None:
        sys.exit("build the game first: this exports the movies' frames with it")
    os.makedirs(args.cache, exist_ok=True)
    logf = open(os.path.join(args.cache, "run.log"), "a")
    movies = [int(x) for x in args.movies.split(",")]
    todo = []
    for n in movies:
        src = os.path.join(movie_dir(args.cache, n), "src")
        export(n, src, binary)
        frames, us, kind = read_listing(src)
        same = same_frames(src, frames)
        with open(os.path.join(movie_dir(args.cache, n), "same.txt"), "w") as f:
            for a in sorted(same):
                f.write("%d %d\n" % (a, same[a]))
        os.makedirs(os.path.dirname(jpeg_path(args.cache, n, 0)), exist_ok=True)
        left = [fr for fr in frames if fr not in same and not os.path.exists(jpeg_path(args.cache, n, fr))]
        log("movie %d: %d frames (%s, %d us), %d repeat, %d to do"
            % (n, len(frames), kind, us, len(same), len(left)), logf)
        todo.append((n, src, kind, left))
    total = sum(len(t[3]) for t in todo)
    m = hd_pack.load_model(args.models, args.device)
    done, start = 0, time.time()
    for n, src, kind, left in todo:
        for fr in left:
            _, _, rgb = read_frame(src, fr)
            if kind != "plain":
                rgb = stretch(rgb)
            out = upscale_frame(m, rgb, kind == "plain")
            assert out.shape == (OUT_H, OUT_W, 3), out.shape
            path = jpeg_path(args.cache, n, fr)
            with open(path + ".tmp", "wb") as f:
                f.write(encode_jpeg(out))
            os.replace(path + ".tmp", path)
            done += 1
            if done % 25 == 0 or done == total:
                el = time.time() - start
                log("movie %d frame %d: %d/%d, %.2f s a frame, %.0f min left"
                    % (n, fr, done, total, el / done, el / done * (total - done) / 60), logf)
    log("done: %d frames in %.1f min" % (done, (time.time() - start) / 60), logf)


def cmd_build(args):
    os.makedirs(args.out, exist_ok=True)
    movies = [int(x) for x in args.movies.split(",")]
    for n in movies:
        d = movie_dir(args.cache, n)
        src = os.path.join(d, "src")
        if not os.path.exists(os.path.join(src, "frames.txt")):
            print("movie %d: not exported" % n)
            continue
        frames, us, _ = read_listing(src)
        same = {}
        if os.path.exists(os.path.join(d, "same.txt")):
            for line in open(os.path.join(d, "same.txt")):
                a, b = line.split()
                same[int(a)] = int(b)
        missing = [f for f in frames if f not in same and not os.path.exists(jpeg_path(args.cache, n, f))]
        if missing:
            print("movie %d: %d frames not made yet" % (n, len(missing)))
            continue
        if frames != list(range(len(frames))):
            sys.exit("movie %d: frames are not 0 .. n-1" % n)
        count = len(frames)
        data_at = HEADER_SIZE + 8 * count
        blobs, index, at = [], [None] * count, data_at
        for f in frames:
            if f in same:
                index[f] = index[same[f]]
                continue
            b = open(jpeg_path(args.cache, n, f), "rb").read()
            blobs.append(b)
            index[f] = (at, len(b))
            at += len(b)
        path = os.path.join(args.out, "MOV%03d.hdm" % n)
        with open(path + ".tmp", "wb") as o:
            o.write(MAGIC + struct.pack("<IHHIIIII", VERSION, OUT_W, OUT_H, count, us, n, 0, 0))
            for off, size in index:
                o.write(struct.pack("<II", off, size))
            for b in blobs:
                o.write(b)
        os.replace(path + ".tmp", path)
        print("movie %d: %d frames (%d repeat), %.1f MB, %.0f KB a distinct frame -> %s"
              % (n, count, len(same), at / 1e6, (at - data_at) / 1e3 / max(1, len(blobs)), path))


def cmd_check(args):
    from PIL import Image
    for name in sorted(os.listdir(args.out)):
        if not name.endswith(".hdm"):
            continue
        data = open(os.path.join(args.out, name), "rb").read()
        if data[:4] != MAGIC:
            print("%s: not SANM" % name)
            continue
        ver, w, h, count, us, n, _, _ = struct.unpack_from("<IHHIIIII", data, 4)
        idx = [struct.unpack_from("<II", data, HEADER_SIZE + 8 * i) for i in range(count)]
        bad = 0
        for i in sorted({0, count // 2, count - 1}):
            off, size = idx[i]
            im = Image.open(io.BytesIO(data[off:off + size]))
            im.load()
            if im.size != (w, h) or im.info.get("progressive"):
                bad += 1
        print("%s: v%d movie %d, %d x %d, %d frames, %d us, %.1f MB, %s"
              % (name, ver, n, w, h, count, us, len(data) / 1e6, "ok" if bad == 0 else "BAD"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    cache = os.path.join(ROOT, "backup", "hd-movies")
    out = os.path.join(ROOT, "data", "HDMovies")
    movies = ",".join(str(n) for n in ALL_MOVIES)
    p = sub.add_parser("run")
    p.add_argument("--models", default=os.path.join(ROOT, "backup", "models"))
    p.add_argument("--cache", default=cache)
    p.add_argument("--movies", default=movies)
    p.add_argument("--device", default="auto", help="auto, cuda, mps or cpu")
    p.set_defaults(fn=cmd_run)
    p = sub.add_parser("build")
    p.add_argument("--cache", default=cache)
    p.add_argument("--out", default=out)
    p.add_argument("--movies", default=movies)
    p.set_defaults(fn=cmd_build)
    p = sub.add_parser("check")
    p.add_argument("--out", default=out)
    p.set_defaults(fn=cmd_check)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
