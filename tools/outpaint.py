#!/usr/bin/env python3
"""Outpaint the sides of the fixed 640 x 480 screens with a local model.

Usage (from the repository root, with the outpainting venv):

    .venv-outpaint/bin/python tools/outpaint.py SHOTS [options] [ID_FRAME ...]

    SHOTS      the folder `./sanitarium --extension-shots=SHOTS` wrote
               (<id>_<frame>.ppm, .pal and screens.txt)
    ID_FRAME   only these screens, e.g. 80110000_0 (default: all)

Options:
    --seed=N       first seed (default 1); a screen's PROMPTS entry can
                   give its own
    --steps=N      denoising steps (default 40)
    --guidance=G   classifier-free guidance (default 6.0)
    --strength=S   how much SDXL redraws the LaMa fill, 0 .. 1 (default
                   0.7; 0 keeps the LaMa fill); PROMPTS can give its own
    --candidates=N seeds tried a side, the one with the cleanest join kept
                   (default 1)
    --grain=K      scale of the grain target (default 1)
    --model=REPO   Hugging Face repo of an SDXL inpainting model
                   (default diffusers/stable-diffusion-xl-1.0-inpainting-0.1)
    --out=DIR      write the art there instead of SHOTS (to compare settings)
    --dry          analyse only: the band and which sides are flat

It writes, for each screen, SHOTS/<id>_<frame>.art.ppm (854 x 480, the
original middle unchanged, the new sides in the image's own colours)
and SHOTS/<id>_<frame>.art.txt (the record: models, seeds, strength,
steps, guidance, prompts, scale, post-processing and the join numbers)
that `tools/extension_pack.py generate` reads. Then:

    tools/extension_pack.py generate SHOTS data/Extension.pak

The method (docs/widescreen.md, "Outpainting with a local model"):

1. Sides whose original edge is flat (one colour, or black), or whose
   picture has a black frame of its own, take that colour: the menu's
   black border, the credits' plain background, the binoculars' mask,
   the scene 13 title. Nothing is invented where the image fades out.
2. Otherwise each side is outpainted on its own, on the band of rows the
   picture fills (the titles' black bars go on in black): LaMa fills the
   strip at 1x, then the SDXL inpainting model redraws it at 2x from that
   fill (img2img strength), on a crop of about a megapixel, the mask
   covering only the strip.
3. The strip is scaled down to 107 px (Lanczos), takes the hue of the
   original's side (and is kept from being much brighter), its tone is
   corrected towards the original's edge row by row (fading over the
   inner columns), noise is added only if needed to match the grain of
   the original's edge, then it is dithered (Floyd-Steinberg) to the
   colours the image itself uses.
4. The join is measured: the mean absolute difference between columns
   106 and 107 (and 746 and 747) against that between neighbouring
   columns in the original near its edges.

No image leaves the computer: the model runs locally (MPS, CUDA or
CPU); its weights are downloaded once from Hugging Face.
"""

import os
import sys
import time

import numpy as np
from PIL import Image

BASE_WIDTH = 640
BASE_HEIGHT = 480
SIDE = 107                  # 16:9 strip; 16:10 shows its inner 64
SCALE = 2                   # generation scale
PIXELS = 1.05e6             # target canvas area at the generation scale
LATENT = 8                  # the model's latent grid, in pixels
BAND_LEVEL = 12             # a row brighter than this is picture, not bar
FLAT_LEVEL = 16             # an edge never brighter than this is black
FRAME_COLUMNS = 2           # a picture framed by this many black columns
FRAME_LEVEL = 4             # ... no brighter than this keeps black sides
CHROMA_COLUMNS = 107        # the original's columns whose hue the strip takes
BRIGHT_RATIO = 1.2          # the strip's mean light: at most this times
BRIGHT_SLACK = 4            # ... the original side's, plus this
STRETCH_HOLD = 0.6          # share of a stretch that keeps the edge whole
NEAR_JOIN = 12              # strip columns checked for edges along the join
TONE_ROWS = 9               # row smoothing of the tone correction
TONE_REACH = 40             # columns over which the tone correction fades
GRAIN_COLUMNS = 24          # columns either side of the join for grain
GRAIN_STEPS = (0, 1, 2, 3, 4, 6)  # noise tried (RGB units) before the dither
DEFAULT_MODEL = "diffusers/stable-diffusion-xl-1.0-inpainting-0.1"

