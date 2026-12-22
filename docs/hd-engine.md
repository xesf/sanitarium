# The HD mode: the engine side

The HD mode shows the game at twice its size (1536 x 960 at 16:10,
1708 x 960 at 16:9, 1280 x 960 at 4:3) in true colour, from the HD pack
(`data/HD.pak`, see [hd.md](hd.md) for the pack and how it is made).
Game logic, positions, timing and the views do not change: without the
pack, or with the mode off, the game is the 8 bit game.

The code is `src/hd.h`, `src/hd.c` (the HD frame) and `src/hdpack.c`
(the pack, the QOI decoder, the cache), with hooks in `src/screen.c`.

## Turning it on

- The setting "HD Art" (Options, Monitor Settings), shown when there is
  a pack. Saved in `config.ini`, `[Port] HD Art=TRUE`, `FALSE` or
  `AUTO` (the default: on when there is a pack).
- `--hd` and `--no-hd` override the setting for one run.
- `SANITARIUM_HD=<file>` reads another pack than `data/HD.pak`.
- A `--shot` is in the 8 bit mode unless it has `--hd`; with `--hd` it
  writes the HD frame. `make shots` also hides any pack (as it hides the
  extension art), so its shots stay those of the 8 bit frame.

## How a frame is made

The game draws its 8 bit frame exactly as before. In the HD mode each
blit in `screen.c` also writes, for every pixel it changes, a *layer
record* (`struct hd_layers`, one per pixel of the 8 bit output):

| Field | |
|---|---|
| `shadow` | the colour index the draw left |
| `top` | the draw: which pack image, where its frame's corner is, mirrored or not, which translucency table (`hd_op`, 0 for none) |
| `under` | the draw under it, kept for soft edges and translucency |
| `under_index` | the colour index under it |
| `src` | the source index of a translucent draw |

When the frame is shown (`hd_compose`, from `screen_present` and
`screen_write_ppm`), each 8 bit pixel becomes 2 x 2 HD pixels:

- **A record whose `shadow` is still the pixel's colour, of a pack
  image:** the same place of the image at 2x, mirrored as the draw was.
  So the draw order, the clipping (the scene rects, the black sides of
  narrow rooms), the masks that put actors behind objects, the colour
  key and the camera's position are the 8 bit frame's, pixel for pixel.
- **Soft edges.** Where the image has alpha below 255, it is blended
  over the layer under. A sprite's image may cover pixels its frame
  leaves see-through (its soft outline, the checker holes of a shadow):
  those pixels get the record too, without changing the 8 bit pixel.
- **Translucency** (`screen_draw_trans`, the dimmed caption box of the
  conversations, `screen_draw_crossfade`): the 8 bit tables have no
  meaning in true colour, so each table is fitted, by least squares
  over the palette shown, with `out = a * source + b * under + k` per
  channel, and that blend is applied to the HD source and the HD layer
  under it. The caption box's layer under is the scene's background
  image, read where the blend reads it.
- **Text, the cursor, filled boxes and lines:** 2 x 2 blocks of the
  pixel's colour, so they stay sharp (`screen_hd_block`). The pack has
  no fonts or cursors.
- **The conversations' portraits** are drawn from processed pixels (the
  dark backdrop that reaches the frame's edge taken out,
  `portrait_pixels` in `encounter.c`) through `screen_draw_pixels_of`,
  which names the graphic: the HD image is drawn with the processed
  pixels as its alpha, at 2x and softened by about a pixel (`hd_mask`),
  through the fading table of the one who does not speak.
- **Anything else:** the 8 bit frame through the engine's own 2x filter.
  That is the graphics the pack lacks (the fonts, by design), the
  extension strips, the focus icons, the movies without an HD file
  (`movie.c` writes into the frame; see "Movies" for those with one),
  and any pixel some code writes straight into the frame:
  its record no longer matches (`shadow`), so it falls back. Nothing the
  8 bit frame does not show can be shown.

