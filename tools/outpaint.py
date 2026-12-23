#!/usr/bin/env python3
"""Outpaint the sides of the fixed 640 x 480 screens with a local model.

Usage (from the repository root, with the outpainting venv):

    .venv-outpaint/bin/python tools/outpaint.py SHOTS [options] [ID_FRAME ...]
    .venv-outpaint/bin/python tools/outpaint.py SHOTS --sprites [--out=DIR] [ID ...]
    .venv-outpaint/bin/python tools/outpaint.py SHOTS --sizes [ID_FRAME ...]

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
    --cache=DIR    keep the model's raw strips there, and reuse them when the
                   settings are the same (to redo only the post-processing)
    --lama-join=N  the strip's first N columns take LaMa's shapes in their
                   low frequencies (default 0); PROMPTS can give its own
    --dry          analyse only: the band and which sides are flat

It writes, for each screen, SHOTS/<id>_<frame>.art.ppm (854 x 480, the
original middle unchanged, the new sides in the image's own colours)
and SHOTS/<id>_<frame>.art.txt (the record: models, seeds, strength,
steps, guidance, prompts, scale, post-processing and the join numbers)
that `tools/extension_pack.py generate` reads. Then:

    tools/extension_pack.py generate SHOTS data/Extension.pak

The method (docs/widescreen.md, "Outpainting with a local model"):

1. Sides whose original edge is black or one flat colour, or whose
   picture has a black frame of its own, take that colour: the menu's
   black border, the binoculars' mask, the scene 13 title. Nothing is
   invented where the image fades out. A one-colour image (the credits'
   background) can darken towards the outer edges ("vignette").
2. Otherwise each side is outpainted on its own, on the band of rows the
   picture fills (the titles' black bars go on in black): LaMa fills the
   strip at 1x, then the SDXL inpainting model redraws it at 2x from that
   fill (img2img strength), on a crop of about a megapixel, the mask
   covering only the strip.
3. The strip is scaled down to 107 px (Lanczos) and takes the hue of the
   original's side, level of light by level of light. Where the
   original darkens towards its edge (a vignette), the strip stays
   darker still. The join is made in the gradient domain: row by row the
   strip's first columns carry on the original's edge, the correction
   spreading into the strip ever more smoothly and fading out, and any
   line of the strip's own first columns is taken away. A 1 px line of
   the original's own at its edge is countered on the first new column.
   A light blur and noise give the strip the texture and grain of the
   original near the join, then it is dithered (Floyd-Steinberg, padded
   so that its edges carry no bias) to the colours the image uses.
   With an inset (PROMPTS), the original's outer columns at that side
   are painted with the strip, as one region (its vignette removed), and
   the join is at the inset's inner edge.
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
STRIP = 107                 # 16:9 strip; 16:10 shows its inner 64
WIDE_WIDTH = BASE_WIDTH + 2 * STRIP
SIDE = STRIP                # the side being made: the strip and any inset
SCALE = 2                   # generation scale
PIXELS = 1.05e6             # target canvas area at the generation scale
LATENT = 8                  # the model's latent grid, in pixels
BAND_LEVEL = 12             # a row brighter than this is picture, not bar
FLAT_LEVEL = 16             # an edge never brighter than this is black
FRAME_COLUMNS = 2           # a picture framed by this many black columns
FRAME_LEVEL = 4             # ... no brighter than this keeps black sides
HUE_BINS = 12               # levels of light whose hue is matched apart
CHROMA_COLUMNS = 107        # the original's columns whose hue the strip takes
BRIGHT_RATIO = 1.2          # the strip's mean light: at most this times
BRIGHT_SLACK = 4            # ... the original side's, plus this
STRETCH_HOLD = 0.6          # share of a stretch that keeps the edge whole
NEAR_JOIN = 12              # strip columns checked for edges along the join
SEAM_COLUMNS = 3            # columns either side of the join that are matched
SEAM_ROWS = 2.0             # row blur (sigma) of the match at the join
SEAM_CLAMP = 12.0           # ... by at most this much (RGB units)
SEAM_SPREAD = 0.6           # ... growing by this a column away from it
SEAM_REACH = 48             # columns over which the match fades out
BORDER_RATIO = 1.6          # an outermost column this much off is a border
BORDER_COUNTER = 1.0        # share of that border countered on the first new column
FALLOFF_RATIO = 0.6         # an edge this much darker than inside is a vignette
FALLOFF_MID = 0.9           # ... and already darker 10 to 25 columns in
FALLOFF_MIN = 2.0           # ... but not black (a gap or a shadow line)
FALLOFF_ROWS = 8.0          # ... whose level (row blur sigma) the strip stays under
FALLOFF_DROP = 0.3          # ... dropping by this share across the strip
FALLOFF_BLUR = 4.0          # the strip's local light (blur sigma)
PROFILE_COLUMNS = 4         # first strip columns kept from making a line of their own
PROFILE_ROWS = 3.0          # ... judged over rows blurred this much (sigma)
LAMA_JOIN = 0               # columns over which the strip goes over to LaMa's fill (0: none)
LAMA_HOLD = 2               # ... of which these are LaMa's alone
LAMA_LOW = 1.2              # ... in its low frequencies (blur sigma)
SHARED_NEAR = 24            # columns at the join made for each image of a shared set
DITHER_PAD = 8              # columns and rows of mirror padding for the dither
SOFTEN_STEPS = (0.0, 0.3, 0.5)  # blur (sigma) tried before the dither
GRAIN_COLUMNS = 24          # columns either side of the join for grain
GRAIN_STEPS = (0, 1, 2, 3, 4, 6, 8, 10, 12)  # noise tried (RGB units) before the dither
SIZE_FINE = 1.5             # detail sizes measured between these blurs (sigma) ...
SIZE_COARSE = 16.0          # ... (above SIZE_COARSE: layout and light, kept)
SIZE_BLOCK = 88             # squares the size is measured over
SIZE_GAP = 12               # the original's columns next to the join left out of it
SIZE_FLAT = 1.5             # a square with less contrast is flat, left out
SIZE_LIMIT = 1.5            # most the strip's detail is grown or shrunk by
SIZE_SKIP = 1.2             # a size within this ratio is left as it is
SIZE_EASE = 20              # columns from the join over which the resampled detail comes in
SIZE_EDGE = 8               # pixels before the strip's end over which resampling gives way
SIZE_LINE_COLUMNS = 16      # the original's columns at the join looked at for lines
SIZE_LINE = 1.5             # a line: light changes this much more down than across ...
SIZE_LINE_LEVEL = 2.0       # ... and by at least this much more (RGB units)
SIZE_LINE_ROWS = 3.0        # rows either side of a line that keep their detail (sigma)
LUMA = np.array([0.299, 0.587, 0.114])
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
# it), "reach" (columns over which the join is matched, SEAM_REACH),
# "lama_join" (columns that take LaMa's shapes, for lines that cross the
# join and that the redraw moved), "mode" ("paint": paint a side even if
# the original's edge is black or flat), "vignette" ((depth, start) for
# a one-colour image: darkening towards the outer edges), "inset"
# ((left, right) columns inside the original repainted with the strip,
# for a picture that fades out at its sides; the join is then inside the
# picture, and the pack holds the repainted columns), "bars" (with an
# inset: the picture has black bars above and below), "hue" (the
# original's columns at the join whose hue the strip takes, instead of
# CHROMA_COLUMNS), "bright" (the strip's mean light at most this times
# the original side's, BRIGHT_RATIO), "near_colours" ((row, columns):
# from this row down, only the colours that the original has there in so
# many columns beside the join), "warm" (from this row down, only
# the image's wood colours, dithered exactly), "carry" ((first, end)
# rows of a piece crossing the edge, such as a ledge, mirrored into the
# layout for the model), "counter" (share of the original's 1 px edge
# line countered, BORDER_COUNTER), "shared" (images that differ only in
# a detail: outpainted from their mean, so that their sides are the
# same), "size" (False: the strip's detail keeps the model's size, see
# size_match), and "left" / "right" dicts of the same keys for one side.

# The chalkboard's sides: dark wooden wall beside its wooden frame. The
# hue comes from the frame's 20 columns (the board's green would make the
# wall green), the wall keeps to the image's wood colours below the grey
# top bar (row 24 on), the ledge (rows 438-444) is carried into the strip
# for the model, the right wall is kept as dark as the left, and the
# right edge's dashed column (the frame's own) is not countered.
BOARD = dict(shared=["800900AA_0", "800900C2_0", "800900C3_0"], seed=4, strength=0.55, hue=20,
             warm=24, bright=3.0, carry=(438, 445),
             prompt="a dark classroom wall, the edge of a thick dark wooden chalkboard frame, "
             "then plain dark brown vertical wooden wall planks in deep shadow, a long orange "
             "brown wooden ledge running along the bottom, dark wood below, gloomy",
             negative="window, door, glass, panes, light",
             right=dict(bright=0.6, counter=0.0))

PROMPTS = {
    "80010017_0": dict(vignette=(0.6, 8)),
    "80010021_0": dict(inset=(8, 40), seed=(4, 4), strength=0.55,
                       negative="vase, plant, flowers, pot, lamp, door, window, pillar, post, "
                       "new objects",
                       left=dict(prompt="dim 1950s room at night, the left side of a wide ornate "
                                 "gold picture frame standing on a polished wooden table, plain "
                                 "dark brown wall behind, warm golden lamp light",
                                 negative="photograph, portrait, people, second frame, radio"),
                       right=dict(prompt="dim 1950s room at night, the right side of a "
                                  "symmetrical wooden cathedral radio, its arched top curving "
                                  "down to its right edge, a round wooden knob, then a plain "
                                  "dark brown wall in shadow, polished wooden table top in warm "
                                  "golden lamp light", strength=0.75,
                                  negative="lamp, vase, second radio, picture, frame, letters")),
    "800500CC_0": dict(seed=(2, 1), prompt="sepia film still, dark balcony with a stone balustrade, "
                       "hazy light rays, deep shadows, vignette",
                       negative="hooded figure, statue, silhouette"),
    # left: the desk only in the colours it has, as they are
    # beside the join: the whole image's gave it green dots
    "8005009A_0": dict(seed=(3, 1), prompt="old 1950s television monitors in a dark metal console, "
                       "worn wooden desk, dark room, dim light", left=dict(near_colours=(416, 160))),
    "800602A5_0": dict(seed=(2, 3), prompt="sepia film still, dark ruined town at dusk, wooden fences "
                       "and dead trees against a cloudy glowing sky, vignette"),
    # left: the hue of the 20 columns before the red chalk, which made the
    # pavement pink, and no limit on the light
    "80060269_0": dict(seed=(15, 2), prompt="top view of rough speckled grey aggregate "
                       "concrete pavement, many small sharp pebbles, fine cracks, dirt, "
                       "highly detailed gritty texture", strength=0.8, stretch=24, reach=107,
                       negative="curb, wall, stripe, border, shadow, chalk box, new objects, smooth",
                       left=dict(hue=20, bright=3.0, strength=0.75, stretch=12,
                                 negative="curb, wall, stripe, border, shadow, chalk box, "
                                 "new objects, smooth, red, blood"),
                       right=dict(prompt="top view of dark grey concrete pavement with "
                                  "cracks, dirt, highly detailed gritty texture", strength=0.6,
                                  reach=SEAM_REACH,
                                  negative="curb, wall, stripe, border, chalk, box, moss, "
                                  "new objects, smooth")),
    "80060276_0": dict(seed=(2, 3), prompt="close-up of weathered wooden boards with faded "
                       "coloured chalk drawings, a black rubber hose, a messy "
                       "dark attic floor behind",
                       # the lock overlay's strip (SPRITES) is made over this side
                       right=dict(size=False)),
    "80070190_0": dict(seed=(1, 2), prompt="sepia film still, dark old stone house with arched "
                       "windows, shadowy garden, vignette"),
    "80070164_0": dict(lama_join=12, seed=(22, 2),
                       left=dict(prompt="an old yellowed paper sheet with nail holes pinned on a "
                                 "grey green plastered wall, plain paper, a thin wooden strip "
                                 "above and below, soft light",
                                 strength=0.7, stretch=24, lama_join=0,
                                 negative="handwriting, letters, smeared lines, streaks, blur, "
                                 "new objects"),
                       right=dict(prompt="plain grey plastered wall with stains and grime, "
                                  "a thin vertical metal pipe, dim light",
                                  negative="tank, cylinder, boiler, large object")),
    "800801BB_0": dict(seed=(1, 1), prompt="sepia night carnival, dark wooden shacks under a "
                       "cloudy moonlit sky, dark silhouettes, vignette"),
    "800900D3_0": dict(seed=(3, 1), prompt="sepia film still, dark gothic house with an iron "
                       "balcony, dark night sky, vignette"),
    # left: no LaMa at the join, whose fill has a dark band there
    "8009008B_0": dict(seed=(14, 5), negative="round window, gauge, wheel, new objects, smoke, "
                       "building, vertical line, seam, gap",
                       left=dict(prompt="the shoulder of a giant machine made of curved dark "
                                 "steel plates with rows of small rivets, a rusty iron beam and "
                                 "axle, stormy grey green sky with soft clouds",
                                 strength=0.75, stretch=24, lama_join=0),
                       right=dict(prompt="a stack of fat dark iron cylinders side by side on the "
                                  "flank of a giant rusty machine, thick black steel arm and "
                                  "struts, stormy grey green sky, deep shadow",
                                  strength=0.45, lama_join=24)),
    # the green chalkboard of scene 9 (puzzles 6, 7, 8): the three differ
    # only in the chalk, so they are outpainted as one (BOARD below)
    "800900AA_0": BOARD,
    "800900C2_0": BOARD,
    "800900C3_0": BOARD,
    "800A01BF_0": dict(seed=(3, 3), prompt="sepia film still, dark swirling smoky shadows, "
                       "grainy, vignette"),
    "800A0170_0": dict(seed=(3, 3), prompt="organic alien hive wall, purple tentacles and veins "
                       "over orange brown flesh, dark, slimy"),
    "800A0184_0": dict(seed=(1, 3), prompt="organic alien flesh, dark red brown tentacles and "
                       "veins, dark cavernous background",
                       # resized, the eye's rim across the join grew in the strip
                       right=dict(size=False)),
    "800B0158_0": dict(seed=(1, 2), prompt="sepia film still, blurred morgue, bare feet with toe "
                       "tags on a slab, dark tiled wall, vignette",
                       negative="new feet, light streak, flare"),
    "800B011A_0": dict(seed=(1, 3), prompt="dark blue scratched metal wall of a cell, vertical "
                       "dark ribbed metal pillars, very dark"),
    "800B0119_0": dict(seed=(1, 3), prompt="dark blue scratched metal wall of a cell, vertical "
                       "dark ribbed metal pillars, very dark"),
    "800B011F_0": dict(lama_join=12, seed=(25, 3), prompt="blue grey riveted steel plates of a vault door, "
                       "rust stains, dim light, panels",
                       left=dict(prompt="blue grey riveted steel wall panels, rows of rivets along "
                                 "straight seams, scratched brushed metal, cold light",
                                 strength=0.55, stretch=24, lama_join=0,
                                 negative="door, corner, pillar, dark column, shadow, new "
                                 "objects, border"),
                       # resized, its rivets grew into blots; the knob's strip
                       # (SPRITES) is made over this side
                       right=dict(size=False)),
    "800B012E_0": dict(seed=(2, 1), prompt="dark brushed steel machine casing, curved metal "
                       "plates, a teal metal rail, dark shadows",
                       negative="symbols, icons",
                       # resized, the brass knob across the join grew in the strip
                       right=dict(size=False)),
    "800C01C0_0": dict(seed=(1, 3), prompt="sepia film still, jungle at dusk, dark tropical trees "
                       "and palm leaves against a cloudy sky, vignette"),
    "800C01A2_0": dict(lama_join=12, seed=(2, 26), prompt="rough rusty orange and grey stone wall, a plain "
                       "carved stone pillar, old water below", strength=0.55,
                       negative="glyphs, symbols, carvings, engraved panels, figures, "
                       "arrow, spear, fish, sun",
                       right=dict(prompt="rough weathered orange brown wooden wall planks, carved "
                                  "wood grain, warm low sunlight and dark shadow, sepia orange",
                                  strength=0.85, stretch=24,
                                  negative="blue, grey, stone, window, new objects, border, "
                                  "noise")),
    "800D01A6_0": dict(prompt="sepia film still, darkness, the edge of a clown's "
                       "ruff collar fading into black shadow, vignette"),
    "800E0120_0": dict(seed=(3, 2), prompt="low angle view of a carved dark wooden grandfather "
                       "clock in a warm dim room, plaster wall, orange light"),
    "800F00AC_0": dict(seed=(1, 1), prompt="sepia film still, dark rough cave rock wall, dim, "
                       "grainy, vignette"),
    # the original's first 3 columns are not of this picture (and the 4th
    # is mixed): the left strip covers them
    "80100094_0": dict(inset=(5, 0), bars=True, seed=(31, 1),
                       prompt="sepia film still, dark carved aztec stone wall, "
                       "deep shadows, vignette",
                       left=dict(prompt="a dark wall of sand coloured stone blocks fading into "
                                 "deep shadow, sepia film still, underexposed",
                                 lama_join=0,
                                 negative="light, pillar, edge, border, vertical line, window, "
                                 "face")),
    "8011006A_0": dict(seed=(1, 1), prompt="sepia film still, glowing pale smoke and ghostly "
                       "tendrils inside a dark bone tunnel, vignette"),
    # a 2 pixel black frame of its own, and a mixed column inside it
    "800D01A6_0": dict(inset=(4, 4), bars=True, seed=(43, 43), strength=0.55, lama_join=12,
                       negative="second face, eyes, teeth, person, hand, border, frame, bright, "
                       "new objects",
                       left=dict(prompt="sepia film still, the soft floppy cloth hat of a jester "
                                 "trailing off into a dark blurred background, deep shadow, "
                                 "vignette"),
                       right=dict(prompt="sepia film still, rough monstrous skin in deep shadow "
                                  "fading into a dark empty blurred background, vignette")),
    "80110000_0": dict(seed=(22, 1), prompt="dark night, a dark blue stone wall with a few "
                       "dim doll heads, mossy dark earth, dim light", strength=0.65,
                       negative="tree, trunk, pole, post, cyan, teal, glow, bright, body, figure",
                       left=dict(prompt="dark blue night mist over dry brown ground, a gloomy blue "
                                 "foggy background, dead grass, surreal",
                                 strength=0.7, stretch=24, lama_join=0,
                                 negative="brick, wall, house, face, head, people, statue, "
                                 "border, pillar"),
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


def palette(shots, name):
    return np.fromfile(os.path.join(shots, name + ".pal"), np.uint8).reshape(256, 3)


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

def to_ycc(a):
    y = a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114
    return y, a[..., 2] - y, a[..., 0] - y


def from_ycc(y, cb, cr):
    b = cb + y
    r = cr + y
    g = (y - 0.299 * r - 0.114 * b) / 0.587
    return np.stack([r, g, b], axis=-1)


def hue_by_light(at, y, c):
    """The mean colour difference c of the pixels as light as each of
    `at`, from (y, c) binned by light (HUE_BINS quantiles)."""
    edges = np.unique(np.quantile(y, np.linspace(0, 1, HUE_BINS + 1)))
    if len(edges) < 2:
        return np.full_like(at, c.mean())
    idx = np.clip(np.searchsorted(edges, y.ravel(), side="right") - 1, 0, len(edges) - 2)
    count = np.bincount(idx, minlength=len(edges) - 1)
    keep = count > 0
    centre = (np.bincount(idx, y.ravel(), len(edges) - 1)[keep] / count[keep])
    mean = (np.bincount(idx, c.ravel(), len(edges) - 1)[keep] / count[keep])
    return np.interp(at, centre, mean)


def chroma_match(strip, orig_part, hue_part=None, bright=BRIGHT_RATIO):
    """Give the strip the hue of the original's side, and keep it from
    being much brighter than that side (a light patch draws the eye). The
    hue is matched for each level of light: the strip's dark parts take
    the hue of the original's dark parts, its light parts that of the
    light parts. The hue can come from fewer columns than the light
    (hue_part: the wooden frame at the edge, not the green board inside
    it)."""
    y, cb, cr = to_ycc(strip)
    oy, ocb, ocr = to_ycc(orig_part)
    cap = oy.mean() * bright + BRIGHT_SLACK
    if hue_part is not None:
        oy, ocb, ocr = to_ycc(hue_part)
    if y.mean() > cap:
        k = cap / y.mean()
        y, cb, cr = y * k, cb * k, cr * k
    cb = cb - hue_by_light(y, y, cb) + hue_by_light(y, oy, ocb)
    cr = cr - hue_by_light(y, y, cr) + hue_by_light(y, oy, ocr)
    return from_ycc(y, cb, cr)


def blur_rows(values, sigma):
    """Gaussian blur along the rows (axis 0) of a (rows, channels) array."""
    if sigma <= 0:
        return values
    r = int(3 * sigma + 1)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    pad = np.pad(values, ((r, r), (0, 0)), mode="edge")
    return np.stack([np.convolve(pad[:, c], k, mode="valid") for c in range(values.shape[1])], axis=1)


def edge_columns(orig_rows, left, n):
    """The original's n columns nearest the join, the outermost first."""
    o0, o1 = SIDE, SIDE + BASE_WIDTH
    return [orig_rows[:, o0 + k] if left else orig_rows[:, o1 - 1 - k] for k in range(n)]


