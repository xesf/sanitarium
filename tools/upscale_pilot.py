#!/usr/bin/env python3
"""A pilot that compares upscaling models on the game's art, for an
offline HD pack. It writes images only under the given work folder, never
into the repo.

    tools/upscale_pilot.py export --data data --shots SHOTS --out WORK
        Writes the samples to WORK/src: each as an RGB PNG, its palette
        (.pal, 768 bytes) and its indices (.idx.png); sprites also get
        their mask (.mask.png, from index 0). SHOTS is the folder of
        `sanitarium --extension-shots`, for the fixed screens' palettes.

    tools/upscale_pilot.py run --models MODELS --out WORK [--only NAME,...]
        Runs every candidate on every sample (PyTorch on MPS, models
        loaded with spandrel) and writes WORK/out/<candidate>/<sample>.png
        at 2x, with WORK/timing.json.

    tools/upscale_pilot.py post --out WORK
        Writes the tone-restored variants (<candidate>_lfr) of POST.

    tools/upscale_pilot.py sheets --out WORK
        Writes the comparison sheets, the animation strips and GIFs, and
        the flicker numbers (WORK/flicker.json).

    tools/upscale_pilot.py movie --frames DIR --first F --count N --models MODELS --out WORK
    tools/upscale_pilot.py movie-sheets --first F --count N --out WORK
        The same for a movie clip: DIR is the folder of
        `sanitarium --movie-frames=<n>:DIR`; writes WORK/movie and
        WORK/sheets/movie_*.

    tools/upscale_pilot.py count --data data
        Counts the graphics, frames and pixels in all RES files.

Needs numpy, pillow, opencv, torch and spandrel (the .venv-outpaint venv).
The findings and the choice it led to are in docs/hd.md; the HD pack
itself is made by tools/hd_pack.py.
"""

import argparse
import json
import os
import struct
import sys
import time

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from android_icon import read_pack  # noqa: E402

# ---------------------------------------------------------------------------
# Game data, read as src/graphic.c and src/scene.c do.

D3GR_FLAGS = 0x04
D3GR_FRAME_BASE = 0x08
D3GR_PALETTE = 0x0C
D3GR_FRAME_COUNT = 0x18
D3GR_HEADER_SIZE = 0x1C
FRAME_X = 0x08
FRAME_Y = 0x0A
FRAME_HEIGHT = 0x0C
FRAME_WIDTH = 0x0E
FRAME_HEADER_SIZE = 16
GRAPHIC_FLAG_PALETTE = 0x2000

SCN_WORLD = 6 + 8               # "DFISCN", then the block's size and count
WS_BACKGROUND = 0x1C
WS_PALETTE = 0x60
WS_ACTORS = 0xA6D6C
ACTOR_RECORD_SIZE = 0x9A4
ACTOR_GRAPHICS = 0x654          # slots 0..4: walking, one per direction

TOWER_SCENE = 5                 # chapter 1, the tower cells
MAX_ACTOR = 0                   # the player
WALK_DIRECTION = 2              # slot 2 of the walking graphics
WALK_FRAMES = 8

_packs = {}


def resource(rid):
    pack, index = (rid >> 16) & 0xFF, rid & 0xFFFF
    if pack not in _packs:
        _packs[pack] = read_pack(os.path.join(DATA, "RES.%03d" % pack))
    return _packs[pack][index]


def frame(rid, index):
    """(x, y, indices as a h x w uint8 array) of a D3GR frame."""
    g = resource(rid)
    assert g[:4] == b"D3GR"
    o = struct.unpack_from("<I", g, D3GR_FRAME_BASE)[0] \
        + struct.unpack_from("<I", g, D3GR_HEADER_SIZE + 4 * index)[0]
    x, y = struct.unpack_from("<hh", g, o + FRAME_X)
    h, w = struct.unpack_from("<HH", g, o + FRAME_HEIGHT)
    px = np.frombuffer(g, np.uint8, w * h, o + FRAME_HEADER_SIZE).reshape(h, w)
    return x, y, px


def palette(rid):
    """As graphic_palette: 6 bit values times 4, black at 0, white at 255."""
    g = resource(rid)
    assert struct.unpack_from("<I", g, D3GR_FLAGS)[0] & GRAPHIC_FLAG_PALETTE
    o = struct.unpack_from("<I", g, D3GR_PALETTE)[0]
    count, first = struct.unpack_from("<HB", g, o)
    pal = np.zeros((256, 3), np.uint8)
    pal[first:first + count] = np.frombuffer(g, np.uint8, 3 * count, o + 4).reshape(count, 3) * 4
    pal[0] = 0
    pal[255] = 255
    return pal


def world(scene):
    return open(os.path.join(DATA, "SCN.%03d" % scene), "rb").read()[SCN_WORLD:]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def save_sample(out, name, idx, pal, mask=None):
    rgb = pal[idx]
    Image.fromarray(rgb).save(os.path.join(out, name + ".png"))
    Image.fromarray(idx).save(os.path.join(out, name + ".idx.png"))
    open(os.path.join(out, name + ".pal"), "wb").write(pal.tobytes())
    if mask is not None:
        Image.fromarray(mask).save(os.path.join(out, name + ".mask.png"))


