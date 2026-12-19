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
- **Anything else:** the 8 bit frame through the engine's own 2x filter.
  That is the graphics the pack lacks, the portraits of the
  conversations (drawn from processed pixels), the extension strips, the
  focus icons, the movies (`movie.c` writes into the frame), and any
  pixel some code writes straight into the frame: its record no longer
  matches (`shadow`), so it falls back. Nothing the 8 bit frame does not
  show can be shown.

The filter: each output pixel mixes its source pixel with its three
nearest neighbours (bilinear weights 9, 3, 3, 1 at 2x), each neighbour
weighed down by its colour difference to the pixel (to nothing past 96
of 765), so gradients blend and edges stay hard; then a light
sharpening against the similar neighbours (3/16). An area of one colour
is copied.

## Palettes

The pack's colours are made under the entry's palette. The palette
shown differs during the game's effects, so each frame the engine fits,
for every palette the drawn images name, the affine map (3 x 3 and an
offset, least squares over the palette's entries) from that palette to
the palette shown:

| Effect | Where | In HD |
|---|---|---|
| fade to black or to a colour | `screen_fade_to_colour` (scripts, the VCR, the matte's end) | a per channel map, exact |
| fade between palettes | `screen_fade_to_palette` (scene starts, opcode fades, actors) | affine, exact when the palettes are related by one (a fade from black) |
| the matte's grey | `world_grey_step`, `world_matte_step` (the palette toward its grey) | a 3 x 3 map, exact |
| the grey palette | `screen_grey_palette` | a 3 x 3 map, exact |
| gamma levels | `screen_gamma_level` | affine, plus a per entry correction (below) |
| flash and area palettes | chapter 5's flash, chapter 9's players, the writings' dim wall, the areas | affine, plus the correction |
| a palette set black | the puzzles, the viewer, before a fade | a map to black |

The gamma levels brighten each entry by its own brightest channel, which
no affine map fits. What the map leaves is kept per entry of the image's
palette, and added to each HD pixel by its nearest entry (a 64 x 64 x 64
grid kept per palette): exact on the palette's own colours, close
between them. When no map fits within 32 of 255 (RMS), the image's
palette is not the one shown, and its pixels fall back to the filter.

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

## The backends

`platform_video_present_rgb` shows a 0x00RRGGBB frame of any size with
the shape of the size last set; the events stay in the 8 bit frame's
coordinates. macOS draws it through CoreGraphics with smooth scaling;
Linux (X11) and Android scale it to the nearest pixel into the window,
as they do the 8 bit frame. With the mode off, the 8 bit path is
unchanged.

## Measures

On a MacBook (Apple silicon), scene 5 at 16:10, 50 compositions
(`SANITARIUM_HD_BENCH=50 sanitarium --hd --scene=5 --shot=x.ppm`):

| | Composition |
|---|---|
| test pack, palette as made | 3.7 ms |
| test pack, 16:9 | 3.9 ms |
| test pack, gamma level 8 (the correction) | 9.6 ms |
| test pack, in a conversation (translucent box) | 4.1 ms |
| no pack (everything filtered), 16:10 | 6.1 ms |
| no pack, 16:9 | 6.7 ms |

In the window (`SANITARIUM_HD_BENCH=1`, a present's whole time,
composition and CoreGraphics): 3.7 ms a frame. The world's frame is
55 ms.

Not measured on the devices: the Steam Deck's CPU (Zen 2) is about 2 to
3 times slower a core, so about 10 to 25 ms a frame with the X11 copy;
an Android handheld's small cores may be 5 to 8 times slower, about 20
to 50 ms, near the budget at gamma 8. The composition is one thread and
plain C; rows split over threads would be the first step if a device
needs it.

## Tools

- `SANITARIUM_HD_TINT=1`: filtered pixels show red, blocks green: what
  the pack covers in a frame.
- `SANITARIUM_HD_LOG=<file>` (with `--hd`): each graphic frame drawn,
  once, with its size and the palette loaded last.
- `SANITARIUM_HD_BENCH=<n>`: the times above.

## Checked

With a test pack (Lanczos 2x of every frame drawn in scene 5, Max's
graphics, the fisherman puzzle of scene 12 and the menu; 592 images),
each HD shot boxed down by 2 against the 8 bit shot, the mean of
|dr| + |dg| + |db| over the frame (0 .. 765):

| Shot | Mean | Off by more than 64 |
|---|---|---|
| scene 5, 16:10 / 16:9 / 4:3 | 3.1 / 3.1 / 2.5 | 0 % |
| scene 5, camera moved | 2.7 | 0 % |
| scene 5, gamma 4 / 8 | 3.7 / 4.7 | 0.01 % / 0.10 % |
| scene 5, a conversation (the box, the matte) | 3.5 .. 4.1 | 0.1 % |
| the fisherman puzzle | 5.4 | 0.01 % |
| the main menu / the credits | 1.4 / 0.4 | 0.04 % / 0 % |
| scenes 6 and 8, no pack images (filter) | 3.1 | 0 % |

(A Lanczos image boxed down is not the original, so 0 is not the
target; the means stay at the level of the plain shot.) `make shots`
without `--hd` is byte for byte the same as before.

## Left to do

- Movies are filtered; HD movies come through their own decoder.
- The inventory ring was not caught in a shot (it draws through the
  same `screen_draw` as the other sprites).
- The camera moves by whole 8 bit pixels: the HD frame scrolls by 2.
- The composition could skip rows that did not change, and split over
  threads, for slower devices.