def border_column(orig_rows, left):
    """True when the original's outermost column differs from the next
    much more than its neighbours do: a 1 px border of its own."""
    c = [x @ LUMA for x in edge_columns(orig_rows, left, 9)]
    inner = np.mean([np.abs(c[k] - c[k + 1]).mean() for k in range(1, 8)])
    return np.abs(c[0] - c[1]).mean() > BORDER_RATIO * inner + 0.5


def falloff(strip, orig_rows, left):
    """When the original darkens towards its edge (a vignette), the strip
    goes on darkening: its local light is kept under the edge's, row by
    row, a little lower each column out. Else the darkest part of the
    vignette would be a dark band at the join."""
    cols = [c @ LUMA for c in edge_columns(orig_rows, left, 60)]
    edge, mid, inner = np.mean(cols[:8]), np.mean(cols[10:25]), np.mean(cols[30:60])
    if edge >= FALLOFF_RATIO * inner or mid >= FALLOFF_MID * inner or edge < FALLOFF_MIN:
        return strip, False  # no gradual fall off (a black edge is a gap, not a vignette)
    level = blur_rows(np.mean(cols[:4], axis=0)[:, None], FALLOFF_ROWS)[:, 0]
    width = strip.shape[1]
    d = np.arange(width)[::-1] if left else np.arange(width)
    cap = level[:, None] * (1.0 - FALLOFF_DROP * d[None, :] / float(width)) + 0.5
    light = soften(strip, FALLOFF_BLUR) @ LUMA
    k = np.minimum(1.0, cap / np.maximum(light, 0.5))
    return strip * k[:, :, None], True