STYLE = ("1990s pre-rendered 3D adventure game background, dark, painterly, "
         "detailed, film grain, continuous scene")
NEGATIVE = ("text, letters, words, watermark, signature, logo, frame, border, "
            "people, person, faces, face, eyes, blur, blurry, seam, split screen, "
            "panel, collage, mirror, symmetric, repetition, bright colours, cartoon")

# A short description of each screen, from looking at it. Optional:
# "negative" (added to NEGATIVE), "seed" (one, or (left, right): the
# seeds kept after looking at the candidates), "strength", "stretch"
# (columns of the edge carried into the layout, for lines that cross
# it), "reach" (columns of the tone match, TONE_REACH), and "left" /
# "right" dicts of the same keys for one side.
PROMPTS = {
    "80010021_0": dict(seed=(1, 1), prompt="dim 1950s room at night, dark brown wall in shadow, "
                       "old polished wooden table top in warm golden lamp light"),
    "800500CC_0": dict(seed=(2, 1), prompt="sepia film still, dark balcony with a stone balustrade, "
                       "hazy light rays, deep shadows, vignette",
                       negative="hooded figure, statue, silhouette"),
    "8005009A_0": dict(seed=(3, 1), prompt="old 1950s television monitors in a dark metal console, "
                       "worn wooden desk, dark room, dim light"),
    "800602A5_0": dict(seed=(2, 3), prompt="sepia film still, dark ruined town at dusk, wooden fences "
                       "and dead trees against a cloudy glowing sky, vignette"),
    "80060269_0": dict(seed=(1, 2), prompt="top view of rough speckled grey aggregate "
                       "concrete pavement, many small sharp pebbles, fine cracks, dirt, "
                       "highly detailed gritty texture", strength=0.8, stretch=24, reach=107,
                       negative="curb, wall, stripe, border, shadow, chalk box, new objects, smooth",
                       right=dict(prompt="top view of dark grey concrete pavement with "
                                  "cracks, dirt, highly detailed gritty texture", strength=0.6,
                                  reach=TONE_REACH,
                                  negative="curb, wall, stripe, border, chalk, box, moss, "
                                  "new objects, smooth")),
    "80060276_0": dict(seed=(2, 3), prompt="close-up of weathered wooden boards with faded "
                       "coloured chalk drawings, a black rubber hose, a messy "
                       "dark attic floor behind"),
    "80070190_0": dict(seed=(1, 2), prompt="sepia film still, dark old stone house with arched "
                       "windows, shadowy garden, vignette"),
    "80070164_0": dict(seed=(3, 2), left=dict(prompt="the edge of an old yellowed paper sheet "
                                 "pinned on a grey plastered wall, faint pencil lines, "
                                 "dim light", strength=0.95,
                                 negative="handwriting, letters, smeared lines, streaks"),
                       right=dict(prompt="plain grey plastered wall with stains and grime, "
                                  "a thin vertical metal pipe, dim light",
                                  negative="tank, cylinder, boiler, large object")),
    "800801BB_0": dict(seed=(1, 1), prompt="sepia night carnival, dark wooden shacks under a "
                       "cloudy moonlit sky, dark silhouettes, vignette"),
    "800900D3_0": dict(seed=(3, 1), prompt="sepia film still, dark gothic house with an iron "
                       "balcony, dark night sky, vignette"),
    "8009008B_0": dict(seed=(1, 3), prompt="giant rusty riveted steel machine, iron plates and "
                       "pipes, grey overcast sky, dramatic low angle"),
    "800900AA_0": dict(seed=(2, 1), prompt="dark brown wooden wall panelling in deep shadow beside "
                       "a wooden window frame, dark metal top bar, wooden bottom rail, "
                       "gloomy", negative="window, door, glass, panes, light"),
    "800900C2_0": dict(seed=(3, 1), prompt="dark brown wooden wall panelling in deep shadow beside "
                       "a wooden window frame, dark metal top bar, wooden bottom rail, "
                       "gloomy", negative="window, door, glass, panes, light"),
    "800900C3_0": dict(seed=(3, 1), prompt="dark brown wooden wall panelling in deep shadow beside "
                       "a wooden window frame, dark metal top bar, wooden bottom rail, "
                       "gloomy", negative="window, door, glass, panes, light"),
    "800A01BF_0": dict(seed=(3, 3), prompt="sepia film still, dark swirling smoky shadows, "
                       "grainy, vignette"),
    "800A0170_0": dict(seed=(3, 3), prompt="organic alien hive wall, purple tentacles and veins "
                       "over orange brown flesh, dark, slimy"),
    "800A0184_0": dict(seed=(1, 3), prompt="organic alien flesh, dark red brown tentacles and "
                       "veins, dark cavernous background"),
    "800B0158_0": dict(seed=(1, 2), prompt="sepia film still, blurred morgue, bare feet with toe "
                       "tags on a slab, dark tiled wall, vignette",
                       negative="new feet, light streak, flare"),
    "800B011A_0": dict(seed=(1, 3), prompt="dark blue scratched metal wall of a cell, vertical "
                       "dark ribbed metal pillars, very dark"),
    "800B0119_0": dict(seed=(1, 3), prompt="dark blue scratched metal wall of a cell, vertical "
                       "dark ribbed metal pillars, very dark"),
    "800B011F_0": dict(seed=(3, 3), prompt="blue grey riveted steel plates of a vault door, "
                       "rust stains, dim light, panels"),
    "800B012E_0": dict(seed=(2, 1), prompt="dark brushed steel machine casing, curved metal "
                       "plates, a teal metal rail, dark shadows",
                       negative="symbols, icons"),
    "800C01C0_0": dict(seed=(1, 3), prompt="sepia film still, jungle at dusk, dark tropical trees "
                       "and palm leaves against a cloudy sky, vignette"),
    "800C01A2_0": dict(seed=(2, 2), prompt="rough rusty orange and grey stone wall, a plain "
                       "carved stone pillar, old water below", strength=0.55,
                       negative="glyphs, symbols, carvings, engraved panels, figures, "
                       "arrow, spear, fish, sun"),
    "800D01A6_0": dict(prompt="sepia film still, darkness, the edge of a clown's "
                       "ruff collar fading into black shadow, vignette"),
    "800E0120_0": dict(seed=(3, 2), prompt="low angle view of a carved dark wooden grandfather "
                       "clock in a warm dim room, plaster wall, orange light"),
    "800F00AC_0": dict(seed=(1, 1), prompt="sepia film still, dark rough cave rock wall, dim, "
                       "grainy, vignette"),
    "80100094_0": dict(seed=(3, 1), prompt="sepia film still, dark carved aztec stone wall, "
                       "deep shadows, vignette"),
    "8011006A_0": dict(seed=(1, 1), prompt="sepia film still, glowing pale smoke and ghostly "
                       "tendrils inside a dark bone tunnel, vignette"),
    "80110000_0": dict(seed=(1, 1), prompt="dark night, a dark blue stone wall with a few "
                       "dim doll heads, mossy dark earth, dim light", strength=0.65,
                       negative="tree, trunk, pole, post, cyan, teal, glow, bright, body, figure",
                       right=dict(prompt="dark night, dark blue stone wall and dark "
                                  "rocky earth, dim light", strength=0.4)),
}


