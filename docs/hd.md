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
                                    # (with tools/hd_palettes.txt)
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

`run` picks the hardware: an NVIDIA GPU (CUDA, not tested), an Apple GPU
(MPS), else the processor; `--device cuda|mps|cpu` chooses. The processor
gives the same images to within 1 level, at about 180 s per input Mpx on
the computer below (a sample of 15 frames), against 8.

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
| 0x04 | u32 | version, 2 (the engine also reads 1) |
| 0x08 | u32 | entry count |
| 0x0C | u32 | scale, 2 |

Then the entries, 28 bytes each, sorted by resource id, then frame,
then palette. In version 2 a frame may have several entries, one per
palette it is shown under (see "Palettes" below); in version 1 it has
one:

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
  colours from the entry's palette to the one in use. Of a frame's
  entries, it draws the one whose palette maps onto the palette shown
  with the least error.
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
| in the pack | 3,330 | 38,403 (39,671 images) | 356.9 |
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

The pack is 1.93 GB: 39,671 QOI images (35,470 with alpha) of 38,403
frames, 1,507 Mpx at 2x, about 1.3 bytes a pixel. 98 graphics (1,268
frames) have images under two or three palettes (see "Palettes"). The
cache of PNG frames it is built from is 2.8 GB on disk.

### Palettes

No graphic in the data has its own palette: all 69 palettes are separate
resources without frames. So each graphic is given the palette that
shows it, by `inventory`:

1. **Named by the data or the code**, 2,856 graphics:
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

4. **Seen under**, 244 graphics: the palette the game really shows
   them under, from `tools/hd_palettes.txt` (made by `usage`, below);
   98 of them, and 7 others, also have images under other palettes.
   Some scenes show another palette than their WorldStats +0x60:
   - scene 12: its entry script (script 1, opcode 0x57) loads
     0x800C018F (the scene's graphic 18) for the oracle's cave, and
     scripts 15, 26 and 125 switch between it and 0x800C0014 for the
     village. 36 graphics shown only in the cave take 0x800C018F: its
     objects, Max's cave animations, and the portraits 0x800C0181 and
     0x800C01AF. The background (0x800C0000) and 6 actors drawn in both
     (0x800C00A0, 0x800C0133 .. 35, 0x800C0137, 0x800C013A) keep
     0x800C0014 and have images under 0x800C018F too;
   - scene 13: chapter 9's code (`chapter9.c`, `palette`) puts the
     player's palette, 0x800D019D .. 9F (the scene's graphics 0 .. 2),
     in place of 0x800D0014, which is never shown. 199 graphics take the
     player's palette they are drawn under most; 91 of them, the
     background and the graphics shared by the players, have images
     under the other players' palettes too;
   - 9 others: the VCR's 0x800500B8 and the wheel's 0x800900C4 .. CB,
     shown only in their puzzles.

   The area palettes (WorldStats actions +0x98, `world_scene_palette`)
   change nothing: they are within the engine's affine fit of their
   scene's palette (RMS 3 to 10 of 255), but for scene 14's three dark
   areas behind the closet door (0x800E001F, 12.6), where the engine
   filters. Scenes 12 and 13 have none.