def seam_blend(strip, orig_rows, left, reach=SEAM_REACH, counter=BORDER_COUNTER):
    """Gradient-domain join: shift the strip so that, row by row, its
    columns at the join carry on the original's edge, and spread the
    correction into the strip like a membrane (a Poisson kernel: sharp at
    the join, ever smoother further out, gone at the reach). The strip
    keeps its own texture; only its low frequencies near the join move."""
    width = strip.shape[1]
    border = border_column(orig_rows, left)
    cols = edge_columns(orig_rows, left, SEAM_COLUMNS + 1)
    ref = np.mean(cols[1:] if border else cols[:SEAM_COLUMNS], axis=0)
    near = [strip[:, width - 1 - k] if left else strip[:, k] for k in range(SEAM_COLUMNS)]
    # a large difference is a shape that does not meet, not a tone: carried
    # into the strip it would draw a ghost of it, so it is cut down
    delta = np.clip(blur_rows(ref - np.mean(near, axis=0), SEAM_ROWS), -SEAM_CLAMP, SEAM_CLAMP)
    out = strip.copy()
    for d in range(min(reach, width)):
        x = width - 1 - d if left else d
        fade = 0.5 * (1.0 + np.cos(np.pi * d / float(reach)))
        out[:, x] += blur_rows(delta, SEAM_SPREAD * d) * fade
    # the first columns' own light or dark line (the models leave one at
    # the mask's edge): the row-smoothed difference from a straight line
    # between the original's edge and the strip further out is taken away
    cols_s = [out[:, width - 1 - k] if left else out[:, k] for k in range(PROFILE_COLUMNS + 3)]
    a_ref = np.mean(cols[:SEAM_COLUMNS], axis=0)                  # at -2
    b_ref = np.mean(cols_s[PROFILE_COLUMNS:PROFILE_COLUMNS + 3], axis=0)  # at PROFILE_COLUMNS + 1
    span = float(PROFILE_COLUMNS + 3)
    for k in range(PROFILE_COLUMNS):
        x = width - 1 - k if left else k
        line = a_ref + (b_ref - a_ref) * (k + 2) / span
        out[:, x] -= blur_rows(out[:, x] - line, PROFILE_ROWS)
    if border:
        # the original's own 1 px line (lighter and darker dashes): the
        # first new column takes its opposite, so that the two columns
        # together have the mean of the picture beside them
        x = width - 1 if left else 0
        out[:, x] -= counter * (cols[0] - cols[1])
    return out, border


def high_pass(a):
    b = a.copy()
    for axis in (0, 1):
        b = (np.roll(b, 1, axis) + 2 * b + np.roll(b, -1, axis)) / 4.0
    return a - b


def texture(a):
    """Mean absolute step between neighbouring pixels, across and down."""
    lum = a @ LUMA
    return 0.5 * (np.abs(np.diff(lum, axis=1)).mean() + np.abs(np.diff(lum, axis=0)).mean())


def soften(a, sigma):
    """Gaussian blur of a float image (the edges extended)."""
    if sigma <= 0:
        return a
    r = int(3 * sigma + 1)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    p = np.pad(a, ((r, r), (r, r), (0, 0)), mode="edge")
    tmp = sum(k[i] * p[:, i:i + a.shape[1]] for i in range(2 * r + 1))
    return sum(k[i] * tmp[i:i + a.shape[0]] for i in range(2 * r + 1))