def round_down(value, step):
    return int(value) // step * step


def load(shots, name):
    rgb = np.asarray(Image.open(os.path.join(shots, name + ".ppm")).convert("RGB"))
    if rgb.shape[1] != BASE_WIDTH + 2 * SIDE or rgb.shape[0] != BASE_HEIGHT:
        raise SystemExit("%s: %dx%d, not a 16:9 extension shot" % (name, rgb.shape[1], rgb.shape[0]))
    return rgb


def band_of(orig):
    rows = np.where(orig.max(axis=(1, 2)) > BAND_LEVEL)[0]
    if len(rows) == 0:
        return None
    return int(rows.min()), int(rows.max()) + 1


def used_colours(orig):
    return np.unique(orig.reshape(-1, 3), axis=0)


def side_kind(orig, band, left):
    """'flat' with its colour when the original's edge is flat or black,
    or when the picture is framed by black columns of its own (a strip
    beyond them would show the frame as a line)."""
    y0, y1 = band
    edge = orig[y0:y1, :4] if left else orig[y0:y1, -4:]
    frame = orig[y0:y1, :FRAME_COLUMNS] if left else orig[y0:y1, -FRAME_COLUMNS:]
    if edge.max() <= FLAT_LEVEL or frame.max() <= FRAME_LEVEL:
        source = edge if edge.max() <= FLAT_LEVEL else frame
        colours, counts = np.unique(source.reshape(-1, 3), axis=0, return_counts=True)
        return "flat", colours[counts.argmax()]
    return "paint", None