def cmd_export(args):
    out = os.path.join(args.out, "src")
    os.makedirs(out, exist_ok=True)
    w = world(TOWER_SCENE)
    scene_pal = palette(u32(w, WS_PALETTE))
    _, _, bg = frame(u32(w, WS_BACKGROUND), 0)
    save_sample(out, "tower_bg", bg, scene_pal)

    def shot_pal(rid):
        return np.frombuffer(open(os.path.join(args.shots, "%08X_0.pal" % rid), "rb").read(),
                             np.uint8).reshape(256, 3)

    for name, rid in (("vcr", 0x8005009A), ("credits", 0x80010021), ("title", 0x800500CC)):
        _, _, px = frame(rid, 0)
        save_sample(out, name, px, shot_pal(rid))

    # Max walking: frames placed on one canvas by their x, y, so that a
    # pixel is the same place in the scene in every frame.
    rid = u32(w, WS_ACTORS + MAX_ACTOR * ACTOR_RECORD_SIZE + ACTOR_GRAPHICS + 4 * WALK_DIRECTION)
    frames = [frame(rid, i) for i in range(WALK_FRAMES)]
    x0 = min(f[0] for f in frames)
    y0 = min(f[1] for f in frames)
    x1 = max(f[0] + f[2].shape[1] for f in frames)
    y1 = max(f[1] + f[2].shape[0] for f in frames)
    pad = 4
    for i, (x, y, px) in enumerate(frames):
        canvas = np.zeros((y1 - y0 + 2 * pad, x1 - x0 + 2 * pad), np.uint8)
        canvas[y - y0 + pad:y - y0 + pad + px.shape[0], x - x0 + pad:x - x0 + pad + px.shape[1]] = px
        save_sample(out, "max_walk_%d" % i, canvas, scene_pal, (canvas != 0).astype(np.uint8) * 255)
    print("Max's walk: %08X, frames 0..%d, canvas %d x %d" % (rid, WALK_FRAMES - 1,
                                                            canvas.shape[1], canvas.shape[0]))


def cmd_count(args):
    graphics = frames = pixels = 0
    for f in sorted(os.listdir(DATA)):
        if not f.upper().startswith("RES."):
            continue
        for g in read_pack(os.path.join(DATA, f)):
            if not g or g[:4] != b"D3GR":
                continue
            graphics += 1
            n = struct.unpack_from("<H", g, D3GR_FRAME_COUNT)[0]
            base = struct.unpack_from("<I", g, D3GR_FRAME_BASE)[0]
            for k in range(n):
                o = base + struct.unpack_from("<I", g, D3GR_HEADER_SIZE + 4 * k)[0]
                h, w = struct.unpack_from("<HH", g, o + FRAME_HEIGHT)
                pixels += w * h
            frames += n
    print("%d graphics, %d frames, %.1f Mpx at 1x" % (graphics, frames, pixels / 1e6))

# ---------------------------------------------------------------------------
# Pre-processing: removing the dither.


def dedither(rgb, how):
    import cv2
    if how == "median":
        return cv2.medianBlur(rgb, 3)
    if how == "bilateral":
        return cv2.bilateralFilter(rgb, 5, 24, 1.5)
    if how == "deblock":
        # The same gate, wider, for Smacker's 4 x 4 blocks and banding.
        soft = cv2.GaussianBlur(rgb.astype(np.float32), (0, 0), 1.2)
        diff = np.abs(soft - rgb.astype(np.float32)).max(axis=2, keepdims=True)
        t = np.clip((32.0 - diff) / 16.0, 0, 1)
        return (rgb * (1 - t) + soft * t).round().astype(np.uint8)
    if how == "gauss":
        # A blur only where the neighbourhood is close in colour: the
        # dither's +-1 palette step, not real edges.
        soft = cv2.GaussianBlur(rgb.astype(np.float32), (0, 0), 0.8)
        diff = np.abs(soft - rgb.astype(np.float32)).max(axis=2, keepdims=True)
        t = np.clip((28.0 - diff) / 14.0, 0, 1)
        return (rgb * (1 - t) + soft * t).round().astype(np.uint8)
    raise ValueError(how)


# ---------------------------------------------------------------------------
# Candidates. Each makes a 2x RGB image (uint8 h x w x 3) from one.

MODELS = {
    "esrgan_x4plus": "RealESRGAN_x4plus.pth",
    "esrgan_x2plus": "RealESRGAN_x2plus.pth",
    "esrgan_general_v3": "realesr-general-x4v3.pth",
    "ultrasharp": "4x-UltraSharp.pth",
    "nomos8ksc": "4xNomos8kSC.pth",
    "siax": "4x_NMKD-Siax_200k.pth",
    "swinir_m_x2": "SwinIR-M_x2_realSR_GAN.pth",
    "animevideov3": "realesr-animevideov3.pth",
}

# name: (model or None, dedither or None, label)
CANDIDATES = {
    "nearest": (None, None, "original, 2x nearest"),
    "lanczos": (None, None, "Lanczos 2x"),
    "dd_lanczos": (None, "gauss", "de-dither + Lanczos 2x"),
    "esrgan_x4plus": ("esrgan_x4plus", None, "Real-ESRGAN x4plus"),
    "dd_esrgan_x4plus": ("esrgan_x4plus", "gauss", "de-dither + Real-ESRGAN x4plus"),
    "esrgan_x2plus": ("esrgan_x2plus", None, "Real-ESRGAN x2plus (native 2x)"),
    "ultrasharp": ("ultrasharp", None, "4x-UltraSharp"),
    "dd_ultrasharp": ("ultrasharp", "gauss", "de-dither + 4x-UltraSharp"),
    "nomos8ksc": ("nomos8ksc", None, "4xNomos8kSC"),
    "siax": ("siax", None, "4x NMKD-Siax 200k"),
    "dd_siax": ("siax", "gauss", "de-dither + 4x NMKD-Siax"),
    "swinir_m_x2": ("swinir_m_x2", None, "SwinIR-M x2 real-SR GAN"),
    "esrgan_general_v3": ("esrgan_general_v3", None, "realesr-general-x4v3"),
}