def detail_size(light):
    """The size of a texture's shapes: the distance, in pixels, at which
    its band-passed light (blurs SIZE_FINE to SIZE_COARSE) stops looking
    like itself (autocorrelation 1/2), over SIZE_BLOCK squares weighted
    by their contrast. None for a flat part."""
    bp = soften(light[:, :, None], SIZE_FINE)[:, :, 0] - soften(light[:, :, None], SIZE_COARSE)[:, :, 0]
    n = SIZE_BLOCK
    h, w = bp.shape
    if w < n or h < n:
        return None
    win = np.outer(np.hanning(n), np.hanning(n))
    yy, xx = np.mgrid[-n // 2:n // 2, -n // 2:n // 2]
    rr = np.hypot(yy, xx).round().astype(int)
    count = np.bincount(rr.ravel())
    sizes, weights = [], []
    for y in range(0, h - n + 1, n // 2):
        for x in sorted({0, w - n}):
            blk = bp[y:y + n, x:x + n]
            if blk.std() < SIZE_FLAT:
                continue
            f = np.fft.fft2((blk - blk.mean()) * win)
            ac = np.fft.fftshift(np.real(np.fft.ifft2(np.abs(f) ** 2)))
            prof = np.bincount(rr.ravel(), ac.ravel() / ac.max()) / count
            below = np.nonzero(prof < 0.5)[0]
            if not len(below) or below[0] == 0:
                continue
            i = below[0]
            sizes.append(i - 1 + (prof[i - 1] - 0.5) / (prof[i - 1] - prof[i]))
            weights.append(blk.std())
    if len(sizes) < 2:
        return None
    return float(np.average(sizes, weights=weights))


def size_match(strip, orig, left):
    """Give the strip's texture the size of the original's next to it.

    The model draws its own shapes at its own sizes: next to the
    original, its strips had shapes up to twice as large or as small
    (detail_size). The strip's detail (its light above a blur of
    SIZE_COARSE) is resampled about the join by the ratio of the two
    sizes, within SIZE_LIMIT; its layout and light below that stay. Only
    the strip's own detail moves: no pixel of the original goes into it."""
    o0, o1 = SIDE, SIDE + BASE_WIDTH
    ref = orig[:, o0 + SIZE_GAP:o0 + SIZE_GAP + SIZE_BLOCK] if left else \
        orig[:, o1 - SIZE_GAP - SIZE_BLOCK:o1 - SIZE_GAP]
    want, have = detail_size(ref @ LUMA), detail_size(strip @ LUMA)
    if want is None or have is None:
        return strip, None
    ratio = float(np.clip(want / have, 1.0 / SIZE_LIMIT, SIZE_LIMIT))
    if abs(np.log(ratio)) < np.log(SIZE_SKIP):
        return strip, (want, have, 1.0)
    base = soften(strip, SIZE_COARSE)
    detail = strip - base
    h, w = detail.shape[:2]
    # sample the detail at the join's distance divided by the ratio, so
    # that its shapes grow (ratio > 1) or shrink; mirrored past its ends
    d = np.arange(w)[::-1] if left else np.arange(w)          # columns from the join
    src_d = d / ratio
    src_x = (w - 1 - src_d) if left else src_d
    mid = (h - 1) / 2.0
    src_y = mid + (np.arange(h) - mid) / ratio

    # past the strip's ends (where shapes shrink) there is no detail to
    # take: there the strip keeps its own, going over to it within
    # SIZE_EDGE pixels of the end
    def inside(v, n):
        return np.clip(np.minimum(v, n - 1 - v) / float(SIZE_EDGE), 0.0, 1.0)

    sx = np.clip(src_x, 0, w - 1)
    sy = np.clip(src_y, 0, h - 1)
    x0 = np.minimum(np.floor(sx).astype(int), w - 2)
    y0 = np.minimum(np.floor(sy).astype(int), h - 2)
    fx, fy = (sx - x0)[None, :, None], (sy - y0)[:, None, None]
    moved = ((1 - fy) * ((1 - fx) * detail[y0][:, x0] + fx * detail[y0][:, x0 + 1])
             + fy * ((1 - fx) * detail[y0 + 1][:, x0] + fx * detail[y0 + 1][:, x0 + 1]))
    valid = (inside(src_y, h)[:, None] * inside(src_x, w)[None, :])[:, :, None]
    moved = valid * moved + (1.0 - valid) * detail
    # rows with a line along them (a seam, a rail, a ledge, a row of
    # rivets: light changing much more down than across), in the
    # original's columns at the join or in the strip, keep the strip's
    # own detail, and so do the rows that would take theirs: a line
    # stays at its row and is not drawn again at another
    def lines(light):
        down = np.abs(np.diff(light, axis=0, append=light[-1:])).mean(axis=1)
        across = np.abs(np.diff(light, axis=1)).mean(axis=1)
        return np.clip((down - SIZE_LINE * across - SIZE_LINE_LEVEL) / SIZE_LINE_LEVEL, 0.0, 1.0)

    o0, o1 = SIDE, SIDE + BASE_WIDTH
    edge = orig[:, o0:o0 + SIZE_LINE_COLUMNS] if left else orig[:, o1 - SIZE_LINE_COLUMNS:o1]
    line = np.maximum(lines(edge @ LUMA), lines(strip @ LUMA))
    line = np.clip(blur_rows(line[:, None], SIZE_LINE_ROWS)[:, 0] * 3.0, 0.0, 1.0)
    rows = np.arange(h)
    from_row = np.interp(np.clip(src_y, 0, h - 1), rows, line)
    keep = np.maximum(line, from_row)[:, None, None]
    # and the columns at the join go over to it gradually, so that the
    # join itself stays the model's, matched to the original
    t = np.clip(d / float(SIZE_EASE), 0.0, 1.0)
    ease = (t * t * (3.0 - 2.0 * t))[None, :, None]
    keep = np.maximum(keep, 1.0 - ease)
    moved = keep * detail + (1.0 - keep) * moved
    return base + moved, (want, have, ratio)


def grain(a):
    """Robust grain level: the MAD of the luminance's high frequencies."""
    lum = a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114
    h = high_pass(lum)[2:-2, 2:-2]
    return 1.4826 * np.median(np.abs(h - np.median(h)))


def floyd_steinberg(img, colours):
    """Floyd-Steinberg to the nearest of the colours, exactly (Pillow's
    finds the nearest colour only roughly: in dark wood it picks greys)."""
    pal = colours.astype(np.float64)
    work = img.astype(np.float64).copy()
    h, w = work.shape[:2]
    out = np.zeros((h, w), np.int64)
    for y in range(h):
        row = work[y]
        for x in range(w):
            old = np.clip(row[x], 0, 255)
            k = int(((pal - old) ** 2).sum(axis=1).argmin())
            out[y, x] = k
            err = old - pal[k]
            if x + 1 < w:
                row[x + 1] += err * (7 / 16.0)
            if y + 1 < h:
                if x > 0:
                    work[y + 1, x - 1] += err * (3 / 16.0)
                work[y + 1, x] += err * (5 / 16.0)
                if x + 1 < w:
                    work[y + 1, x + 1] += err * (1 / 16.0)
    return colours[out]


GRAIN_DARK = 40             # light under which a pixel is not wood but shadow
GRAIN_RUN = 3               # columns: the length of the grain's streaks (sigma)
GRAIN_WEIGHT = np.array([1.0, 1.6, 1.0])        # what a difference in red, green, blue counts


def dither(strip, colours, exact=False):
    """Floyd-Steinberg (Pillow's) to the image's own colours. Pillow's
    first and last columns come out darker on average (a line at the
    join), so the strip is padded with a mirror of itself and cropped."""
    pad = DITHER_PAD
    big = np.pad(strip, ((pad, pad), (pad, pad), (0, 0)), mode="reflect")
    pal = Image.new("P", (1, 1))
    flat = colours.astype(np.uint8).reshape(-1).tolist()
    pal.putpalette(flat + flat[:3] * (256 - len(colours)))
    bias = np.zeros(3)
    for _ in range(1 if exact else 2):  # the second pass takes away the first's mean error
        if exact:
            done = floyd_steinberg(np.clip(big + bias, 0, 255), colours).astype(np.float64)
        else:
            img = Image.fromarray(np.clip(big + bias + 0.5, 0, 255).astype(np.uint8))
            q = img.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG)
            done = colours[np.minimum(np.asarray(q), len(colours) - 1)].astype(np.float64)
        bias += (big - done).mean(axis=(0, 1))
    return done[pad:-pad, pad:-pad].astype(np.uint8)


def grained(strip, beside, colours, rng):
    """The strip in `colours`, with a grain of short level streaks as in
    wood, and no dither (whose dots show where the colours lie far
    apart). First its colours are brought to those `beside` it: the mean
    and the spread of each channel of what is not dark in both. Then
    each pixel takes the nearest colour, after a noise that is smooth
    along the row, as strong as the grain beside it."""
    light, other = strip @ LUMA > GRAIN_DARK, beside @ LUMA > GRAIN_DARK
    out = strip.copy()
    if light.any() and other.any():
        a, b = strip[light], beside[other]
        gain = np.clip(b.std(axis=0) / np.maximum(a.std(axis=0), 1.0), 0.7, 1.3)
        w = np.clip((strip @ LUMA - GRAIN_DARK / 2) / GRAIN_DARK, 0.0, 1.0)[:, :, None]
        out = strip + w * ((strip - a.mean(axis=0)) * gain + b.mean(axis=0) - strip)
    # the grain beside: a row's light against the mean of its neighbours
    lum = beside @ LUMA
    rows = lum[1:-1] - 0.5 * (lum[:-2] + lum[2:])
    sigma = float(np.sqrt(np.mean(rows[other[1:-1]] ** 2) / 1.5)) if other[1:-1].any() else 0.0
    k = np.exp(-0.5 * (np.arange(-GRAIN_RUN * 2, GRAIN_RUN * 2 + 1) / float(GRAIN_RUN)) ** 2)
    pad = len(k)
    noise = rng.normal(0.0, 1.0, (strip.shape[0], strip.shape[1] + 2 * pad))
    noise = np.array([np.convolve(r, k / np.sqrt((k * k).sum()), "same") for r in noise])[:, pad:-pad]
    lit = np.clip((out @ LUMA) / 90.0, 0.0, 1.0)
    out = out + (noise * sigma * lit)[:, :, None]
    d = ((out[:, :, None, :] - colours[None, None].astype(np.float64)) ** 2 * GRAIN_WEIGHT).sum(axis=3)
    return colours[np.argmin(d, axis=2)]


# ---------------------------------------------------------------------
# generation

LAMA = ("fashn-ai/LaMa", "big-lama.pt")


class Painter:
    """LaMa lays out the strip, the SDXL inpainting model redraws it."""

    def __init__(self, model, strength):
        self.model = model if strength > 0 else "no diffusion"
        self.repo = model
        self.strength = strength
        self.lama = None
        self.pipe = None

    def load(self, diffusion=True):
        """The models, on first use (a full cache needs only LaMa)."""
        if self.lama is None:
            import torch
            import torch.jit._serialization as script
            from huggingface_hub import hf_hub_download
            self.torch = torch
            self.lama = script.load(hf_hub_download(*LAMA), map_location="cpu").eval()
        if diffusion and self.pipe is None and self.strength > 0:
            torch = self.torch
            from diffusers import AutoPipelineForInpainting
            device = "mps" if torch.backends.mps.is_available() else (
                "cuda" if torch.cuda.is_available() else "cpu")
            dtype = torch.float32 if device == "cpu" else torch.float16
            self.pipe = AutoPipelineForInpainting.from_pretrained(self.repo, torch_dtype=dtype,
                                                                  variant="fp16")
            self.pipe.to(device)
            self.pipe.set_progress_bar_config(disable=True)

    def layout(self, crop, mask):
        """LaMa at 1x: crop RGB uint8 (h, w, 3), mask bool (h, w)."""
        self.load(diffusion=False)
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
        self.load()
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


def lama_strip(painter, rgb, band, left):
    """LaMa's fill of the strip alone, at 1x: it carries on the shapes at
    the edge more exactly than the redrawn strip."""
    crop, mask, _, w1, _, _ = side_canvas(rgb, band, left)
    laid = painter.layout(crop, mask).astype(np.float64)
    return laid[:, :SIDE] if left else laid[:, w1 - SIDE:]


def lama_join(strip, lama, left, width=LAMA_JOIN):
    """The strip's first columns take the shapes of LaMa's fill (they meet
    those of the original) but keep their own fine texture: only the low
    frequencies go over to LaMa, else the join would be a soft band."""
    low_lama, low_strip = soften(lama, LAMA_LOW), soften(strip, LAMA_LOW)
    out = strip.copy()
    for d in range(width):
        x = strip.shape[1] - 1 - d if left else d
        w = 1.0 if d < LAMA_HOLD else 0.5 * (1.0 + np.cos(np.pi * (d - LAMA_HOLD) / float(width - LAMA_HOLD)))
        out[:, x] += w * (low_lama[:, x] - low_strip[:, x])
    return out


def carry_rows(laid, crop, left, rows):
    """A horizontal piece of the picture that crosses the edge (the
    board's ledge): its rows of the layout take the original's columns
    beside the join, mirrored, so the model redraws it carrying on."""
    out = laid.copy()
    r0, r1 = rows
    w = crop.shape[1]
    for x in range(SIDE):
        if left:
            out[r0:r1, x] = crop[r0:r1, 2 * SIDE - 1 - x]
        else:
            out[r0:r1, w - SIDE + x] = crop[r0:r1, w - SIDE - 1 - x]
    return out


def outpaint_side(painter, rgb, band, left, prompt, negative, seed, steps, guidance, strength,
                  stretch=0, carry=None):
    crop, mask, mask2, w1, w2, h2 = side_canvas(rgb, band, left)
    laid = painter.layout(crop, mask)
    if stretch:
        laid = stretch_edge(laid, crop, left, stretch)
    if carry:
        laid = carry_rows(laid, crop, left, (carry[0] - band[0], carry[1] - band[0]))
    canvas = Image.fromarray(laid).resize((w2, h2), Image.LANCZOS)
    out = painter.paint(canvas, mask2, prompt, negative, seed, steps, guidance, strength)
    small = np.asarray(out.resize((w1, band[1] - band[0]), Image.LANCZOS)).astype(np.float64)
    return small[:, :SIDE] if left else small[:, w1 - SIDE:], out.size


def finish_side(strip, rgb, band, left, colours, rng, amount=1.0, reach=SEAM_REACH,
                hue_columns=CHROMA_COLUMNS, bright=BRIGHT_RATIO, warm=None, shared=None,
                counter=BORDER_COUNTER, scale=True, near_colours=None):
    """Hue, the size of the detail (size_match), the
    gradient-domain join, then the texture: of the blurs and
    noise levels tried, the one whose dithered strip, near the join, has
    the steps between pixels and the grain of the original's edge.
    shared: (strip, blur, noise) of a set of images made as one; this
    image's strip then goes over to it within SHARED_NEAR columns of the
    join, with its blur and noise."""
    y0, y1 = band
    o0, o1 = SIDE, SIDE + BASE_WIDTH
    orig = rgb[y0:y1].astype(np.float64)
    side = orig[:, o0:o0 + CHROMA_COLUMNS] if left else orig[:, o1 - CHROMA_COLUMNS:o1]
    hue = None
    if hue_columns != CHROMA_COLUMNS:
        hue = orig[:, o0:o0 + hue_columns] if left else orig[:, o1 - hue_columns:o1]
    if warm is not None and hue is not None and warm > y0:
        # the rows above the wood (the board's grey metal top bar) take
        # the hue of their own rows, not that of the wooden frame
        r = warm - y0
        strip = np.concatenate([chroma_match(strip[:r], side[:r], None, bright),
                                chroma_match(strip[r:], side[r:], hue[r:], bright)])
    else:
        strip = chroma_match(strip, side, hue, bright)
    strip, vignette = falloff(strip, orig, left)
    gains = None
    if scale:
        strip, gains = size_match(strip, orig, left)
    strip, border = seam_blend(strip, orig, left, reach, counter)
    steps = [(b, n) for b in SOFTEN_STEPS for n in GRAIN_STEPS]
    if shared is not None:
        common, blur, sigma = shared
        d = np.arange(strip.shape[1])[::-1] if left else np.arange(strip.shape[1])
        w = 0.5 * (1.0 + np.cos(np.pi * np.minimum(d, SHARED_NEAR) / float(SHARED_NEAR)))
        strip = common + w[None, :, None] * (strip - common)
        steps = [(blur, sigma)]
    wood = None
    if warm is not None:
        # from row `warm` down, only the image's wood colours (green at
        # most 3/5 of red, little blue), dithered exactly: a dark wooden
        # side dithered with the board's greens, olives and greys comes
        # out speckled. They have no blue in the dark (it could only be
        # made with greener colours), so a dark colour's blue goes, after
        # the noise (clipped at 0 it would leave some).
        wood = max(0, warm - y0)
        c = colours.astype(np.int64)
        wood_colours = colours[(5 * c[:, 1] <= 3 * c[:, 0]) & (c[:, 1] >= c[:, 2])
                               & (4 * c[:, 2] <= c[:, 0])]
    local = None
    if near_colours is not None:
        # from that row down, only the colours that the original has there
        # in its columns next to the join (each in at least 1 pixel of
        # 500), dithered exactly
        first, columns = near_colours
        local = max(0, first - y0)
        beside = orig[local:, o0:o0 + columns] if left else orig[local:, o1 - columns:o1]
        seen, count = np.unique(beside.reshape(-1, 3).astype(np.uint8), axis=0, return_counts=True)
        local_colours = seen[count * 500 >= count.sum()]
    part = orig[:, o0:o0 + GRAIN_COLUMNS] if left else orig[:, o1 - GRAIN_COLUMNS:o1]
    want_t, want_g = texture(part), grain(part) * amount
    noise = rng.normal(0.0, 1.0, strip.shape[:2])[:, :, None]
    best = None
    for blur, sigma in steps:
        soft = soften(strip, blur)
        target = np.clip(soft + noise * sigma, 0, 255)
        done = dither(target, colours)
        if wood is not None:
            t = target[wood:].copy()
            t[:, :, 2] *= np.clip((t[:, :, 1] - 32.0) / 32.0, 0.0, 1.0)
            done[wood:] = dither(t, wood_colours, exact=True)
        if local is not None:
            done[local:] = grained(soft[local:], beside.astype(np.float64), local_colours, rng)
        near = (done[:, -GRAIN_COLUMNS:] if left else done[:, :GRAIN_COLUMNS]).astype(np.float64)
        t, g = texture(near), grain(near)
        cost = abs(t - want_t) / (want_t + 0.5) + abs(g - want_g) / (want_g + 0.5)
        if best is None or cost < best[0]:
            best = (cost, done, dict(texture=(want_t, t), grain=(want_g, g), blur=blur,
                                     noise=sigma, border=border, vignette=vignette,
                                     strip=strip, scale=gains))
    return best[1], best[2]


def cached(folder, key, make):
    """The model's raw strip for these settings, from the cache folder if
    it has it (so the post-processing can be redone without the model)."""
    if not folder:
        return make()
    import hashlib
    import pickle
    path = os.path.join(folder, hashlib.sha1(repr(key).encode()).hexdigest() + ".pickle")
    if os.path.exists(path):
        with open(path, "rb") as f:
            return pickle.load(f)
    value = make()
    os.makedirs(folder, exist_ok=True)
    with open(path, "wb") as f:
        pickle.dump(value, f)
    return value


def set_side(width):
    """The strip's width for the side being made: 107, or more with an
    inset (the join then falls inside the original). The middle narrows
    to match, so the functions above work as for a plain side."""
    global SIDE, BASE_WIDTH
    SIDE = width
    BASE_WIDTH = WIDE_WIDTH - 2 * width


def process(painter, shots, name, opts):
    try:
        return process_screen(painter, shots, name, opts)
    finally:
        set_side(STRIP)


def process_screen(painter, shots, name, opts):
    rgb = load(shots, name)
    orig = rgb[:, SIDE:SIDE + BASE_WIDTH]
    colours = used_colours(orig)
    entry = PROMPTS.get(name, {})
    # images that differ only in a detail (the chalk on the board) are
    # outpainted from their mean, so that their sides are the same; each
    # side is then joined to its own image's edge
    shared = entry.get("shared")
    source = rgb
    if shared:
        source = np.mean([load(shots, n).astype(np.float64) for n in shared], axis=0)
        source = (source + 0.5).astype(np.uint8)
        common = used_colours(orig)
        for n in shared:
            theirs = {tuple(c) for c in used_colours(load(shots, n)[:, SIDE:SIDE + BASE_WIDTH])}
            common = np.array([c for c in common if tuple(c) in theirs], np.uint8)
    insets = entry.get("inset", (0, 0))
    # with an inset the rows are all of them (a vignette is dark there
    # too), but for a title with black bars ("bars")
    band = band_of(orig) if not any(insets) or entry.get("bars") else (0, BASE_HEIGHT)
    art = rgb.copy()
    notes = []
    if band is None:
        flat = orig[0, 0]
        art[:, :SIDE] = flat
        art[:, SIDE + BASE_WIDTH:] = flat
        notes.append("flat: the image is one colour %s, the sides take it" % (tuple(int(c) for c in flat),))
        if "vignette" in entry:
            depth, keep = entry["vignette"]
            pal = palette(shots, name)
            dark = np.unique(pal[(pal @ LUMA) <= flat @ LUMA + 0.5], axis=0)
            d = np.arange(SIDE, dtype=np.float64)
            t = np.clip((d - keep) / float(SIDE - keep), 0.0, 1.0)
            level = 1.0 - depth * t * t * (3.0 - 2.0 * t)
            ramp = flat[None, None, :] * level[None, :, None] * np.ones((BASE_HEIGHT, 1, 1))
            rng = np.random.default_rng(opts["seed"])
            done = dither(ramp[:, ::-1] + rng.normal(0, 0.3, ramp.shape[:2])[:, :, None], dark)
            art[:, :SIDE] = done
            art[:, SIDE + BASE_WIDTH:] = done[:, ::-1]
            notes.append("darkening by %d%% towards the outer edges from %d px out (smoothstep), "
                         "dithered to the palette's colours no lighter than the background" % (
                             int(depth * 100), keep))
    else:
        y0, y1 = band
        # rows outside the band (the titles' bars) continue their row's colour
        for y in list(range(0, y0)) + list(range(y1, BASE_HEIGHT)):
            art[y, :SIDE] = orig[y, 0]
            art[y, SIDE + BASE_WIDTH:] = orig[y, -1]
        if y0 > 0 or y1 < BASE_HEIGHT:
            notes.append("band rows %d-%d, bars continued" % (y0, y1 - 1))
        for left in (True, False):
            inset = insets[0 if left else 1]
            set_side(STRIP + inset)
            sl = slice(0, SIDE) if left else slice(SIDE + BASE_WIDTH, None)
            kind, colour = side_kind(orig, band, left)
            label = "left" if left else "right"
            if entry.get("mode") == "paint" or inset:
                kind = "paint"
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
                key = (tuple(shared) if shared else name, label, s, prompt, negative, strength, side.get("stretch", 0),
                       opts["steps"], opts["guidance"], painter.model) + ((inset,) if inset else ()) + (
                           (tuple(side["carry"]),) if side.get("carry") else ())
                strip, size = cached(opts["cache"], key, lambda: outpaint_side(
                    painter, source, band, left, prompt, negative, s, opts["steps"],
                    opts["guidance"], strength, side.get("stretch", 0), side.get("carry")))
                lj = side.get("lama_join", opts["lama_join"])
                if lj:
                    strip = lama_join(strip, lama_strip(painter, source, band, left), left, lj)
                one = None
                if shared:
                    # the set's images take one strip, made from their
                    # mean in the colours they all use, so that the side
                    # does not change between them; only near the join
                    # does each go over to its own edge
                    _, same = finish_side(strip, source, band, left, common, np.random.default_rng(s),
                                          opts["grain"], side.get("reach", SEAM_REACH),
                                          side.get("hue", CHROMA_COLUMNS),
                                          side.get("bright", BRIGHT_RATIO), side.get("warm"),
                                          None, side.get("counter", BORDER_COUNTER),
                                          side.get("size", True))
                    one = (same["strip"], same["blur"], same["noise"])
                done, post = finish_side(strip, rgb, band, left, colours, rng, opts["grain"],
                                          side.get("reach", SEAM_REACH),
                                          side.get("hue", CHROMA_COLUMNS),
                                          side.get("bright", BRIGHT_RATIO),
                                          side.get("warm"), one,
                                          side.get("counter", BORDER_COUNTER),
                                          side.get("size", True),
                                          near_colours=side.get("near_colours"))
                trial = art.copy()
                trial[y0:y1, sl] = done
                j = join_numbers(trial[y0:y1])
                score = join_score(trial[y0:y1], left)
                print("  %s seed %d: join %.2f (inner %.2f) score %.2f %.0f s" % (
                    label, s, j[0] if left else j[1], j[2] if left else j[3], score, time.time() - t))
                if best is None or score < best[0]:
                    best = (score, s, done, post, size)
            _, s, done, post, size = best
            art[y0:y1, sl] = done
            if inset:
                notes.append("%s: the original's outer %d columns repainted with the strip "
                             "(its vignette removed)" % (label, inset))
            notes.append("%s: LaMa %s layout at 1x%s, then %s at %dx %dx%d, strength %.2f, steps %d, "
                         "guidance %.1f, seed %d, prompt \"%s\", negative \"%s\", blur %.1f, noise %d, "
                         "texture %.2f (original %.2f), grain %.2f (original %.2f)%s%s%s%s" % (
                             label, "/".join(LAMA),
                             " with the edge carried %d px" % side["stretch"] if side.get("stretch") else "",
                             painter.model, SCALE, size[0], size[1], strength,
                             opts["steps"], opts["guidance"], s, prompt, negative, post["blur"],
                             post["noise"], post["texture"][1], post["texture"][0], post["grain"][1],
                             post["grain"][0],
                             ", join matched over %d px" % side["reach"] if "reach" in side else "",
                             (", the original's 1 px edge line countered" if side.get("counter", BORDER_COUNTER)
                              else ", the original's 1 px edge line left as it is, the strip going on "
                              "from the columns inside it") if post["border"] else "",
                             ", kept under the original's vignette" if post["vignette"] else "",
                             (", detail size %.1f px (original %.1f px)%s" % (
                                 post["scale"][1], post["scale"][0],
                                 ", resampled by %.2f" % post["scale"][2] if post["scale"][2] != 1.0 else ""))
                             if post["scale"] else ""))
    set_side(STRIP)
    j = join_numbers(art)
    record = ("outpainted (tools/outpaint.py); %s; post: Lanczos down to %d px, hue of the "
              "original's side (mean light at most %.1fx + %d), gradient-domain join (%d columns, "
              "%d px reach), blur and noise to the original's texture and grain, "
              "Floyd-Steinberg to the image's own %d colours; join L %.2f R %.2f (inner %.2f %.2f)" % (
                  "; ".join(notes), SIDE, BRIGHT_RATIO, BRIGHT_SLACK, SEAM_COLUMNS, SEAM_REACH,
                  len(colours), j[0], j[1], j[2], j[3]))
    return art, record, j


# ---------------------------------------------------------------------
# sprites cut at the 4:3 edge
#
# A fixed screen's sprite whose art stops at the 4:3 view's edge (its
# outermost column opaque) gets strips of its own (src/extension.c),
# drawn beside it over the background's strip, colour 0 see-through.
# `./sanitarium --extension-sprites=SHOTS` (or --extension-shots) writes
# the frames (<id>_<frame>.spr.ppm, .mask.pgm, .pal) and SHOTS/sprites.txt;
# `outpaint.py SHOTS --sprites [ID ...]` makes, for each frame of each
# graphic in SPRITES, <id>_<frame>.sprite.ppm (the frame widened by its
# strips), .sprite.pgm (0 where see-through) and .sprite.txt (the record
# and "strips LEFT RIGHT"), which `extension_pack.py generate` takes.
#
# Many of these sprites are opaque boxes with the background drawn in:
# where a frame's outer column is the background's own (less than
# EDGE_SAME apart), the background's strip already goes on from it, so
# that side gets no strip, and a frame with no side left gets no entry.
# A strip is as wide as its last drawn column.
#
# Methods, procedural and seeded (the strips are short and must meet the
# sprite exactly, which the models do not do well on a few pixels). Each
# works on the left side; a right side is worked mirrored.
#   "sweep": a thing lying across the edge (a cable, a handle) goes on
#     along a line: the sprite's outer column profile (rows `rows`, or
#     the rows where the outer column is not the background's; the first
#     `solid` of them its own colours, the rest a shadow, as a share of
#     the light of the background under it) is laid along a path going
#     `slope` rows a column out (or the slope of what crosses the edge,
#     fitted on its last columns), `bend` more each column, `length`
#     columns at most with a round end, with a little noise.
#   "tube": a round cable drawn anew: from row `at` of the edge, `slope`
#     rows a column out, turning `turn` degrees further down on its way,
#     `radius` wide at the edge and at its end, with the light across it
#     that this cable has at the edge (TUBE_EDGE) and the ones beside it
#     have where they run down (TUBE_END); on its right a shadow on the
#     background's strip, dark for the first and gone after the second
#     of the `shadow` columns.
#   "static": a lit screen of TV static goes on over the glass of the
#     background's strip: each pixel a colour drawn from the frame's own
#     static in its rows, `near` columns from the edge, a new draw each
#     frame (static changes every frame), then brought to the light of
#     its `edge` outer columns, row by row; the glass's top and bottom
#     follow the background's (rows darker than `bezel` are its frame).
#   "carry": the sprite's difference from the background at its outer
#     column carries on into the background's strip and fades out over
#     `reach` columns (a lid sliding over a rim, a knob turned). With
#     `clear` (a side, rows, columns out from the join, and a frame), the strip under
#     it is first redrawn by LaMa (the frame drawn over the background
#     for context) for frames that take away what the background's strip
#     goes on with (a cable pulled out); the difference is then taken
#     from that frame's outer column.
#   "transplant": a part that moves out over the edge whole (a knob in a
#     slot) is taken from `source`, a frame where it is all in view: its
#     pixels that are not the background's are moved onto the frame by
#     the shift that matches them best, and those past the edge make the
#     strip.

EDGE_SAME = 24        # summed RGB difference under which a pixel is the background's

SPRITES = {
    # the VCR (scene 5, puzzle 0): the black jack's cable at rest, cut at
    # the left edge with the shadow of the jack under it
    # (rows from the frame's top; the stray dark column at its edge, below
    # the cable, is covered, and so is the screen's last row, which the
    # frame does not reach)
    "8005009B": dict(method="tube", at=38.0, slope=1.1, turn=24.0, radius=(5.5, 5.9),
                     shadow=(3.6, 9.5), inset=1, inset_from=47, below=1, seed=1),
    # the VCR switched on: the left monitor's static, at the light of its
    # `edge` columns (rows smoothed over `smooth`)
    "800500B0": dict(method="static", near=16, spread=2, bezel=12, edge=4, smooth=8.0, seed=1),
    # scene 6, puzzle 3: the lock pulled off the cable, the bottom of the
    # screen redrawn; on the right the cable goes, and with it the part
    # of the background's strip that went on with it
    "80060279": dict(method="carry", reach=24, across=3, chroma=0.0,
                     clear=("right", (370, 456), (0, 72), 7),
                     seed=1),
    # scene 9, puzzle 5: the two levers turning, their handles cut at the
    # right edge in the middle of the turn (the handle ends a few pixels
    # on)
    "80090098": dict(method="sweep", solid=None, length=5, bend=0.0, noise=1.0, seed=1),
    "800900C1": dict(method="sweep", solid=None, length=5, bend=0.0, noise=1.0, seed=1),
    # scene 11, puzzle 11: the knob slid to the right end of its slot
    "800B0128": dict(method="transplant", source=6, seed=1),
    # Looked at and left without strips, because the background's strip
    # already goes on from them and a strip only added noise:
    # 0x800A01AF (scene 10, puzzle 16, the lid closing over the eye: its
    # outer column differs from the rim's in its dither only) and
    # 0x800B0138, 0x800B0139 (scene 11, puzzle 13, two knobs turned: the
    # strip already has their outline).
}


def read_pgm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(None, 4)
    w, h = int(parts[1]), int(parts[2])
    return np.frombuffer(parts[4][:w * h], np.uint8).reshape(h, w)


def write_pgm(path, a):
    with open(path, "wb") as f:
        f.write(b"P5\n%d %d\n255\n" % (a.shape[1], a.shape[0]))
        f.write(np.ascontiguousarray(a, np.uint8).tobytes())


def sprite_list(shots):
    """sprites.txt: {id: [(frame, x, y, w, h, edges, behind, what)]}."""
    out = {}
    for line in open(os.path.join(shots, "sprites.txt")):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        spec, _, what = line.partition(" ")
        f = spec.split(":")
        out.setdefault("%08X" % int(f[0], 0), []).append(
            (int(f[1]), int(f[2]), int(f[3]), int(f[4]), int(f[5]), f[6], f[7], what.strip()))
    return out


def differs(a, b):
    return np.abs(a.astype(np.int32) - b.astype(np.int32)).sum(axis=-1) > EDGE_SAME


def fitted_slope(diff, r0, r1):
    """Rows a column out of what crosses the edge (rows r0 to r1 of
    column 0 of `diff`, left side): the centre row of each of its first
    columns, near those rows, fitted."""
    xs, cs = [], []
    lo, hi = r0, r1
    for x in range(min(8, diff.shape[1])):
        rows = np.nonzero(diff[max(0, lo - 2):hi + 2, x])[0] + max(0, lo - 2)
        if not len(rows):
            break
        # follow the run that goes on from the previous column
        rows = rows[(rows >= lo - 2) & (rows < hi + 2)]
        if not len(rows):
            break
        xs.append(x)
        cs.append(rows.mean())
        lo, hi = int(rows.min()), int(rows.max()) + 1
    if len(xs) < 3:
        return 0.0
    # the path goes outwards, towards smaller columns
    return -float(np.polyfit(xs, cs, 1)[0])


def sweep_strip(spr, under, base, spec, rng, diff):
    """The strip left of a sprite cut at its left column: its outer
    column profile laid along a path (see SPRITES). `under`: the
    background's strip at the sprite's rows; `base`: the background's
    column under the sprite's outer one; `diff`: where the frame is not
    the background's."""
    h, width = under.shape[:2]
    if "rows" in spec:
        r0, r1 = spec["rows"]
    else:
        rows = np.nonzero(diff[:, 0])[0]
        r0, r1 = int(rows.min()), int(rows.max()) + 1
    solid = r1 if spec.get("solid") is None else r0 + spec["solid"]
    slope = spec["slope"] if "slope" in spec else fitted_slope(diff, r0, r1)
    length = spec.get("length", width)
    # the outer column, the second shifted onto it (the path's slope)
    col = spr[:, 0].astype(np.float64)
    nxt = np.vstack([spr[1:, 1], spr[-1:, 1]]).astype(np.float64)
    profile = 0.5 * (col + nxt) if "rows" in spec else col
    ratio = np.clip(profile / np.maximum(base, 1.0), 0.0, 1.5)
    out = np.zeros((h, width, 3))
    on = np.zeros((h, width), bool)
    half = 0.5 * (r1 - r0)
    norm = np.hypot(1.0, slope)
    for k in range(1, width + 1):
        x = width - k
        shift = slope * k + spec["bend"] * k * k
        for y in range(h):
            src = y - shift
            if src < r0 or src > r1 - 1:
                continue
            # a round end, square to the path: away from its middle the
            # thing stops sooner
            off_x, off_y = k - 0.5, y + 0.5 - r0 - half
            along = (off_x + slope * off_y) / norm
            across = min(1.0, abs(off_y - slope * off_x) / norm / max(half / norm, 1.0))
            if along > length - min(length, half / norm) * (1.0 - np.sqrt(1.0 - across * across)):
                continue
            i = int(np.floor(src))
            t = src - i
            j = min(i + 1, r1 - 1)
            if src < solid:
                c = (1 - t) * profile[i] + t * profile[j]
            else:
                c = ((1 - t) * ratio[i] + t * ratio[j]) * under[y, x]
            out[y, x] = c
            on[y, x] = True
        if not on[:, x].any():
            break
    out += rng.normal(0.0, spec["noise"], out.shape[:2])[:, :, None]
    return np.clip(out, 0, 255), on


# The VCR's orange cables: (across, from -1 to 1; colour), read from the
# black jack's cable at the screen's edge and from the red one's, which
# runs down.
TUBE_EDGE = ((-1.0, (128, 52, 4)), (-0.8, (156, 68, 8)), (-0.5, (150, 64, 7)), (-0.3, (128, 52, 4)),
             (0.0, (108, 48, 4)), (0.3, (102, 44, 4)), (0.45, (84, 34, 4)), (0.6, (68, 28, 4)),
             (0.8, (52, 26, 6)), (1.0, (24, 10, 2)))
TUBE_END = ((-1.0, (100, 44, 4)), (-0.75, (128, 52, 4)), (-0.5, (156, 68, 8)), (-0.1, (168, 80, 14)),
            (0.2, (150, 64, 7)), (0.45, (128, 52, 4)), (0.7, (108, 48, 4)), (0.88, (68, 28, 4)),
            (1.0, (30, 14, 3)))
TUBE_STEPS = 4              # samples a pixel, each way


def tube_strip(under, spec):
    """The strip left of a cable cut at the left column (see SPRITES).
    `under`: the background's strip at the sprite's rows and the first
    columns of the picture that the strip covers."""
    h, width = under.shape[:2]
    edge = width - spec["inset"] + 0.5
    ds = 0.25
    a0 = np.arctan(spec["slope"])
    n = int((h + 24) / np.sin(a0) / ds)
    down = max(1.0, (h - spec["at"]) / np.sin(a0) / ds)     # steps to the bottom, about
    s = np.arange(n)
    share = np.clip(s / down, 0.0, 1.0)
    angle = a0 + np.radians(spec["turn"]) * share
    px = np.concatenate([edge + 8 * ds * np.arange(5, 0, -1) * np.cos(a0), edge - np.cumsum(np.cos(angle)) * ds])
    py = np.concatenate([spec["at"] - 8 * ds * np.arange(5, 0, -1) * np.sin(a0),
                         spec["at"] + np.cumsum(np.sin(angle)) * ds])
    angle = np.concatenate([np.full(5, a0), angle])
    share = np.concatenate([np.zeros(5), share])
    out = np.zeros((h, width, 3))
    on = np.zeros((h, width), bool)
    sub = (np.arange(TUBE_STEPS) + 0.5) / TUBE_STEPS
    r0, r1 = spec["radius"]
    dark, clear = spec["shadow"]
    pos0, col0 = np.array([p for p, _ in TUBE_EDGE]), np.array([c for _, c in TUBE_EDGE], float)
    pos1, col1 = np.array([p for p, _ in TUBE_END]), np.array([c for _, c in TUBE_END], float)
    for y in range(h):
        for x in range(width):
            total, cover, shade = np.zeros(3), 0, 0.0
            for fy in sub:
                for fx in sub:
                    dx, dy = x + fx - px, y + fy - py
                    i = int(np.argmin(dx * dx + dy * dy))
                    # across, positive on the right (in the shadow)
                    t = dx[i] * np.sin(angle[i]) + dy[i] * np.cos(angle[i])
                    r = r0 + (r1 - r0) * share[i]
                    if abs(t) <= r:
                        q = t / r
                        c = np.array([(1 - share[i]) * np.interp(q, pos0, col0[:, k])
                                      + share[i] * np.interp(q, pos1, col1[:, k]) for k in range(3)])
                        total += c
                        cover += 1
                    elif t > 0:
                        k = np.clip((t - r - dark) / (clear - dark), 0.0, 1.0)
                        shade += 1.0 - k * k * (3 - 2 * k)
            part = TUBE_STEPS * TUBE_STEPS
            if cover == 0 and shade / part < 0.02 and x < width - spec["inset"]:
                continue        # (the covered columns are painted all the way)
            free = part - cover
            light = 1.0 - 0.97 * (shade / free) if free else 0.0
            out[y, x] = (total + free * light * under[y, x]) / part
            on[y, x] = True
    return out, on


def glass_rows(under, bezel, top_from, bottom_to):
    """For each column of the background's strip, the first and last
    rows of a screen's glass between rows top_from and bottom_to: below
    the dark frame at the top, above the light rim at the bottom."""
    light = under @ LUMA
    tops, bottoms = [], []
    for x in range(under.shape[1]):
        c = light[:, x]
        t = top_from
        while t < bottom_to and c[t] <= bezel:
            t += 1
        b = bottom_to - 1
        while b > t and c[b] > 2 * bezel + 12:
            b -= 1
        tops.append(t)
        bottoms.append(b)
    return np.array(tops), np.array(bottoms)


def static_strip(spr, under, spec, rng):
    """The strip left of a lit screen of static (see SPRITES)."""
    h, width = under.shape[:2]
    light = spr @ LUMA
    near = spec["near"]
    lit = light[:, :near].max(axis=1) > 2 * spec["bezel"]
    s0, s1 = int(np.argmax(lit)), h - int(np.argmax(lit[::-1]))
    tops, bottoms = glass_rows(under, spec["bezel"], 0, h)
    # the static's own edges, carried along the glass's
    tops = tops - tops[-1] + s0
    bottoms = bottoms - bottoms[-1] + s1 - 1
    out = np.zeros((h, width, 3))
    on = np.zeros((h, width), bool)
    for x in range(width):
        for y in range(max(0, tops[x]), min(h, bottoms[x] + 1)):
            lo, hi = max(s0, y - spec["spread"]), min(s1, y + spec["spread"] + 1)
            if lo >= hi:
                continue
            out[y, x] = spr[rng.integers(lo, hi), rng.integers(0, near)]
            on[y, x] = True
    # the light of the static next to the edge, which can differ from
    # that of the `near` columns drawn from (a darker band at the edge)
    edge = blur_rows(light[:, :spec["edge"]].mean(axis=1)[:, None], spec["smooth"])[:, 0]
    drawn = blur_rows(light[:, :near].mean(axis=1)[:, None], spec["smooth"])[:, 0]
    out *= np.clip(edge / np.maximum(drawn, 1.0), 0.5, 1.5)[:, None, None]
    return np.clip(out, 0, 255), on


def carry_strip(spr, under, base, edge_ref, spec):
    """The strip left of a sprite whose outer column differs from the
    background's: the difference fades out over `reach` columns of
    `base` (the background's strip, or its redrawn part). `edge_ref`:
    the columns that `base` goes on from. The difference is taken over
    the outer `across` columns and smoothed over 3 rows (a single
    dithered column is noisy); `chroma` is the share of its colour that
    is kept (0: light only, against coloured streaks)."""
    h, width = under.shape[:2]
    n = spec.get("across", 1)
    d = spr[:, :n].astype(np.float64).mean(axis=1) - edge_ref[:, :n].mean(axis=1)
    if n > 1:
        d = np.vstack([d[:1], d, d[-1:]])
        d = 0.25 * d[:-2] + 0.5 * d[1:-1] + 0.25 * d[2:]
    light = (d @ LUMA)[:, None]
    d = light + spec.get("chroma", 1.0) * (d - light)
    k = np.arange(width, 0, -1) - 1.0            # columns out from the edge
    w = np.where(k < spec["reach"], 0.5 * (1.0 + np.cos(np.pi * k / spec["reach"])), 0.0)
    out = np.clip(base + d[:, None, :] * w[None, :, None], 0, 255)
    on = differs(out, under)
    return out, on


def transplant_strip(spr, mask, frame_bg, source, width):
    """The strip left of a sprite: the moving part of `source` (a frame
    of the same sprite, at the same place) moved onto this frame by the
    best shift, its pixels past the edge. `frame_bg`: the background
    under the frame."""
    src, src_mask = source
    part = src_mask & differs(src, frame_bg)
    here = mask & differs(spr, frame_bg)
    ys, xs = np.nonzero(part)
    best = None
    for dy in range(-12, 13):
        for dx in range(-48, 1):
            ty, tx = ys + dy, xs + dx
            inside = (ty >= 0) & (ty < spr.shape[0]) & (tx >= 0)
            if inside.sum() < 0.3 * len(ys):
                continue
            hit = here[ty[inside], tx[inside]]
            err = np.abs(spr[ty[inside], tx[inside]].astype(np.int32)
                         - src[ys[inside], xs[inside]].astype(np.int32)).sum(axis=1)
            score = err[hit].mean() + 200.0 * (1.0 - hit.mean()) if hit.any() else 1e9
            if best is None or score < best[0]:
                best = (score, dy, dx)
    _, dy, dx = best
    h = spr.shape[0]
    out = np.zeros((h, width, 3))
    on = np.zeros((h, width), bool)
    for y, x in zip(ys, xs):
        ty, tx = y + dy, x + dx
        if 0 <= ty < h and tx < 0 and tx + width >= 0:
            out[ty, width + tx] = src[y, x]
            on[ty, width + tx] = True
    return out, on


def cleared_strip(painter, bg, spec, frame_art, x, y, w, h):
    """The background's strip (left side) with the box `clear` redrawn by
    LaMa, the frame `frame_art` drawn over the background for context."""
    _, (r0, r1), (c0, c1), _ = spec["clear"]
    canvas = bg.copy()
    canvas[y:y + h, STRIP + x:STRIP + x + w] = frame_art
    top = max(0, r0 - 96)
    crop = canvas[top:min(bg.shape[0], r1 + 96), :STRIP + 160].copy()
    mask = np.zeros(crop.shape[:2], bool)
    mask[r0 - top:r1 - top, STRIP - c1:STRIP - c0] = True
    canvas[top:top + crop.shape[0], :STRIP + 160] = painter.layout(crop, mask)
    return canvas


def mirrored(a):
    return a[:, ::-1].copy()


def make_sprites(shots, idents, out):
    listing = sprite_list(shots)
    painter = None
    for ident in idents or sorted(SPRITES):
        spec = SPRITES[ident]
        frames = {f[0]: f for f in listing.get(ident, [])}
        for frame in sorted(frames):
            _, x, y, w, h, edges, behind, what = frames[frame]
            stem = os.path.join(shots, "%s_%d" % (ident, frame))
            spr = np.asarray(Image.open(stem + ".spr.ppm").convert("RGB"))
            mask = read_pgm(stem + ".mask.pgm") > 0
            bg = np.asarray(Image.open(os.path.join(shots, behind[2:] + ".art.ppm")).convert("RGB"))
            strips, insets, notes = {}, {}, []
            for side, at in (("left", 0), ("right", BASE_WIDTH - 1)):
                if x + (0 if side == "left" else w - 1) != at or not mask[:, at - x].any():
                    continue
                # work on the left side: a right side mirrored
                flip = mirrored if side == "right" else (lambda a: a)
                full = bg if side == "left" else mirrored(bg)
                sx = x if side == "left" else BASE_WIDTH - x - w
                s = flip(spr)
                m = flip(mask)
                frame_bg = full[y:y + h, STRIP + sx:STRIP + sx + w]
                diff = m & differs(s, frame_bg)
                if not diff[:, 0].any():
                    notes.append("%s: the background's" % side)
                    continue
                under = full[y:y + h, :STRIP].astype(np.float64)
                rng = np.random.default_rng(spec["seed"] * 1000 + frame)
                method = spec["method"]
                if method == "tube":
                    inset, tall = spec["inset"], h + spec["below"]
                    behind_it = full[y:y + tall, :STRIP + sx + inset].astype(np.float64)
                    strip, on = tube_strip(behind_it, spec)
                    on[:spec["inset_from"], STRIP:] = False
                    insets[side] = (np.clip(strip[:, STRIP:] + 0.5, 0, 255).astype(np.uint8), on[:, STRIP:])
                    strip, on = strip[:, :STRIP], on[:, :STRIP]
                elif method == "sweep":
                    strip, on = sweep_strip(s.astype(np.float64), under,
                                            full[y:y + h, STRIP + sx].astype(np.float64), spec, rng, diff)
                elif method == "static":
                    strip, on = static_strip(s.astype(np.float64), under, spec, rng)
                elif method == "carry":
                    base, ref = under, frame_bg.astype(np.float64)
                    if "clear" in spec and spec["clear"][0] == side:
                        if painter is None:
                            painter = Painter(DEFAULT_MODEL, 0.0)
                        src = spec["clear"][3]
                        src_spr = flip(np.asarray(Image.open(os.path.join(
                            shots, "%s_%d.spr.ppm" % (ident, src))).convert("RGB")))
                        canvas = cleared_strip(painter, full, spec, src_spr, sx, y, w, h)
                        base = canvas[y:y + h, :STRIP].astype(np.float64)
                        ref = src_spr.astype(np.float64)
                    strip, on = carry_strip(s, under, base, ref, spec)
                else:
                    src = os.path.join(shots, "%s_%d" % (ident, spec["source"]))
                    source = (flip(np.asarray(Image.open(src + ".spr.ppm").convert("RGB"))),
                              flip(read_pgm(src + ".mask.pgm") > 0))
                    strip, on = transplant_strip(s, m, frame_bg, source, STRIP)
                cols = np.nonzero(on.any(axis=0))[0]
                if not len(cols):
                    notes.append("%s: nothing to draw" % side)
                    continue
                width = STRIP - int(cols.min())
                art = np.where(on[:, :, None], np.clip(strip + 0.5, 0, 255), 0).astype(np.uint8)
                strips[side] = (flip(art[:, -width:]), flip((on * 255).astype(np.uint8)[:, -width:]))
                notes.append("%s: %s, %d columns, %d pixels" % (side, method, width, int(on.sum())))
            if not strips:
                print("%s frame %d: no strip (%s)" % (ident, frame, "; ".join(notes) or "no edge"))
                continue
            lw = strips["left"][0].shape[1] if "left" in strips else 0
            rw = strips["right"][0].shape[1] if "right" in strips else 0
            tall = h + spec.get("below", 0)
            art = np.zeros((tall, lw + w + rw, 3), np.uint8)
            mk = np.zeros((tall, lw + w + rw), np.uint8)
            art[:h, lw:lw + w] = spr
            mk[:h, lw:lw + w] = mask * 255
            if "left" in insets:
                # only what is painted of the frame's own columns goes in
                a, m = insets["left"]
                k = a.shape[1]
                art[:, lw:lw + k] = np.where(m[:, :, None], a, art[:, lw:lw + k])
                mk[:, lw:lw + k] = m * 255
            if lw:
                art[:, :lw], mk[:, :lw] = strips["left"]
            if rw:
                art[:, lw + w:], mk[:, lw + w:] = strips["right"]
            os.makedirs(out or shots, exist_ok=True)
            dest = os.path.join(out or shots, "%s_%d" % (ident, frame))
            Image.fromarray(art).save(dest + ".sprite.ppm")
            write_pgm(dest + ".sprite.pgm", mk)
            with open(dest + ".sprite.txt", "w") as f:
                f.write("outpaint.py %s strips (%s), seed %d; %s\n" % (
                    spec["method"], ", ".join("%s %s" % (k, v) for k, v in sorted(spec.items())
                                              if k not in ("method", "seed")),
                    spec["seed"], "; ".join(notes)))
                f.write("strips %d %d\n" % (lw, rw))
                if insets:
                    f.write("inset %d 0\n" % insets["left"][0].shape[1])
            print("%s frame %d: %s" % (ident, frame, "; ".join(notes)))


def print_sizes(shots, names):
    """For each join of the installed art (<name>.art.ppm), the size of
    the original's detail next to it and of the strip's (detail_size,
    over the outer SIZE_BLOCK columns of the strip)."""
    if not names:
        for line in open(os.path.join(shots, "screens.txt")):
            line = line.split("#", 1)[0].strip()
            if line:
                names.append(os.path.splitext(line.split(":")[2])[0])
    for name in names:
        art = np.asarray(Image.open(os.path.join(shots, name + ".art.ppm")).convert("RGB"))
        band = band_of(art[:, STRIP:STRIP + BASE_WIDTH])
        if band is None:
            continue
        light = art[band[0]:band[1]].astype(np.float64) @ LUMA
        for label, ref, strip in (
                ("left", light[:, STRIP + SIZE_GAP:STRIP + SIZE_GAP + SIZE_BLOCK], light[:, :SIZE_BLOCK]),
                ("right", light[:, STRIP + BASE_WIDTH - SIZE_GAP - SIZE_BLOCK:STRIP + BASE_WIDTH - SIZE_GAP],
                 light[:, WIDE_WIDTH - SIZE_BLOCK:])):
            want, have = detail_size(ref), detail_size(strip)
            if want and have:
                print("%s %s: original %.1f px, strip %.1f px, ratio %.2f" % (name, label, want, have, have / want))


def main(argv):
    opts = dict(seed=1, steps=40, guidance=6.0, strength=0.7, candidates=1, model=DEFAULT_MODEL, dry=False, out=None, grain=1.0,
                cache=None, lama_join=LAMA_JOIN)
    names = []
    if not argv:
        raise SystemExit(__doc__)
    shots = argv[0]
    for arg in argv[1:]:
        if arg.startswith("--"):
            key, _, value = arg[2:].partition("=")
            key = key.replace("-", "_")
            if key == "dry":
                opts["dry"] = True
            elif key == "sprites":
                opts["sprites"] = True
            elif key == "sizes":
                opts["sizes"] = True
            elif key in ("seed", "steps", "candidates", "lama_join"):
                opts[key] = int(value)
            elif key in ("guidance", "strength"):
                opts[key] = float(value)
            elif key in ("model", "out", "cache"):
                opts[key] = value
            elif key == "grain":
                opts[key] = float(value)
            else:
                raise SystemExit("unknown option %s" % arg)
        else:
            names.append(arg)
    if opts.get("sprites"):
        make_sprites(shots, names, opts["out"])
        return
    if opts.get("sizes"):
        print_sizes(shots, names)
        return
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
            if any(PROMPTS.get(name, {}).get("inset", (0, 0))):
                f.write("inset %d %d\n" % tuple(PROMPTS[name]["inset"]))
        print("  join L %.2f R %.2f, inner %.2f %.2f, %.0f s" % (j[0], j[1], j[2], j[3], time.time() - t))


if __name__ == "__main__":
    main(sys.argv[1:])