5. **Several palettes.** Where a scene shows a frame under palettes
   that no affine map joins (RMS above 12, the engine's limit), one
   image cannot serve them all: the engine would filter the frame under
   the others. Scene 13's three players' palettes are 14 to 18 apart,
   and the background and the shared graphics are drawn under any of
   them (the background: 40 % 0x800D019D, 35 % 0x800D019F, 25 %
   0x800D019E); scene 12's cave and village palettes are 27.8 apart.
   Such a graphic has an image under each (the extra palettes of its
   line in `tools/hd_palettes.txt`), and the engine draws the one that
   fits the palette shown best. With them, the pack covers all the
   pixels the walkthroughs draw in every scene (before: 42 % in scene
   13, 95 % in scene 12).

### Which palette is seen: `usage`

`usage` reads logs of what the engine drew under which palette and
writes `tools/hd_palettes.txt`: the graphics whose palettes are not the
one `inventory` finds, a line each, `id palette [palette ...]`, the
main palette first.
Each line of a log is `id palette pixels` (hex, hex, decimal): the
pixels of graphic `id` drawn while `palette` was the last palette loaded
(`screen_load_palette`) or faded to (`screen_fade_to_palette`), over a
run. A graphic takes the palette that lets the engine draw it for the
most pixels: the candidate whose affine fit to the palette shown is
within 12 for the most drawn pixels. Then, while the palettes it is
drawn under that none taken fits hold more than 1 % of its pixels, it
also takes the one that covers most of them. Scene 13's player palettes
go together: a graphic that takes two takes the third, as any player
may see what another sees.

The logs come from the walkthroughs (`--walkthrough=1` .. `9`, each
`c<N>.log`; only the chapter's own scenes count, not the next scene it
waits in at the end), with the engine's debug export
`SANITARIUM_HD_USAGE=<file>` (`src/hd.c`): with HD on, it counts the
pixels of each frame drawn per (graphic, palette last loaded or faded
to) and writes the counts at exit. `inventory` keeps the palette it
found before the table (`found` in `inventory.json`), so `usage` needs
no run without the table. Then (3 minutes for the walkthroughs, run side
by side):

```sh
mkdir -p backup/hd-cache/usage
for c in 1 2 3 4 5 6 7 8 9; do
  SANITARIUM_HD_USAGE=backup/hd-cache/usage/c$c.log \
    ./sanitarium --hd --debug --walkthrough=$c --shot=/tmp/w$c.ppm --mute &
done; wait
$PY tools/hd_pack.py inventory
$PY tools/hd_pack.py usage backup/hd-cache/usage/c*.log
$PY tools/hd_pack.py inventory                   # with the new table
$PY tools/hd_pack.py run && $PY tools/hd_pack.py build
```

`run` makes only the images not in the cache: the 1,268 frames of the
extra palettes took 3.6 minutes.

The walkthroughs play the shortest way through; a player who looks
around draws other proportions, but the cave, the village and the
puzzles are the same.

Left as they are, and worth a look:

- 0x800900D2 (115 x 198, scene 9), 0x800C019D and 0x800C019E (10 x
  10, scene 12): their palettes score within 5 %, and nothing before
  them settles it; they keep the scene's palette (no walkthrough draws
  them).
- No graphic is shown by two scenes with different palettes.
- Chapter 5 flashes to 0x8001003B, and the writings' wall dims to
  0x800B011B: the engine maps or filters these moments.
- Scene 12's statue 0x800C0139 is drawn only under the village palette
  in the walkthrough; run with `--scene=12 --script=26` it shows under
  the cave's and is filtered (0.7 % of the frame).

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

The movies are not in the pack: they have files of their own, below.

## Movies