def join_score(img, left):
    """Lower is better: the step at the join and any edge running along
    it in the strip's first columns, against the original's own."""
    a = img.astype(np.float64)
    j = SIDE if left else SIDE + BASE_WIDTH
    inner = np.abs(np.diff(a[:, j:j + 32] if left else a[:, j - 32:j], axis=1)).mean() + 0.5
    step = np.abs(a[:, j - 1] - a[:, j]).mean() / inner
    near = a[:, j - NEAR_JOIN - 1:j] if left else a[:, j:j + NEAR_JOIN + 1]
    along = np.abs(np.diff(near, axis=1)).mean(axis=(0, 2)).max() / inner
    return step + 0.5 * max(0.0, along - 1.5)


def join_numbers(img):
    """Mean |col 106 - col 107| and |746 - 747|, and the original's own."""
    a = img.astype(np.float64)
    o0, o1 = SIDE, SIDE + BASE_WIDTH
    left = np.abs(a[:, o0 - 1] - a[:, o0]).mean()
    right = np.abs(a[:, o1 - 1] - a[:, o1]).mean()
    inner_l = np.abs(np.diff(a[:, o0:o0 + 32], axis=1)).mean()
    inner_r = np.abs(np.diff(a[:, o1 - 32:o1], axis=1)).mean()
    return left, right, inner_l, inner_r


# ---------------------------------------------------------------------
# post-processing (on the strip at 1x, float RGB)

def smooth_rows(values, radius):
    k = np.ones(2 * radius + 1) / (2 * radius + 1)
    pad = np.pad(values, ((radius, radius), (0, 0)), mode="edge")
    return np.stack([np.convolve(pad[:, c], k, mode="valid") for c in range(values.shape[1])], axis=1)


def to_ycc(a):
    y = a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114
    return y, a[..., 2] - y, a[..., 0] - y


def from_ycc(y, cb, cr):
    b = cb + y
    r = cr + y
    g = (y - 0.299 * r - 0.114 * b) / 0.587
    return np.stack([r, g, b], axis=-1)


def chroma_match(strip, orig_part):
    """Give the strip the mean hue of the original's side, and keep it
    from being much brighter than that side (a light patch draws the eye)."""
    y, cb, cr = to_ycc(strip)
    oy, ocb, ocr = to_ycc(orig_part)
    cap = oy.mean() * BRIGHT_RATIO + BRIGHT_SLACK
    if y.mean() > cap:
        k = cap / y.mean()
        y, cb, cr = y * k, cb * k, cr * k
    return from_ycc(y, cb - cb.mean() + ocb.mean(), cr - cr.mean() + ocr.mean())


def tone_match(strip, orig_edge, left, reach=TONE_REACH):
    """Shift the strip's low frequencies towards the original's edge."""
    gen_edge = strip[:, -4:].mean(axis=1) if left else strip[:, :4].mean(axis=1)
    want = orig_edge.mean(axis=1)
    delta = smooth_rows(want - gen_edge, TONE_ROWS)
    width = strip.shape[1]
    d = np.arange(width)[::-1] if left else np.arange(width)
    w = np.clip(1.0 - d / float(reach), 0.0, 1.0) ** 1.5
    return strip + delta[:, None, :] * w[None, :, None]


def high_pass(a):
    b = a.copy()
    for axis in (0, 1):
        b = (np.roll(b, 1, axis) + 2 * b + np.roll(b, -1, axis)) / 4.0
    return a - b


def grain(a):
    """Robust grain level: the MAD of the luminance's high frequencies."""
    lum = a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114
    h = high_pass(lum)[2:-2, 2:-2]
    return 1.4826 * np.median(np.abs(h - np.median(h)))


