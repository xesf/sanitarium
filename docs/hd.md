# The HD pack

The HD pack, `data/HD.pak`, holds every still graphic of the game at
twice its size (2x), in true colour: the backgrounds, the sprites, the
puzzles, the menus and the titles. The engine draws the game at 1280 x
960 (the 4:3 view) from it; see `src/hd.h` for how. Without the pack the
engine scales the 8 bit frame itself.

The pack is made on the owner's computer, from the owner's copy of the
game, by an image model that runs there. It is not shipped.

## Rules

- **Local only.** The pack is made from the game's own pictures, so it
  is the game's art: it stays on the computer of the person who owns the
  game, like the game data. It is never committed, uploaded or shared,
  and neither is the cache it is built from (`data/` and `backup/` are
  never published).
- **No image leaves the computer.** The model runs locally (PyTorch on
  the GPU). Only the model's weights are downloaded, once.
- **The models' licences.** The pack is made with Real-ESRGAN x4plus
  (Xintao Wang et al., BSD 3-Clause licence). The pilot also tried
  models under non-commercial licences (4x-UltraSharp, CC BY-NC-SA 4.0);
  they are not used for the pack.
- The tools are ours and are in git (`tools/hd_pack.py`,
  `tools/upscale_pilot.py`); the weights are not (keep them in
  `backup/models/`).

## Building the pack

Once, a Python environment with PyTorch (it is in `.gitignore`; the same
one as `tools/outpaint.py`) and the model:

```sh
python3 -m venv .venv-outpaint
.venv-outpaint/bin/pip install torch spandrel opencv-python pillow numpy
mkdir -p backup/models
curl -L -o backup/models/RealESRGAN_x4plus.pth \
  https://github.com/xinntao/Real-ESRGAN/releases/download/v0.1.0/RealESRGAN_x4plus.pth
```

Then:

```sh
PY=.venv-outpaint/bin/python
$PY tools/hd_pack.py inventory      # 20 s: the graphics and their palettes
$PY tools/hd_pack.py run            # 47 min: upscales into backup/hd-cache/
$PY tools/hd_pack.py build          # 3.5 min: writes data/HD.pak
$PY tools/hd_pack.py check          # parses it, decodes a sample back
```

`run` writes each frame to `backup/hd-cache/frames/<id>/<frame>_<palette>.png`
and skips the frames already there, so a stopped run goes on where it
stopped. It logs its progress and the time left to stdout and to
`backup/hd-cache/run.log`. To run it in the background:
`nohup $PY -u tools/hd_pack.py run > backup/hd-cache/run.out 2>&1 &`.
After a change to the processing, delete `backup/hd-cache/frames/`.

`sheets --out-dir DIR --ids 80050000,80050071 --random 10` writes 1:1
sheets of the original (2x, nearest) beside the HD frames, to check by
eye.

Timings on an Apple M5 Pro (MPS):

| Step | Time |
|---|---|
| inventory | 20 s |
| run, the whole game (357 Mpx at 1x) | 47 min, about 8 s per input Mpx with the overheads |
| build | 3.5 min |
| check | 15 s |

`tools/upscale_pilot.py` is the pilot that compared the models (see
"Why this model" below). It is not needed to build the pack.

## The format

`HD.pak`, little endian.

Header, 16 bytes:

| Offset | Type | |
|---|---|---|
| 0x00 | char[4] | `SANH` |
| 0x04 | u32 | version, 1 |
| 0x08 | u32 | entry count |
| 0x0C | u32 | scale, 2 |

Then the entries, 28 bytes each, sorted by resource id, then frame:

| Offset | Type | |
|---|---|---|
| 0x00 | u32 | resource id (`0x8PPPNNNN`, as in the game) |
| 0x04 | u32 | frame |
| 0x08 | u16 | width: the original frame's width times the scale |
| 0x0A | u16 | height: the original frame's height times the scale |
| 0x0C | u32 | palette: the resource id of the palette the colours were made with |
| 0x10 | u32 | flags: bit 0, the image has alpha |
| 0x14 | u32 | offset of the image, from the start of the file |
| 0x18 | u32 | size of the image in bytes |