# Post-processed: the model's output with its low frequencies (tone,
# colour, shadow level) put back to the original's.
POST = ("esrgan_x4plus", "ultrasharp", "nomos8ksc")
for _c in POST:
    CANDIDATES[_c + "_lfr"] = (None, None, CANDIDATES[_c][2] + " + tone restore")

_loaded = {}


def model(name, models):
    if name not in _loaded:
        import spandrel
        import torch
        m = spandrel.ModelLoader().load_from_file(os.path.join(models, MODELS[name]))
        m.to(torch.device("mps")).eval()
        _loaded[name] = m
    return _loaded[name]


def run_model(m, rgb, tile=384, overlap=24):
    """The model on an RGB image, in tiles with overlap; float result."""
    import torch
    h, w, _ = rgb.shape
    s = m.scale
    x = torch.from_numpy(rgb.astype(np.float32) / 255).permute(2, 0, 1)[None]
    out = np.zeros((h * s, w * s, 3), np.float32)
    weight = np.zeros((h * s, w * s, 1), np.float32)
    ys = list(range(0, max(h - tile, 0) + 1, tile - 2 * overlap)) or [0]
    xs = list(range(0, max(w - tile, 0) + 1, tile - 2 * overlap)) or [0]
    if ys[-1] + tile < h:
        ys.append(h - tile)
    if xs[-1] + tile < w:
        xs.append(w - tile)
    for ty in ys:
        for tx in xs:
            th, tw = min(tile, h - ty), min(tile, w - tx)
            # SwinIR wants sides that are multiples of its window.
            ph, pw = (-th) % 16, (-tw) % 16
            t = x[:, :, ty:ty + th, tx:tx + tw]
            if ph or pw:
                t = torch.nn.functional.pad(t, (0, pw, 0, ph), mode="replicate")
            with torch.no_grad():
                y = m(t.to("mps")).clamp(0, 1).cpu()[0].permute(1, 2, 0).numpy()
            y = y[:th * s, :tw * s]
            # Feathered weights so the tiles' seams vanish.
            wy = np.minimum(np.arange(th * s) + 1, np.arange(th * s)[::-1] + 1).astype(np.float32)
            wx = np.minimum(np.arange(tw * s) + 1, np.arange(tw * s)[::-1] + 1).astype(np.float32)
            wt = np.minimum(np.minimum.outer(wy, wx), overlap * s)[:, :, None]
            out[ty * s:(ty + th) * s, tx * s:(tx + tw) * s] += y * wt
            weight[ty * s:(ty + th) * s, tx * s:(tx + tw) * s] += wt
    return out / weight


def to2x(img_float, w, h):
    """A model's output, down to 2x: area filter, the gentlest on detail."""
    import cv2
    if img_float.shape[1] != 2 * w:
        img_float = cv2.resize(img_float, (2 * w, 2 * h), interpolation=cv2.INTER_AREA)
    return (img_float * 255).round().clip(0, 255).astype(np.uint8)


def upscale_rgb(cand, rgb, models):
    import cv2
    mname, dd, _ = CANDIDATES[cand]
    h, w, _ = rgb.shape
    if cand == "nearest":
        return cv2.resize(rgb, (2 * w, 2 * h), interpolation=cv2.INTER_NEAREST)
    src = dedither(rgb, dd) if dd else rgb
    if mname is None:
        return cv2.resize(src, (2 * w, 2 * h), interpolation=cv2.INTER_LANCZOS4)
    return to2x(run_model(model(mname, models), src), w, h)


def edge_extend(rgb, mask, rounds=12):
    """Fills the transparent pixels with the colours of the nearest opaque
    ones, so that the model sees no key colour at the outline."""
    import cv2
    img = rgb.astype(np.float32)
    known = (mask > 0).astype(np.float32)
    for _ in range(rounds):
        k = cv2.blur(known, (3, 3))
        s = cv2.blur(img * known[:, :, None], (3, 3))
        grow = (known == 0) & (k > 0)
        img[grow] = s[grow] / k[grow][:, None]
        known = np.maximum(known, grow.astype(np.float32))
    img[known == 0] = img[known > 0].mean(axis=0)
    return img.round().astype(np.uint8)


def upscale_sprite(cand, rgb, mask, models):
    """RGB on an edge-extended background; the mask by Lanczos, kept soft
    but pulled in a little (0.5 threshold, a 1 px ramp)."""
    import cv2
    h, w = mask.shape
    if cand == "nearest":
        up = upscale_rgb(cand, rgb, models)
        a = cv2.resize(mask, (2 * w, 2 * h), interpolation=cv2.INTER_NEAREST)
        return up, a
    up = upscale_rgb(cand, edge_extend(rgb, mask), models)
    a = cv2.resize(mask.astype(np.float32) / 255, (2 * w, 2 * h), interpolation=cv2.INTER_LANCZOS4)
    a = np.clip((a - 0.5) * 2 + 0.5, 0, 1)
    return up, (a * 255).round().astype(np.uint8)