def dither(strip, colours):
    """Floyd-Steinberg (Pillow's) to the image's own colours."""
    pal = Image.new("P", (1, 1))
    flat = colours.astype(np.uint8).reshape(-1).tolist()
    pal.putpalette(flat + flat[:3] * (256 - len(colours)))
    img = Image.fromarray(np.clip(strip + 0.5, 0, 255).astype(np.uint8))
    q = img.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG)
    return colours[np.minimum(np.asarray(q), len(colours) - 1)].astype(np.uint8)


# ---------------------------------------------------------------------
# generation

LAMA = ("fashn-ai/LaMa", "big-lama.pt")


class Painter:
    """LaMa lays out the strip, the SDXL inpainting model redraws it."""

    def __init__(self, model, strength):
        import torch
        from diffusers import AutoPipelineForInpainting
        from huggingface_hub import hf_hub_download
        import torch.jit._serialization as script
        self.torch = torch
        device = "mps" if torch.backends.mps.is_available() else (
            "cuda" if torch.cuda.is_available() else "cpu")
        dtype = torch.float32 if device == "cpu" else torch.float16
        self.lama = script.load(hf_hub_download(*LAMA), map_location="cpu").eval()
        self.pipe = None
        if strength > 0:
            self.pipe = AutoPipelineForInpainting.from_pretrained(model, torch_dtype=dtype, variant="fp16")
            self.pipe.to(device)
            self.pipe.set_progress_bar_config(disable=True)
        self.model = model if strength > 0 else "no diffusion"
        self.strength = strength

    def layout(self, crop, mask):
        """LaMa at 1x: crop RGB uint8 (h, w, 3), mask bool (h, w)."""
        torch = self.torch
        h, w = mask.shape
        hp, wp = round_down(h + LATENT - 1, LATENT), round_down(w + LATENT - 1, LATENT)
        img = np.zeros((hp, wp, 3), np.float32)
        img[:h, :w] = crop / 255.0
        img[h:] = img[h - 1:h]
        m = np.zeros((hp, wp), np.float32)
        m[:h, :w] = mask
        m[h:] = m[h - 1:h]
        t = torch.from_numpy(img).permute(2, 0, 1)[None]
        tm = torch.from_numpy(m)[None, None]
        with torch.no_grad():
            out = self.lama(t * (1 - tm), tm)[0].permute(1, 2, 0).clamp(0, 1).numpy()
        out = (out[:h, :w] * 255 + 0.5).astype(np.uint8)
        return np.where(mask[:, :, None], out, crop)

    def paint(self, canvas, mask, prompt, negative, seed, steps, guidance, strength):
        if self.pipe is None or strength <= 0:
            return canvas
        g = self.torch.Generator(device="cpu").manual_seed(seed)
        return self.pipe(prompt=prompt, negative_prompt=negative, image=canvas, mask_image=mask,
                         width=canvas.width, height=canvas.height, strength=strength,
                         num_inference_steps=steps, guidance_scale=guidance, generator=g).images[0]


def side_canvas(rgb, band, left):
    """The crop around one side, its mask, and the sizes at 2x."""
    y0, y1 = band
    h2 = round_down((y1 - y0) * SCALE + LATENT - 1, LATENT)
    w2 = round_down(min(PIXELS / h2, (SIDE + BASE_WIDTH) * SCALE), LATENT * SCALE)
    w1 = w2 // SCALE
    x0 = 0 if left else rgb.shape[1] - w1
    crop = np.ascontiguousarray(rgb[y0:y1, x0:x0 + w1])
    mask = np.zeros(crop.shape[:2], bool)
    if left:
        mask[:, :SIDE] = True
    else:
        mask[:, w1 - SIDE:] = True
    new2 = round_down(SIDE * SCALE + LATENT - 1, LATENT)  # mask on the latent grid
    m2 = np.zeros((h2, w2), np.uint8)
    if left:
        m2[:, :new2] = 255
    else:
        m2[:, w2 - new2:] = 255
    return crop, mask, Image.fromarray(m2), w1, w2, h2


def stretch_edge(laid, crop, left, width):
    """Carry the original's edge column into the layout's first columns,
    fading out, so that lines crossing the edge go on for the model."""
    out = laid.astype(np.float64)
    edge = crop[:, SIDE] if left else crop[:, crop.shape[1] - SIDE - 1]
    for d in range(width):
        x = SIDE - 1 - d if left else crop.shape[1] - SIDE + d
        hold = STRETCH_HOLD * width
        w = 1.0 if d < hold else 1.0 - (d - hold) / float(width - hold)
        out[:, x] = w * edge + (1.0 - w) * out[:, x]
    return (out + 0.5).astype(np.uint8)