Then the images: one standard [QOI](https://qoiformat.org) image per
entry, of the entry's width and height, with 3 channels (RGB), or 4
(RGBA) when flag 0 is set. The colour space byte is 0 (sRGB).

- **Placement.** The image covers the original frame's rectangle times
  the scale: its x, y offset in the graphic times 2, its size times 2.
  A graphic drawn mirrored is mirrored by the engine.
- **Colours.** The RGB values are final for the entry's palette, as
  `graphic_palette` sets it (6 bit values times 4, black at 0, white at
  255). When the game shows the graphic with another palette (a fade, a
  flash, an area's lighter or darker palette), the engine maps the
  colours from the entry's palette to the one in use.
- **Transparency.** An image has alpha when its frame has transparent
  pixels (index 0, the colour key). Transparent pixels have alpha 0 and
  RGB 0; sprite outlines have a soft edge of about 1 pixel. Opaque
  graphics (backgrounds, the 640 x 480 screens, the titles, the title
  spinner) are RGB, even where they hold index 0.
- **Shadows.** The game draws an actor's shadow as a checker of an
  opaque near-black index (see "Shadows" below). In the pack the shadow
  is black at alpha 128 (about half), as one smooth area, under the
  sprite.
- Frames of width or height 0, fonts, cursors and palettes have no
  entry. A graphic or frame without an entry is drawn by the engine's
  own 2x filter.

## What is in it

The RES files hold 3,814 graphics with 53,799 frames, 360.1 million
pixels in all. The pack has:

| | Graphics | Frames | Mpx at 1x |
|---|---|---|---|
| in the pack | 3,330 | 38,403 | 356.9 |
| skipped: fonts | 56 | 13,579 | 1.4 |
| skipped: cursors | 358 | 1,755 | 1.8 |
| skipped: palettes (no frames) | 69 | 0 | 0 |
| skipped: frames of size 0 | 1 graphic, and 61 frames of others | 62 | 0 |

Fonts (a frame per character: 200 frames or more of at most 32 pixels,
the scenes' WorldStats +0x54..0x5C, and chapter 2's creature fonts, the
scene's graphics 35..37) are left to the engine, which keeps the text
sharp itself. Cursors (flag 0x1000, the scenes' cursor slots +0x20, the
item cursors, chapter 2's creature cursors 20..30, and pack 18's
0x8012000E..10) are optional and left out.

The pack is 1.82 GB: 38,403 QOI images (34,207 with alpha), 1,428 Mpx at 2x, about 1.3 bytes a pixel. The cache of PNG frames it is built from is 2.4 GB.

### Palettes

No graphic in the data has its own palette: all 69 palettes are separate
resources without frames. So each graphic is given the palette that
shows it, by `inventory`:

1. **Named by the data or the code**, 3,100 graphics:
   - a scene's background, objects (and their random graphics), actors
     (all 55 animation slots), inventory icons and the dialogue box: the
     scene's palette (WorldStats +0x60);
   - a scene's title: its title palette (+0x2BC);
   - the menu's screens and icons: 0x80010011; the credits (0x80010017,
     0x80010018): 0x8001001A; the credits after the end (0x80010021):
     0x8001001F;
   - the rain (0x8001003A, chapter 5): scene 9's palette;
   - InsertCD's screens, 0x80120008 .. 0A: 0x8012000B .. 0D (the image
     is the CD number + 0x80120007, the palette + 0x8012000A, at
     0x41B970);
   - the title spinner (0x80120011): scene 5's title palette (the titles'
     palettes are alike).
2. **Chosen by the picture**, 230 graphics: the scenes' own graphics
   (WorldStats +0x128: the puzzles, the dialogue portraits) and the
   graphics nothing names. Each candidate palette (the scene's, its
   areas', its own graphics' palettes, the palettes in its pack) is tried
   on up to 6 frames, and the one that gives the smoothest picture wins:
   the mean colour step between neighbouring pixels over the mean step
   between random pixels. A wrong palette scatters neighbouring indexes
   over unrelated colours. The scene's palette is kept unless another is
   15 % smoother. Title palettes are left out here: they are sepia ramps,
   which make any picture look smooth, and so is the writings' dim
   light (0x800B011B), which only flickers over their palette.
3. **Ties**, 22 graphics where two palettes of another layout score
   within 5 %: they take the palette of the graphic before them in the
   pack that was decided clearly, because a puzzle's graphics follow its
   background in the pack (for example, the tic tac toe of scene 6 is
   0x80060269 .. 0x80060275, with its palette 0x8006026C at the scene's
   graphic 3). 19 of them were settled this way; the other 3 keep the
   scene's palette.

This finds every puzzle's palette as the puzzle's code loads it
(`src/puzzles/*.c`), which checks the method:

| Palette | Scene graphic | Puzzle | Graphics |
|---|---|---|---|
| 0x800500B7 | 29 | the VCR | 0x8005009A .. B5 |
| 0x8006026C | 3 | tic tac toe | 0x80060269 .. 75, and the 640 x 480 0x8006027A |
| 0x80060277 | 14 | the lock | 0x80060276 .. 94 |
| 0x80070163 | 0 | the pipes | 0x80070164 .. 8F |
| 0x8009008C | 1 | the wheel | 0x8009008B .. C1 |
| 0x800900AB | 32 | the boards | 0x800900AA, C2, C3 |
| 0x800A0171 | 9 | the hive machine | 0x800A0170 .. 7E, 0x800A01BC |
| 0x800A0185 | 29 | the hive control | 0x800A0184 .. B0 |
| 0x800B011E | 10 | the writings | 0x800B0119 .. 1D |
| 0x800B0120 | 20 | the morgue door | 0x800B011F .. 2C |
| 0x800B0135 | 41 | the time machine | 0x800B012E .. 41 |
| 0x800C01A3 | 39 | the fisherman | 0x800C01A2 .. AA, 0x800C0159 |
| 0x800E0121 | 6 | the clock | 0x800E011B .. 20 |