def tone_restore(up, orig, sigma=1.5):
    """Adds the original's low frequencies back: the blurred original
    minus the blurred output (both at 1x), upscaled. Fixes the darkened
    shadows and colour drift of GAN models, keeps their detail."""
    import cv2
    h, w, _ = orig.shape
    u = up.astype(np.float32)
    down = cv2.resize(u, (w, h), interpolation=cv2.INTER_AREA)
    delta = cv2.GaussianBlur(orig.astype(np.float32), (0, 0), sigma) - cv2.GaussianBlur(down, (0, 0), sigma)
    delta = cv2.resize(delta, (2 * w, 2 * h), interpolation=cv2.INTER_CUBIC)
    return (u + delta).round().clip(0, 255).astype(np.uint8)


def cmd_post(args):
    src = os.path.join(args.out, "src")
    for c in POST:
        os.makedirs(os.path.join(args.out, "out", c + "_lfr"), exist_ok=True)
        for name in samples(args.out):
            img = np.array(Image.open(os.path.join(args.out, "out", c, name + ".png")))
            orig = np.array(Image.open(os.path.join(src, name + ".png")).convert("RGB"))
            sprite = img.shape[2] == 4
            if sprite:
                mask = np.array(Image.open(os.path.join(src, name + ".mask.png")))
                orig = edge_extend(orig, mask)
            rgb = tone_restore(img[:, :, :3], orig)
            out = np.dstack([rgb, img[:, :, 3]]) if sprite else rgb
            Image.fromarray(out).save(os.path.join(args.out, "out", c + "_lfr", name + ".png"))


def samples(work):
    src = os.path.join(work, "src")
    names = sorted(f[:-4] for f in os.listdir(src)
                   if f.endswith(".png") and f.count(".") == 1)
    return names


def cmd_run(args):
    import torch
    src = os.path.join(args.out, "src")
    names = samples(args.out)
    timing_path = os.path.join(args.out, "timing.json")
    timing = json.load(open(timing_path)) if os.path.exists(timing_path) else {}
    cands = args.only.split(",") if args.only else list(CANDIDATES)
    for cand in cands:
        os.makedirs(os.path.join(args.out, "out", cand), exist_ok=True)
        if CANDIDATES[cand][0]:
            model(CANDIDATES[cand][0], args.models)
            # Warm up MPS so the first sample's time is not the compile's.
            upscale_rgb(cand, np.zeros((64, 64, 3), np.uint8), args.models)
        mpx = secs = 0.0
        for name in names:
            rgb = np.array(Image.open(os.path.join(src, name + ".png")).convert("RGB"))
            mpath = os.path.join(src, name + ".mask.png")
            t = time.perf_counter()
            if os.path.exists(mpath):
                up, a = upscale_sprite(cand, rgb, np.array(Image.open(mpath)), args.models)
                if CANDIDATES[cand][0]:
                    torch.mps.synchronize()
                img = Image.fromarray(np.dstack([up, a]), "RGBA")
            else:
                img = Image.fromarray(upscale_rgb(cand, rgb, args.models))
                if CANDIDATES[cand][0]:
                    torch.mps.synchronize()
            dt = time.perf_counter() - t
            secs += dt
            mpx += rgb.shape[0] * rgb.shape[1] / 1e6
            img.save(os.path.join(args.out, "out", cand, name + ".png"))
        timing[cand] = {"seconds": round(secs, 2), "input_mpx": round(mpx, 3),
                        "s_per_input_mpx": round(secs / mpx, 2)}
        print("%-20s %6.1f s, %.2f s per input Mpx" % (cand, secs, secs / mpx), flush=True)
        json.dump(timing, open(timing_path, "w"), indent=1)

# ---------------------------------------------------------------------------
# Sheets.