The filter: each output pixel mixes its source pixel with its three
nearest neighbours (bilinear weights 9, 3, 3, 1 at 2x), each neighbour
weighed down by its colour difference to the pixel (to nothing past 96
of 765), so gradients blend and edges stay hard; then a light
sharpening against the similar neighbours (3/16). An area of one colour
is copied.

## Palettes

The pack's colours are made under the entry's palette; the palette
shown differs during the game's effects. An HD pixel P stands where the
frame has index c, made from the entry's colour base[c], and is shown as

    shown[c] + M (P - base[c])

the colour the game shows there now, with the HD detail carried by M,
the linear part of the affine map (3 x 3 and an offset, least squares
over the palette's entries) from the image's palette to the one shown,
fitted each time the palette shown changes. It is exact on every
pixel's own colour, whatever the palette:

| Effect | Where | M |
|---|---|---|
| fade to black or to a colour | `screen_fade_to_colour` (scripts, the VCR, the matte's end) | per channel, exact |
| fade between palettes | `screen_fade_to_palette` (scene starts, opcode fades, actors) | affine |
| the matte's grey | `world_grey_step`, `world_matte_step` | 3 x 3, exact |
| the grey palette | `screen_grey_palette` | 3 x 3, exact |
| gamma levels | `screen_gamma_level` | close (each entry is brightened by its own brightest channel) |
| flash and area palettes | chapter 5's flash, the writings' dim wall, the areas | close, or the identity |

When the map fits worse than 8 of 255 (RMS), M is the identity. When it
fits worse than 12, the shown palette is not an effect of the image's:
the frame's dithering would turn `shown[c] - base[c]` into coloured
noise (tried, also averaged over the 3 x 3 neighbours: the hues still
shift), so the image is left out and the frame filtered. A soft edge
past the frame (no index) takes the whole affine map.

A frame may have several entries, one per palette (pack version 2):
where the game shows a graphic under palettes that are no effect of one
another (scene 13's three players, 14 to 18 apart; scene 12's cave and
village, 27.8), the pack has an image under each. For a draw, `pick`
(`hd.c`) takes the entry whose palette fits the palette shown with the
least RMS, within 12; with none, the frame is filtered. The fits are
the ones above, kept per palette, and the choice is kept per entry
until the palette shown changes, so a frame costs a lookup per draw.
`hd_pack_find` gives a frame's first entry, `hd_pack_next` the others.

No palette cycling was found: every palette change goes through
`screen_set_palette` from the effects above, the movies (their own
palettes, filtered) and the puzzles.

## The pack in memory

The table is read at start; an image is read and decoded (our own QOI
decoder, `hdpack.c`) when it is first drawn, so a scene's background is
decoded on the scene's first frame. Decoded images (4 bytes a pixel)
stay in a cache of 256 MB (128 MB on Android); past that, the images
drawn least recently go first, never one drawn in the frame being made.
The largest background (2879 x 1313) takes 60 MB decoded. An entry
whose size is not twice its frame's, or that does not decode, is left
out and its graphic is filtered.

The HD frame itself and the records take about 9 MB.

## Movies

The code is `src/hdmovie.c` (the `.hdm` file, see
[hd.md](hd.md#movies)), `src/jpeg.c` (our own baseline JPEG decoder)
and `movie.c`, with the picture in `hd.c`.

`movie.c` plays the SMK exactly as before: its sound, its timing, the
captions, the skip, and its 8 bit picture into the frame. When the HD
mode is on and `data/HDMovies/MOVnnn.hdm` exists for the movie (with
any frame count; a frame past its end is filtered), each frame shown
also takes the HD file's frame of the same number:

1. Right after the SMK frame is decoded, before the wait for its time,
   its JPEG is read and decoded (`hd_movie_frame`). A frame that repeats
   the one decoded last is not decoded again.
2. The 8 bit picture is drawn as before, in the rectangle the movie
   view gives (fit, original, lines or fill). The layer records of that
   rectangle are dropped (`hd_forget`), so that only what is drawn after
   it, the caption over the picture, holds pixels there.
3. The caption is drawn as before: its text keeps its 2 x 2 blocks, the
   bar under the picture its fill. The see-through box of a long
   caption (`dim_rect`) is noted with `hd_dim_picture`, at the same 50 %.
4. `hd_set_picture` gives the decoded frame and the rectangle to
   `hd_compose`: each pixel of the rectangle that no draw holds takes
   the picture at 2x, scaled bilinearly from 1280 x 640 to twice the
   rectangle (exact at 1:1 in the original and lines views), darkened
   in the box. In the original view the odd rows of the picture stay
   black, as the 8 bit frame's scan lines.

The movies' fades are palette changes in the SMK; the HD frames were
made with each frame's palette, so they carry the fades. No other
palette effect runs during a movie. Without the file, or with the mode
off, nothing of this runs.

`--movie=<n> --time=<ms> --hd --shot=<file>` writes the HD frame of a
movie; only the frame shot is decoded.

The decoder (`jpeg.c`, about 800 lines) reads sequential Huffman JPEG
with 8 bit samples, grey or YCbCr at sampling factors 1 or 2 (4:4:4,
4:2:2, 4:2:0), and restart markers; not progressive or arithmetic
files. It decodes as libjpeg does by default: the integer IDCT of
`jidctint.c`, the "fancy" triangle upsampling of the chroma, libjpeg's
fixed point YCbCr to RGB. Against Pillow on the same files (4:2:0, 4:2:2,
4:4:4, grey, restart markers every 37 blocks and every row, quality 50
to 100, odd sizes from 1 x 1, noise, and real movie frames) it is
exact: the largest difference is 0.

Measured on an Apple M5 Pro (`SANITARIUM_HD_BENCH=1 sanitarium --movie=3
--hd`, which prints the decoding time at the movie's end, and the
present's every 100 frames), at 16:10 in the fit view:

| | Time a frame |
|---|---|
| decoding a 1280 x 640 JPEG, MOV003 (107 KB a frame then; 78 KB since the cleaning, docs/hd.md) | 3.0 ms, at most 4.5 |
| decoding, MOV000 (67 KB) | 1.5 ms, at most 3.8 |
| the composition with the picture | 2.0 ms |
| the whole present (composition and CoreGraphics) | 2.9 ms |
| the frame's time at 15 frames a second | 66.7 ms |

Two frames a movie come late, at its start (the window's first
frames). The decoding runs on the main thread before the wait for the
frame's time: there is no need for a thread. The Steam Deck's Zen 2
core is about 2.5 to 3 times slower: about 8 to 9 ms to decode and
15 to 25 ms a frame in all, under half the budget.

## The backends

`platform_video_present_rgb` shows a 0x00RRGGBB frame of any size with
the shape of the size last set; the events stay in the 8 bit frame's
coordinates. macOS draws it through CoreGraphics with smooth scaling;
Linux (X11) and Windows scale it by area (`scale.c`) and Android to the
nearest pixel, as they do the 8 bit frame. With the mode off, the 8 bit path is
unchanged.

## Measures

On a MacBook (Apple silicon), scene 5 at 16:10, 50 compositions
(`SANITARIUM_HD_BENCH=50 sanitarium --hd --scene=5 --shot=x.ppm`):

| | Composition |
|---|---|
| real pack, scene 5 (also gamma 8, a talk, 16:9) | 3.3 .. 3.4 ms |
| real pack, scene 12 (all filtered) | 5.0 ms |
| pack version 2, scene 5 | 3.3 .. 3.4 ms, as version 1 |
| pack version 2, scene 13, third player (`--time=6000`) | 3.3 ms (6.4 ms with version 1, filtered) |
| test pack, palette as made | 3.7 ms |
| test pack, 16:9 | 3.9 ms |
| test pack, in a conversation (translucent box) | 4.1 ms |
| no pack (everything filtered), 16:10 | 6.1 ms |
| no pack, 16:9 | 6.7 ms |

In the window (`SANITARIUM_HD_BENCH=1`, a present's whole time,
composition and CoreGraphics): 3.7 ms a frame. The world's frame is
55 ms.

Not measured on the devices: the Steam Deck's CPU (Zen 2) is about 2 to
3 times slower a core, so about 10 to 25 ms a frame with the X11 copy;
an Android handheld's small cores may be 5 to 8 times slower, about 20
to 40 ms. The composition is one thread and
plain C; rows split over threads would be the first step if a device
needs it.

## Tools

- `SANITARIUM_HD_TINT=1`: filtered pixels show red, blocks green: what
  the pack covers in a frame.
- `SANITARIUM_HD_LOG=<file>` (with `--hd`): each graphic frame drawn,
  once, with its size and the palette loaded or faded to last.
- `SANITARIUM_HD_USAGE=<file>` (with `--hd`): the pixels drawn of each
  graphic under each palette loaded or faded to last, summed over the
  run and written at exit (`id palette pixels`). `tools/hd_pack.py
  usage` makes the pack's palettes from them (hd.md).
- `SANITARIUM_HD_BENCH=<n>`: the times above.
- `SAN_DEBUG=1`: the palette fits, and each frame drawn that the pack
  lacks.

## With the real pack

`data/HD.pak` of `tools/hd_pack.py` (38,403 images, 39,671 since
version 2), at 16:10, against
the 8 bit shot boxed down (the means include Real-ESRGAN's own
detail):

| Shot | Mean | Off by more than 64 |
|---|---|---|
| scene 5 | 8.8 | 0.05 % |
| scene 5, gamma 4 / 8 | 8.9 / 9.0 | 0.05 % |
| scene 5, the first talk (portraits HD) | 8.4 | 0.05 % |
| scene 9, a talk | 8.3 | 0.07 % |
| scene 7 | 17.7 | 1.4 % (the pack's tone; the palette is the same) |

What still falls back to the filter (`SANITARIUM_HD_TINT=1` on scenes
5 to 17 and talks):

- Scenes 12 and 13 were filtered whole at first: their graphics were
  made under the scene's palette (WorldStats +0x60), not the ones shown
  (scene 12's cave 0x800C018F, scene 13's players 0x800D019D .. 9F).
  With the palettes seen (hd.md, "Palettes") and pack version 2, none
  of their pixels are filtered in the shots: scene 13 with each player
  (`--time=0`, `2000`, `6000`), mean 11.1, 10.5 and 10.8 (it was 8.6 %,
  92 % and 96 % filtered), scene 12 7.5. Left: scene 12's statue
  0x800C0139 under the cave's palette, only with
  `--scene=12 --script=26` (0.7 %).
- By design: the fonts (blocks), the extension strips, the focus icons,
  the movies.

## Checked

With a test pack (Lanczos 2x of every frame drawn in scene 5, Max's
graphics, the fisherman puzzle of scene 12 and the menu; 592 images),
each HD shot boxed down by 2 against the 8 bit shot, the mean of
|dr| + |dg| + |db| over the frame (0 .. 765):

| Shot | Mean | Off by more than 64 |
|---|---|---|
| scene 5, 16:10 / 16:9 / 4:3 | 3.1 / 3.1 / 2.5 | 0 % |
| scene 5, camera moved | 2.7 | 0 % |
| scene 5, a conversation (the box, the matte) | 3.5 .. 4.1 | 0.1 % |
| the fisherman puzzle | 5.4 | 0.01 % |
| the main menu / the credits | 1.4 / 0.4 | 0.04 % / 0 % |
| scenes 6 and 8, no pack images (filter) | 3.1 | 0 % |

(A Lanczos image boxed down is not the original, so 0 is not the
target; the means stay at the level of the plain shot.) `make shots`
without `--hd` is byte for byte the same as before.

## Left to do

- In the HD movies, dither of high contrast stays as a fine texture (hd.md, "What is left").
- The inventory ring was not caught in a shot (it draws through the
  same `screen_draw` as the other sprites).
- The camera moves by whole 8 bit pixels: the HD frame scrolls by 2.
- The composition could skip rows that did not change, and split over
  threads, for slower devices.