The HD movies, `data/HDMovies/MOVnnn.hdm`, hold every frame of a movie
at twice the size the player sees: 1280 x 640 for the 640 x 320
picture. They are made like the pack, on the owner's computer, and stay
there (`data/` is never published). The engine plays the sound, the
timing and the captions from the original SMK as before and takes each
frame's picture from the HD file (see
[hd-engine.md](hd-engine.md#movies)).

### Making them

```sh
PY=.venv-outpaint/bin/python
$PY tools/hd_movies.py run          # upscales into backup/hd-movies/
$PY tools/hd_movies.py build        # writes data/HDMovies/MOVnnn.hdm
$PY tools/hd_movies.py check        # parses them, decodes a few frames
```

`--movies 0,1,3` picks the movies; the default is all of them
below. `run` exports each movie's frames with the engine
(`sanitarium --movie-frames=<n>:<folder>`, the indices and the palette
each frame is shown with), then makes each frame:

1. The 640 x 160 picture (shown with each line twice) is stretched to
   640 x 320 with Lanczos in y only, so the model sees square pixels.
   MOV000 is 640 x 320 already.
2. Cleaned (`clean`):
   - **De-dither.** The movies were dithered with a checkerboard at
     640 x 320, and the interlaced ones then lost every other row. What
     is left is vertical stripes 1 pixel wide: across, a strong peak at
     the Nyquist frequency (MOV003: 248 against 97 at mid band), and
     none down. MOV000, which is not interlaced, has it both ways. The
     model sharpened these stripes into ridges, worse than the original.
     A [1 2 1] / 4 filter across (and down for MOV000) removes exactly
     that pattern. It is mixed in where it changes a pixel by less than
     12 levels, and faded out by 28, so the film scratches and edges stay.
   - **Deband.** A Gaussian blur (sigma 1.2) is mixed in where the
     picture is within 2 levels of it, and faded out by 5. This turns
     the palette's bands into gradients and leaves anything with
     contrast alone. A stronger setting (3 to 7, sigma 1.6) made the
     sepia movies' grain look painted.
3. Real-ESRGAN x4plus at 4x, on the whole frame (no tiles), in half
   precision; an area filter down to 2x.
4. The tone restore, as for the pack, against the cleaned frame.
5. A baseline JPEG, 4:2:0, quality 85, Huffman tables optimised
   (Pillow), written to `backup/hd-movies/MOVnnn/v2/NNNNN.jpg`. Each
   version of the processing has its own folder (`PIPELINE`), so a
   change never mixes frames.

A frame already in the cache is not made again, so a stopped run goes
on. A frame whose pixels and palette are the same as an earlier frame's
is not made at all: it takes the earlier frame's JPEG (`same.txt`).
The fades in the movies are palette changes in the SMK, so each frame
is made with its own palette and the fades are in the JPEGs.

### The movies

Every movie the game plays, found by reading every script of every
scene for opcode 0x2D, every conversation script (SNTRM.DAT's
encounters, opcode 23) and `viewer.c` (the logo, `Game_playIntro`).
All 40 files in Vids/ are played; the numbers missing up to 48 (11,
14, 18, 24, 30 .. 32, 38, 40) have no file. The menu's list of movies
plays the same files.

They were made in two runs: the movies of a new game and of chapters
1 and 2 first, then the others.

| Movie | Played by | Frames | Repeats | Size |
|---|---|---|---|---|
| MOV000 | the start: the logos (640 x 320, not interlaced) | 582 | 139 | 24.9 MB |
| MOV001 | a new game: the opening | 883 | 219 | 40.2 MB |
| MOV003 | scene 5, script 37: the angel, the end of chapter 1 | 965 | 28 | 73.0 MB |
| MOV002 | scene 6, script 120 | 618 | 2 | 65.9 MB |
| MOV004 | scene 6, scripts 23, 24, 106 (the children) | 154 | 1 | 14.8 MB |
| MOV005 | scene 6, script 11 | 151 | 1 | 6.6 MB |
| MOV006 | scene 6, script 44 (the cemetery) | 320 | 1 | 32.1 MB |
| MOV007 | scene 6, scripts 23 .. 198 | 50 | 0 | 2.4 MB |
| MOV008 | scene 6, scripts 23 .. 198 | 154 | 1 | 12.4 MB |
| MOV009 | scene 6, scripts 23 .. 198 | 254 | 2 | 20.7 MB |
| MOV010 | scene 6, scripts 108, 109 | 126 | 0 | 12.0 MB |
| MOV012 | scene 6, script 149: the end of chapter 2 | 191 | 37 | 6.7 MB |
| MOV013 | encounter 36 (a talk) | 274 | 47 | 26.1 MB |
| MOV015 | scene 7 | 127 | 4 | 9.5 MB |
| MOV016 | scene 7 | 1507 | 18 | 97.2 MB |
| MOV017 | scene 8 | 126 | 0 | 7.5 MB |
| MOV019 | encounter 48 (a talk) | 149 | 0 | 9.5 MB |
| MOV020 | scene 8 | 316 | 10 | 32.4 MB |
| MOV021 | scene 8 | 225 | 47 | 15.8 MB |
| MOV022 | scene 8 | 548 | 8 | 35.6 MB |
| MOV023 | scene 8 | 372 | 12 | 19.3 MB |
| MOV025 | scene 14 | 494 | 0 | 39.4 MB |
| MOV026 | scene 9 | 945 | 16 | 77.1 MB |
| MOV027 | scene 9 | 600 | 45 | 41.8 MB |
| MOV028 | scene 9 | 1293 | 23 | 68.7 MB |
| MOV029 | scene 10 | 1612 | 3 | 141.3 MB |
| MOV033 | scene 10 | 518 | 23 | 29.8 MB |
| MOV034 | scene 10 | 817 | 66 | 55.0 MB |
| MOV035 | scene 10 | 779 | 15 | 47.2 MB |
| MOV036 | encounter 67 (a talk) | 155 | 8 | 7.5 MB |
| MOV037 | encounter 67 (a talk) | 257 | 13 | 15.8 MB |
| MOV039 | scene 11 | 1515 | 0 | 111.1 MB |
| MOV041 | scene 12 | 507 | 34 | 26.8 MB |
| MOV042 | scene 12 | 386 | 15 | 27.1 MB |
| MOV043 | scene 12 | 2023 | 8 | 121.2 MB |
| MOV044 | scene 16 | 2673 | 64 | 163.3 MB |
| MOV045 | scene 13 | 1012 | 0 | 63.8 MB |
| MOV046 | scene 17: the ending | 1148 | 39 | 76.8 MB |
| MOV047 | scene 12 | 267 | 11 | 20.1 MB |
| MOV048 | scene 10 | 239 | 21 | 15.7 MB |
| | | 25,332 | 981 | 1.71 GB |

Scene 6 also plays MOV001 again (script 120), scene 12 MOV003, and
scenes 12 and 16 MOV007 .. 009.

On an Apple M5 Pro, `run` took 54 minutes for the first 4,017
distinct frames with the GPU free (0.65 to 0.8 s a frame), and 221
minutes for the other 20,334 with another job on the GPU part of the
time (0.65 s a frame alone). The JPEGs are 44 to 115 KB a frame, about
70 KB on average with the repeats: 1.71 GB in all (1.6 GiB on disk)
for the 746 MB of SMK. The cleaned frames compress better: the first
set was 418 MB without the cleaning, 312 MB with it. The cache
(`backup/hd-movies/`, the exported frames and the JPEGs of each
version) is 4.9 GB; only `data/HDMovies/` is needed to play.

### The format

`MOVnnn.hdm`, little endian.

Header, 32 bytes:

| Offset | Type | |
|---|---|---|
| 0x00 | char[4] | `SANM` |
| 0x04 | u32 | version, 1 |
| 0x08 | u16 | width (1280) |
| 0x0A | u16 | height (640) |
| 0x0C | u32 | frame count, the SMK's |
| 0x10 | u32 | microseconds a frame, the SMK's (66,660: 15 a second) |
| 0x14 | u32 | the movie's number |
| 0x18 | u32 | flags, 0 |
| 0x1C | u32 | reserved, 0 |

Then the index, 8 bytes a frame: u32 offset of the frame's JPEG from
the start of the file, u32 its size. Frames that repeat an earlier one
have its offset and size. Then the JPEGs, one for each distinct frame:
baseline (SOF0), YCbCr 4:2:0, no restart markers (the engine's decoder
reads them anyway). The engine needs the same frame count as the SMK;
the timing stays the SMK's.

### What is left

Seen on comparison sheets of 3 frames of each movie (the 8 bit frame
at 2x beside the HD one): no stripes, no halos, colours and placement
as the 8 bit frame. Two things come from the source and stay:

- Thin red fringes on the edges of dark figures (MOV029, MOV033,
  MOV034): the SMK has them.
- Where the dither has more contrast than the de-dither's gate (28
  levels), it stays as a fine texture, for example round the eyes in
  MOV019.