def font(size):
    for f in ("/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Helvetica.ttc"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def labelled(img, text, size=22):
    bar = size + 12
    out = Image.new("RGB", (img.width, img.height + bar), (30, 30, 30))
    out.paste(img.convert("RGB"), (0, bar))
    ImageDraw.Draw(out).text((6, 5), text, fill=(240, 240, 240), font=font(size))
    return out


def grid(tiles, cols, gap=6, bg=(60, 60, 60)):
    w = max(t.width for t in tiles)
    h = max(t.height for t in tiles)
    rows = (len(tiles) + cols - 1) // cols
    out = Image.new("RGB", (cols * w + (cols + 1) * gap, rows * h + (rows + 1) * gap), bg)
    for i, t in enumerate(tiles):
        out.paste(t, (gap + (i % cols) * (w + gap), gap + (i // cols) * (h + gap)))
    return out


# Crops in 1x coordinates (x, y, w, h), shown at 2x, 1:1 with the output.
CROPS = {
    "tower_bg": [("statue", 660, 0, 160, 120), ("roof tiles", 450, 330, 160, 120),
                 ("stairs and rail", 820, 240, 160, 120), ("brazier and pipes", 935, 560, 160, 120),
                 ("dark wall gradient", 260, 760, 160, 120), ("stained glass", 20, 0, 160, 120)],
    "vcr": [("buttons", 250, 330, 160, 120), ("metal and rust", 480, 160, 160, 120),
            ("dark screen gradient", 250, 120, 160, 120), ("wood", 20, 360, 160, 120)],
    "credits": [("faces", 30, 130, 160, 120), ("radio dial text", 410, 270, 160, 120),
                ("wood and grille", 330, 60, 160, 120), ("dark wood", 230, 360, 160, 120)],
    "title": [("angel", 240, 100, 160, 120), ("dark railings", 20, 250, 160, 120)],
}

ORDER = list(CANDIDATES)


def cmd_sheets(args):
    work = args.out
    sheets = os.path.join(work, "sheets")
    os.makedirs(sheets, exist_ok=True)
    cands = [c for c in ORDER if os.path.isdir(os.path.join(work, "out", c))]
    names = samples(work)
    for name in [n for n in names if not n.startswith("max_walk")]:
        imgs = {c: Image.open(os.path.join(work, "out", c, name + ".png")) for c in cands}
        # Full images, at half size so a sheet stays readable (the 2x
        # output then shows at 1x: compare detail in the crop sheets).
        full = [labelled(imgs[c].resize((imgs[c].width // 2, imgs[c].height // 2), Image.LANCZOS),
                         CANDIDATES[c][2]) for c in cands]
        grid(full, 4).save(os.path.join(sheets, name + "_full.png"))
        for k, (what, x, y, w, h) in enumerate(CROPS.get(name, [])):
            tiles = [labelled(imgs[c].crop((2 * x, 2 * y, 2 * (x + w), 2 * (y + h))),
                              CANDIDATES[c][2], 16) for c in cands]
            g = grid(tiles, 5)
            g = labelled(g, "%s: %s, 1:1 crops of the 2x output (x %d, y %d at 1x)" % (name, what, x, y), 24)
            g.save(os.path.join(sheets, "%s_crop%d_%s.png" % (name, k, what.split()[0].replace("/", ""))))
    walk_sheets(work, cands, sheets)


def composite(rgba, bg):
    a = rgba[:, :, 3:4].astype(np.float32) / 255
    return (rgba[:, :, :3] * a + np.array(bg, np.float32) * (1 - a)).round().astype(np.uint8)


def walk_sheets(work, cands, sheets):
    import cv2
    walk = sorted(n for n in samples(work) if n.startswith("max_walk"))
    if not walk:
        return
    src = os.path.join(work, "src")
    idx = [np.array(Image.open(os.path.join(src, n + ".idx.png"))) for n in walk]
    flicker = {}
    rows_dark, rows_light, gif_frames = [], [], {}
    # Rows Max is in: a stray pixel high in one frame would waste the rest.
    rows = np.nonzero((np.sum([i != 0 for i in idx], axis=0)).sum(axis=1) >= 3)[0]
    top, bottom = 2 * max(rows[0] - 2, 0), 2 * (rows[-1] + 3)
    for c in cands:
        frames = [np.array(Image.open(os.path.join(work, "out", c, n + ".png")))[top:bottom] for n in walk]
        # Flicker: over pixels whose source index is the same, opaque, in
        # two consecutive frames (the parts that do not move), the mean
        # change of the output. The source itself has 0 there.
        diffs = []
        for i in range(len(frames) - 1):
            same = (idx[i] == idx[i + 1]) & (idx[i] != 0)
            same2 = np.kron(same, np.ones((2, 2), bool))[top:bottom]
            # Keep a 1 px margin inside: the neighbours changed too.
            same2 = cv2.erode(same2.astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
            d = np.abs(frames[i][:, :, :3].astype(np.float32) - frames[i + 1][:, :, :3]).mean(axis=2)
            diffs.append(d[same2])
        flicker[c] = round(float(np.concatenate(diffs).mean()), 2)
        dark = [composite(f, (24, 24, 24)) for f in frames]
        light = [composite(f, (200, 200, 190)) for f in frames]
        rows_dark.append(labelled(Image.fromarray(np.hstack(dark)), "%s  (flicker %.2f)" % (
            CANDIDATES[c][2], flicker[c]), 18))
        rows_light.append(labelled(Image.fromarray(np.hstack(light)), CANDIDATES[c][2], 18))
        gif_frames[c] = [Image.fromarray(np.vstack([d, l])) for d, l in zip(dark, light)]
    grid(rows_dark, 1).save(os.path.join(sheets, "max_walk_strip_dark.png"))
    zoom = []
    for c in cands:
        z = Image.fromarray(np.hstack([np.array(gif_frames[c][i]) for i in (0, 3, 6)]))
        z = z.resize((2 * z.width, 2 * z.height), Image.NEAREST)
        zoom.append(labelled(z, "%s (frames 0, 3, 6; shown 2x)" % CANDIDATES[c][2], 16))
    grid(zoom, 4).save(os.path.join(sheets, "max_walk_zoom.png"))
    grid(rows_light, 1).save(os.path.join(sheets, "max_walk_strip_light.png"))
    # One GIF with every candidate side by side, labelled.
    tiles_per_frame = []
    for i in range(len(walk)):
        tiles = [labelled(gif_frames[c][i], c, 12) for c in cands]
        tiles_per_frame.append(grid(tiles, len(cands)))
    big = [t.resize((t.width * 2, t.height * 2), Image.NEAREST) for t in tiles_per_frame]
    big[0].save(os.path.join(sheets, "max_walk.gif"), save_all=True, append_images=big[1:],
                duration=90, loop=0)
    json.dump(flicker, open(os.path.join(work, "flicker.json"), "w"), indent=1)
    print("flicker:", flicker)


# ---------------------------------------------------------------------------
# Movies. The game's are 640 x 160, shown with each line doubled (2:1).

def movie_rgb(folder, f):
    idx = np.array(Image.open(os.path.join(folder, "%05d.pgm" % f)))
    pal = np.frombuffer(open(os.path.join(folder, "%05d.pal" % f), "rb").read(), np.uint8).reshape(256, 3)
    return idx, pal[idx]


def stretch(rgb):
    """640 x 160 to 640 x 320, smooth in y only, so the models see square
    pixels (line doubling would give them stair steps to keep)."""
    import cv2
    h, w, _ = rgb.shape
    return cv2.resize(rgb, (w, 2 * h), interpolation=cv2.INTER_LANCZOS4)


def realbasicvsr(path):
    """RealBasicVSR (Chan et al. 2022, Apache 2.0), written here from its
    paper's structure: a cleaning module run up to 3 times, then BasicVSR
    (SPyNet flow, backward and forward propagation, 4x pixel shuffle).
    The weights are the authors' (MMEditing), converted to a plain state
    dict by a reader that runs no pickled code."""
    import re
    import torch
    import torch.nn as nn
    import torch.nn.functional as F

    sd = torch.load(path, map_location="cpu", weights_only=True)
    sd = {k[len("generator."):]: v for k, v in sd.items()}

    def blocks(prefix):
        return 1 + max(int(m.group(1)) for k in sd for m in [re.match(prefix + r"\.main\.2\.(\d+)\.", k)] if m)

    class ResBlock(nn.Module):
        def __init__(self, c):
            super().__init__()
            self.conv1 = nn.Conv2d(c, c, 3, 1, 1)
            self.conv2 = nn.Conv2d(c, c, 3, 1, 1)

        def forward(self, x):
            return x + self.conv2(F.relu(self.conv1(x)))

    class ResBlocks(nn.Module):
        def __init__(self, cin, c, n):
            super().__init__()
            self.main = nn.Sequential(nn.Conv2d(cin, c, 3, 1, 1), nn.LeakyReLU(0.1),
                                      nn.Sequential(*[ResBlock(c) for _ in range(n)]))

        def forward(self, x):
            return self.main(x)

    def warp(x, flow, padding="zeros"):
        n, _, h, w = x.shape
        gy, gx = torch.meshgrid(torch.arange(h, device=x.device), torch.arange(w, device=x.device), indexing="ij")
        g = torch.stack((gx, gy), 2).float()[None] + flow
        gx = 2 * g[..., 0] / max(w - 1, 1) - 1
        gy = 2 * g[..., 1] / max(h - 1, 1) - 1
        return F.grid_sample(x, torch.stack((gx, gy), 3), "bilinear", padding, align_corners=True)

    class ConvModule(nn.Module):
        def __init__(self, cin, cout, act):
            super().__init__()
            self.conv = nn.Conv2d(cin, cout, 7, 1, 3)
            self.act = act

        def forward(self, x):
            x = self.conv(x)
            return F.relu(x) if self.act else x

    class Basic(nn.Module):
        def __init__(self):
            super().__init__()
            self.basic_module = nn.Sequential(ConvModule(8, 32, 1), ConvModule(32, 64, 1), ConvModule(64, 32, 1),
                                              ConvModule(32, 16, 1), ConvModule(16, 2, 0))

        def forward(self, x):
            return self.basic_module(x)

    class SPyNet(nn.Module):
        def __init__(self):
            super().__init__()
            self.basic_module = nn.ModuleList([Basic() for _ in range(6)])
            self.register_buffer("mean", torch.zeros(1, 3, 1, 1))
            self.register_buffer("std", torch.ones(1, 3, 1, 1))

        def flow(self, ref, supp):
            n, _, h, w = ref.shape
            ref = [(ref - self.mean) / self.std]
            supp = [(supp - self.mean) / self.std]
            for _ in range(5):
                ref.append(F.avg_pool2d(ref[-1], 2, 2, count_include_pad=False))
                supp.append(F.avg_pool2d(supp[-1], 2, 2, count_include_pad=False))
            ref, supp = ref[::-1], supp[::-1]
            flow = ref[0].new_zeros(n, 2, h // 32, w // 32)
            for lv in range(len(ref)):
                up = flow if lv == 0 else F.interpolate(flow, scale_factor=2, mode="bilinear", align_corners=True) * 2
                flow = up + self.basic_module[lv](torch.cat(
                    [ref[lv], warp(supp[lv], up.permute(0, 2, 3, 1), "border"), up], 1))
            return flow

        def forward(self, ref, supp):
            h, w = ref.shape[2:]
            hu, wu = (h + 31) // 32 * 32, (w + 31) // 32 * 32
            ref = F.interpolate(ref, (hu, wu), mode="bilinear", align_corners=False)
            supp = F.interpolate(supp, (hu, wu), mode="bilinear", align_corners=False)
            flow = F.interpolate(self.flow(ref, supp), (h, w), mode="bilinear", align_corners=False)
            flow[:, 0] *= w / wu
            flow[:, 1] *= h / hu
            return flow

    class Shuffle(nn.Module):
        def __init__(self, cin, cout):
            super().__init__()
            self.upsample_conv = nn.Conv2d(cin, cout * 4, 3, 1, 1)

        def forward(self, x):
            return F.pixel_shuffle(self.upsample_conv(x), 2)

    class BasicVSR(nn.Module):
        def __init__(self, c, n):
            super().__init__()
            self.spynet = SPyNet()
            self.backward_resblocks = ResBlocks(c + 3, c, n)
            self.forward_resblocks = ResBlocks(c + 3, c, n)
            self.fusion = nn.Conv2d(2 * c, c, 1)
            self.upsample1 = Shuffle(c, c)
            self.upsample2 = Shuffle(c, 64)
            self.conv_hr = nn.Conv2d(64, 64, 3, 1, 1)
            self.conv_last = nn.Conv2d(64, 3, 3, 1, 1)

        def forward(self, lrs, emit):
            t, c, h, w = lrs.shape
            back = self.spynet(lrs[:-1], lrs[1:])       # flow from frame i to i + 1
            fwd = self.spynet(lrs[1:], lrs[:-1])
            feats = [None] * t
            prop = lrs.new_zeros(1, 64, h, w)
            for i in range(t - 1, -1, -1):
                if i < t - 1:
                    prop = warp(prop, back[i:i + 1].permute(0, 2, 3, 1))
                prop = self.backward_resblocks(torch.cat([lrs[i:i + 1], prop], 1))
                feats[i] = prop
            prop = lrs.new_zeros(1, 64, h, w)
            lrelu = nn.functional.leaky_relu
            for i in range(t):
                if i > 0:
                    prop = warp(prop, fwd[i - 1:i].permute(0, 2, 3, 1))
                prop = self.forward_resblocks(torch.cat([lrs[i:i + 1], prop], 1))
                out = lrelu(self.fusion(torch.cat([feats[i], prop], 1)), 0.1)
                out = lrelu(self.upsample1(out), 0.1)
                out = lrelu(self.upsample2(out), 0.1)
                out = lrelu(self.conv_hr(out), 0.1)
                out = self.conv_last(out) + F.interpolate(lrs[i:i + 1], scale_factor=4, mode="bilinear",
                                                          align_corners=False)
                feats[i] = None
                emit(i, out)

    class Net(nn.Module):
        def __init__(self):
            super().__init__()
            c = 64
            self.image_cleaning = nn.Sequential(ResBlocks(3, c, blocks(r"image_cleaning\.0")), nn.Conv2d(c, 3, 3, 1, 1))
            self.basicvsr = BasicVSR(c, blocks(r"basicvsr\.backward_resblocks"))

        def forward(self, lqs, emit):
            for _ in range(3):
                res = torch.cat([self.image_cleaning(lqs[i:i + 8]) for i in range(0, len(lqs), 8)])
                lqs = lqs + res
                if res.abs().mean() < 1.0:      # dynamic_refine_thres 255 / 255: one pass
                    break
            self.basicvsr(lqs, emit)

    net = Net()
    net.load_state_dict(sd)
    return net.eval()


MOVIE_CANDIDATES = {
    "nearest": "original, lines doubled, 2x nearest",
    "lanczos": "Lanczos 2x",
    "esrgan_x4plus": "Real-ESRGAN x4plus, per frame",
    "dd_esrgan_x4plus": "de-block + Real-ESRGAN x4plus, per frame",
    "ultrasharp": "4x-UltraSharp, per frame",
    "siax": "4x NMKD-Siax, per frame",
    "animevideov3": "realesr-animevideov3, per frame",
    "realbasicvsr": "RealBasicVSR (temporal)",
    "dd_realbasicvsr": "de-block + RealBasicVSR (temporal)",
    "esrgan_x4plus_lfr": "Real-ESRGAN x4plus + tone restore",
    "realbasicvsr_lfr": "RealBasicVSR + tone restore",
}


def cmd_movie(args):
    import cv2
    import torch
    work = os.path.join(args.out, "movie")
    first, count = args.first, args.count
    srcdir = os.path.join(work, "src")
    os.makedirs(srcdir, exist_ok=True)
    frames = []
    for f in range(first, first + count):
        idx, rgb = movie_rgb(args.frames, f)
        Image.fromarray(rgb).save(os.path.join(srcdir, "%05d.png" % f))
        frames.append(stretch(rgb))
    h, w, _ = frames[0].shape
    timing_path = os.path.join(work, "timing.json")
    timing = json.load(open(timing_path)) if os.path.exists(timing_path) else {}
    cands = args.only.split(",") if args.only else list(MOVIE_CANDIDATES)
    for cand in cands:
        out = os.path.join(work, "out", cand)
        os.makedirs(out, exist_ok=True)
        dd = cand.startswith("dd_")
        base = cand[3:] if dd else cand
        src = [dedither(fr, "deblock") if dd else fr for fr in frames]
        t = time.perf_counter()
        if cand.endswith("_lfr"):
            prev = os.path.join(work, "out", cand[:-4])
            res = [tone_restore(np.array(Image.open(os.path.join(prev, "%05d.png" % (first + i)))), frames[i])
                   for i in range(count)]
        elif base == "nearest":
            res = [cv2.resize(cv2.resize(movie_rgb(args.frames, f)[1], (w, h), interpolation=cv2.INTER_NEAREST),
                              (2 * w, 2 * h), interpolation=cv2.INTER_NEAREST) for f in range(first, first + count)]
        elif base == "lanczos":
            res = [cv2.resize(fr, (2 * w, 2 * h), interpolation=cv2.INTER_LANCZOS4) for fr in src]
        elif base == "realbasicvsr":
            net = realbasicvsr(os.path.join(args.models, "RealBasicVSR_x4_generator.pt")).to("mps")
            res = [None] * count

            def emit(i, y):
                y = y.clamp(0, 1)[0].permute(1, 2, 0).cpu().numpy()
                res[i] = to2x(y, w, h)
            x = torch.from_numpy(np.stack(src).astype(np.float32) / 255).permute(0, 3, 1, 2).to("mps")
            t = time.perf_counter()
            with torch.no_grad():
                net(x, emit)
            torch.mps.synchronize()
        else:
            m = model(base, args.models)
            run_model(m, np.zeros((64, 64, 3), np.uint8))
            t = time.perf_counter()
            res = [to2x(run_model(m, fr, tile=704), w, h) for fr in src]
            torch.mps.synchronize()
        dt = time.perf_counter() - t
        for i, r in enumerate(res):
            Image.fromarray(r).save(os.path.join(out, "%05d.png" % (first + i)))
        timing[cand] = {"seconds": round(dt, 2), "frames": count, "s_per_frame": round(dt / count, 3)}
        print("%-18s %.1f s, %.3f s a frame" % (cand, dt, dt / count), flush=True)
        json.dump(timing, open(timing_path, "w"), indent=1)


MOVIE_CROPS = [("face", 400, 50, 160, 100), ("comic cover", 350, 160, 160, 100),
               ("curtain and scratches", 0, 20, 160, 100), ("bedspread", 190, 210, 160, 100)]


def cmd_movie_sheets(args):
    import cv2
    work = os.path.join(args.out, "movie")
    sheets = os.path.join(args.out, "sheets")
    os.makedirs(sheets, exist_ok=True)
    cands = [c for c in MOVIE_CANDIDATES if os.path.isdir(os.path.join(work, "out", c))]
    first, count = args.first, args.count
    nums = list(range(first, first + count))
    # Static parts: source pixels (in the 640 x 320 view) equal in two
    # consecutive frames, eroded; the flicker is the output's mean change
    # there.
    src = [stretch(np.array(Image.open(os.path.join(work, "src", "%05d.png" % f)))) for f in nums]
    flicker = {}
    outs = {}
    for c in cands:
        outs[c] = [np.array(Image.open(os.path.join(work, "out", c, "%05d.png" % f))) for f in nums]
        diffs = []
        for i in range(count - 1):
            same = (np.abs(src[i].astype(int) - src[i + 1]).max(axis=2) == 0).astype(np.uint8)
            same = cv2.erode(same, np.ones((3, 3), np.uint8))
            same2 = np.kron(same, np.ones((2, 2), np.uint8)).astype(bool)
            d = np.abs(outs[c][i].astype(np.float32) - outs[c][i + 1]).mean(axis=2)
            diffs.append(d[same2])
        flicker[c] = round(float(np.concatenate(diffs).mean()), 2)
    json.dump(flicker, open(os.path.join(work, "flicker.json"), "w"), indent=1)
    print("movie flicker:", flicker)
    for k in (0, count // 2, count - 1):
        tiles = [labelled(Image.fromarray(outs[c][k]).resize((640, 320), Image.LANCZOS),
                          "%s (flicker %.2f)" % (MOVIE_CANDIDATES[c], flicker[c]), 16) for c in cands]
        grid(tiles, 3).save(os.path.join(sheets, "movie_frame%05d_full.png" % nums[k]))
        for j, (what, x, y, cw, ch) in enumerate(MOVIE_CROPS):
            tiles = [labelled(Image.fromarray(outs[c][k][2 * y:2 * (y + ch), 2 * x:2 * (x + cw)]),
                              MOVIE_CANDIDATES[c], 14) for c in cands]
            labelled(grid(tiles, 5), "movie frame %d: %s, 1:1 crops of the 1280 x 640 output" % (nums[k], what),
                     20).save(os.path.join(sheets, "movie_frame%05d_crop%d_%s.png" % (nums[k], j, what.split()[0])))
    # A GIF of a crop (the face), every candidate side by side, 1:1.
    what, x, y, cw, ch = MOVIE_CROPS[0]
    gif = []
    for i in range(count):
        tiles = [labelled(Image.fromarray(outs[c][i][2 * y:2 * (y + ch), 2 * x:2 * (x + cw)]), c, 12) for c in cands]
        gif.append(grid(tiles, 5))
    gif[0].save(os.path.join(sheets, "movie_face.gif"), save_all=True, append_images=gif[1:], duration=67, loop=0)
    # A strip of 6 consecutive frames of the face, a row per candidate.
    rows = [labelled(Image.fromarray(np.hstack([outs[c][i][2 * y:2 * (y + ch), 2 * x:2 * (x + cw)]
                                                for i in range(30, 36)])), MOVIE_CANDIDATES[c], 14) for c in cands]
    grid(rows, 1).save(os.path.join(sheets, "movie_face_strip.png"))
    # And the whole frame, original and two picks, at half size.
    pick = [c for c in ("nearest", "esrgan_x4plus_lfr", "realbasicvsr_lfr", "ultrasharp") if c in cands]
    gif = []
    for i in range(count):
        tiles = [labelled(Image.fromarray(outs[c][i]).resize((640, 320), Image.LANCZOS), c, 12) for c in pick]
        gif.append(grid(tiles, 2))
    gif[0].save(os.path.join(sheets, "movie_full.gif"), save_all=True, append_images=gif[1:], duration=67, loop=0)


def main():
    global DATA
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("command", choices=("export", "run", "sheets", "count", "movie", "movie-sheets", "post"))
    p.add_argument("--data", default="data")
    p.add_argument("--shots")
    p.add_argument("--models")
    p.add_argument("--out")
    p.add_argument("--only")
    p.add_argument("--frames", help="folder of sanitarium --movie-frames")
    p.add_argument("--first", type=int, default=0)
    p.add_argument("--count", type=int, default=75)
    args = p.parse_args()
    DATA = args.data
    {"export": cmd_export, "run": cmd_run, "sheets": cmd_sheets, "count": cmd_count,
     "movie": cmd_movie, "post": cmd_post, "movie-sheets": cmd_movie_sheets}[args.command](args)


if __name__ == "__main__":
    main()