def outpaint_side(painter, rgb, band, left, prompt, negative, seed, steps, guidance, strength,
                  stretch=0):
    crop, mask, mask2, w1, w2, h2 = side_canvas(rgb, band, left)
    laid = painter.layout(crop, mask)
    if stretch:
        laid = stretch_edge(laid, crop, left, stretch)
    canvas = Image.fromarray(laid).resize((w2, h2), Image.LANCZOS)
    out = painter.paint(canvas, mask2, prompt, negative, seed, steps, guidance, strength)
    small = np.asarray(out.resize((w1, band[1] - band[0]), Image.LANCZOS)).astype(np.float64)
    return small[:, :SIDE] if left else small[:, w1 - SIDE:], out.size


def finish_side(strip, rgb, band, left, colours, rng, amount=1.0, reach=TONE_REACH):
    """Tone match, then dither to the image's colours with the grain of
    the original's edge: noise is added only if the dither alone is
    smoother than the original there."""
    y0, y1 = band
    o0, o1 = SIDE, SIDE + BASE_WIDTH
    orig = rgb[y0:y1].astype(np.float64)
    edge = orig[:, o0:o0 + 4] if left else orig[:, o1 - 4:o1]
    side = orig[:, o0:o0 + CHROMA_COLUMNS] if left else orig[:, o1 - CHROMA_COLUMNS:o1]
    strip = chroma_match(strip, side)
    strip = np.clip(tone_match(strip, edge, left, reach), 0, 255)
    part = orig[:, o0:o0 + GRAIN_COLUMNS] if left else orig[:, o1 - GRAIN_COLUMNS:o1]
    target = grain(part) * amount
    noise = rng.normal(0.0, 1.0, strip.shape[:2])[:, :, None]
    best = None
    for sigma in GRAIN_STEPS:
        done = dither(np.clip(strip + noise * sigma, 0, 255), colours)
        near = done[:, -GRAIN_COLUMNS:] if left else done[:, :GRAIN_COLUMNS]
        g = grain(near.astype(np.float64))
        if best is None or abs(g - target) < abs(best[1] - target):
            best = (done, g, sigma)
        if g >= target:
            break
    return best[0], (target, best[1], best[2])