It also gives some dialogue portraits their own palette: scene 12's
0x800C0181 and 0x800C01AF take 0x800C018F (the scene's graphic 18).

Left as they are, and worth a look:

- 0x800900D2 (115 x 198, scene 9), 0x800C019D and 0x800C019E (10 x
  10, scene 12): their palettes score within 5 %, and nothing before
  them settles it; they keep the scene's palette.
- The portraits' palettes (scene 12's 0x800C018F) are chosen by the
  picture only; nothing in the code names them yet.
- No graphic is shown by two scenes with different palettes.
- Some scenes change their palette while they run: chapter 9 (scene
  13) has a palette per player, chapter 5 flashes to 0x8001003B, and
  areas have lighter or darker palettes. These are variants of the
  scene's palette; the pack uses the scene's, and the engine maps the
  colours to the palette in use.

`inventory` prints every decision that was not named by the data, with
the scores, and writes them to `backup/hd-cache/inventory.json`.

## How each frame is made

The pilot's choice (see below), for every frame:

- **Opaque images** (backgrounds, screens, titles): the RGB picture,
  with 8 pixels of mirrored border for context, goes through Real-ESRGAN
  x4plus at 4x, is reduced to 2x with an area filter, then gets the tone
  restore, and the border is cut off.
- **Tone restore.** The model darkens shadows and shifts colours a
  little. Tone restore puts back the original's low frequencies: it adds
  `upscale(blur(original) - blur(down(output)))`, with a Gaussian of
  sigma 1.5 at 1x. The model's detail stays; the tone and colour are the
  original's.
- **Large images** go through the model in tiles of 512 pixels with a
  32 pixel overlap, blended with linear ramps, so the tiles leave no
  seams (the largest background is 2879 x 1313).
- **Sprites** (frames with transparent pixels): the transparent pixels
  are filled with the colours of the nearest opaque ones (12 rounds of
  growing), so the model sees no key colour at the outline. The RGB is
  upscaled as above. The mask is upscaled with Lanczos and its contrast
  doubled around 0.5, which gives a soft edge of about 1 pixel.
- **Animation.** Each frame is made on its own, the same way, so a
  pixel that does not move keeps its colour; identical frames are made
  once. The pilot measured the flicker of Max's walk at about 1 % of
  full scale, invisible at 15 frames a second.
- The model runs in half precision (16 bit floats). It is 1.6 times
  faster on MPS and changes the 4x output by 0.06 levels of 255 on
  average.

### Shadows

The engine has no shadow index or shadow drawing of its own
(`src/screen.c` draws a sprite's pixels as they are, index 0 left out).
The shadows are in the sprites' pixels: a checker of a near-black index,
solid in places. For Max this is index 254 (RGB 8, 12, 12); other actors
use other indexes (228 in scene 7, 229 and 252 in scene 10, and so on),
so the rule is found from the pixels, not from an index:

1. The checker: pixels of a near-black colour (each channel below 40)
   with at least three of their four neighbours transparent (the dither
   is not always a perfect checker), in groups (connected diagonally)
   of at least 8 pixels.
2. The shadow grows from the checker through pixels of the checker's
   own indexes, up to 12 steps: this takes in the solid parts, such as
   the floor seen between Max's legs, but not the dark detail of the
   body further up.
3. The shadow pixels are taken out of the sprite before the upscale. The
   shadow's area is closed (the checker's holes filled), scaled up and
   softened (Gaussian, sigma 1 at 2x), and becomes black at alpha 128.
   The sprite is put over it: where the sprite's soft edge covers the
   shadow, the two blend.

Solid dark parts of another index next to a shadow stay opaque, as in
the original (under Grimwall's body in some frames of scene 10).

## Why this model

`tools/upscale_pilot.py` compared seven models and three filters on the
tower background, the VCR, a menu screen, a title and Max's walk, by eye
and by numbers (the tone shift in shadows, the flicker between frames).

- **Real-ESRGAN x4plus** (BSD 3-Clause), at 4x then reduced to 2x, with
  tone restore: crisp edges and text, the dither gone, the original's
  shadows and colours. It redraws eyes in close-up faces a little, and
  simplifies fine stone into flat cells. About 5 s per input megapixel
  here, in half precision.
- 4x-UltraSharp: the most faithful texture, but grain remains, and its
  licence is non-commercial share-alike.
- 4xNomos8kSC: soft and safe, like a good Lanczos.
- Real-ESRGAN x2plus: blurrier, and the most flicker.
- SwinIR-M x2: harsh eyes and invented texture, 2.5 times slower.
- Lanczos, with or without removing the dither first: no artifacts and
  no gain; the dither just gets bigger.

The movies are not in the pack. The pilot's findings for them
(Real-ESRGAN per frame with tone restore, stored as motion JPEG) are a
separate step.