def process(painter, shots, name, opts):
    rgb = load(shots, name)
    orig = rgb[:, SIDE:SIDE + BASE_WIDTH]
    colours = used_colours(orig)
    band = band_of(orig)
    art = rgb.copy()
    notes = []
    entry = PROMPTS.get(name, {})
    if band is None:
        flat = orig[0, 0]
        art[:, :SIDE] = flat
        art[:, SIDE + BASE_WIDTH:] = flat
        notes.append("flat: the image is one colour %s, the sides take it" % (tuple(int(c) for c in flat),))
    else:
        y0, y1 = band
        # rows outside the band (the titles' bars) continue their row's colour
        for y in list(range(0, y0)) + list(range(y1, BASE_HEIGHT)):
            art[y, :SIDE] = orig[y, 0]
            art[y, SIDE + BASE_WIDTH:] = orig[y, -1]
        if y0 > 0 or y1 < BASE_HEIGHT:
            notes.append("band rows %d-%d, bars continued" % (y0, y1 - 1))
        for left in (True, False):
            sl = slice(0, SIDE) if left else slice(SIDE + BASE_WIDTH, None)
            kind, colour = side_kind(orig, band, left)
            label = "left" if left else "right"
            if kind == "flat":
                art[y0:y1, sl] = colour
                notes.append("%s: edge flat or framed in %s, the side takes it" % (
                    label, tuple(int(c) for c in colour)))
                continue
            side = dict(entry)
            side.update(entry.get(label, {}))
            prompt = "%s, %s" % (side.get("prompt", "dark scene"), STYLE)
            negative = NEGATIVE + (", " + side["negative"] if side.get("negative") else "")
            seed = side.get("seed", opts["seed"])
            if isinstance(seed, (tuple, list)):  # (left, right)
                seed = seed[0 if left else 1]
            strength = side.get("strength", opts["strength"])
            best = None
            for k in range(opts["candidates"]):
                s = seed + k
                rng = np.random.default_rng(s)
                t = time.time()
                strip, size = outpaint_side(painter, rgb, band, left, prompt, negative, s,
                                            opts["steps"], opts["guidance"], strength,
                                            side.get("stretch", 0))
                done, grain = finish_side(strip, rgb, band, left, colours, rng, opts["grain"],
                                          side.get("reach", TONE_REACH))
                trial = art.copy()
                trial[y0:y1, sl] = done
                j = join_numbers(trial[y0:y1])
                score = join_score(trial[y0:y1], left)
                print("  %s seed %d: join %.2f (inner %.2f) score %.2f %.0f s" % (
                    label, s, j[0] if left else j[1], j[2] if left else j[3], score, time.time() - t))
                if best is None or score < best[0]:
                    best = (score, s, done, grain, size)
            _, s, done, grain, size = best
            art[y0:y1, sl] = done
            notes.append("%s: LaMa %s layout at 1x%s, then %s at %dx %dx%d, strength %.2f, steps %d, "
                         "guidance %.1f, seed %d, prompt \"%s\", negative \"%s\", grain %.1f "
                         "(original %.1f, noise %d)%s" % (
                             label, "/".join(LAMA),
                             " with the edge carried %d px" % side["stretch"] if side.get("stretch") else "",
                             painter.model, SCALE, size[0], size[1], strength,
                             opts["steps"], opts["guidance"], s, prompt, negative, grain[1], grain[0],
                             grain[2], ", tone reach %d px" % side["reach"] if "reach" in side else ""))
    j = join_numbers(art)
    record = ("outpainted (tools/outpaint.py); %s; post: Lanczos down to %d px, hue of the "
              "original's side (mean light at most %.1fx + %d), row tone match (%d rows, %d px reach), grain match, "
              "Floyd-Steinberg to the image's own %d colours; join L %.2f R %.2f (inner %.2f %.2f)" % (
                  "; ".join(notes), SIDE, BRIGHT_RATIO, BRIGHT_SLACK, TONE_ROWS, TONE_REACH, len(colours), j[0], j[1], j[2], j[3]))
    return art, record, j


def main(argv):
    opts = dict(seed=1, steps=40, guidance=6.0, strength=0.7, candidates=1, model=DEFAULT_MODEL, dry=False, out=None, grain=1.0)
    names = []
    if not argv:
        raise SystemExit(__doc__)
    shots = argv[0]
    for arg in argv[1:]:
        if arg.startswith("--"):
            key, _, value = arg[2:].partition("=")
            if key == "dry":
                opts["dry"] = True
            elif key in ("seed", "steps", "candidates"):
                opts[key] = int(value)
            elif key in ("guidance", "strength"):
                opts[key] = float(value)
            elif key in ("model", "out"):
                opts[key] = value
            elif key == "grain":
                opts[key] = float(value)
            else:
                raise SystemExit("unknown option %s" % arg)
        else:
            names.append(arg)
    if not names:
        for line in open(os.path.join(shots, "screens.txt")):
            line = line.split("#", 1)[0].strip()
            if line:
                names.append(os.path.splitext(line.split(":")[2])[0])
    painter = None if opts["dry"] else Painter(opts["model"], opts["strength"])
    for name in names:
        t = time.time()
        print(name)
        if opts["dry"]:
            rgb = load(shots, name)
            orig = rgb[:, SIDE:SIDE + BASE_WIDTH]
            band = band_of(orig)
            kinds = [side_kind(orig, band, l)[0] for l in (True, False)] if band else ["flat"]
            print("  band %s, sides %s" % (band, kinds))
            continue
        art, record, j = process(painter, shots, name, opts)
        out = opts["out"] or shots
        os.makedirs(out, exist_ok=True)
        Image.fromarray(art).save(os.path.join(out, name + ".art.ppm"))
        with open(os.path.join(out, name + ".art.txt"), "w") as f:
            f.write(record + "\n")
        print("  join L %.2f R %.2f, inner %.2f %.2f, %.0f s" % (j[0], j[1], j[2], j[3], time.time() - t))


if __name__ == "__main__":
    main(sys.argv[1:])
