# Widescreen

The original runs at 640 x 480. The output follows the display's shape:
wide on desktops (16:10 by default, or 16:9), 4:3 on a 4:3 display (the
Android console). The game starts in the output's shape:

| Output | Frame | |
|---|---|---|
| 16:10 | 768 x 480 | the default on desktops (Steam Deck) |
| 16:9 | 854 x 480 | `--aspect=16:9` |
| 4:3 | 640 x 480 | a 4:3 display |

On a wide output the toggle changes the view inside it, not the
output's shape:

| View | |
|---|---|
| wide | the whole output |
| 4:3 | the original 640 x 480, centred, with black bars on both sides |

So the toggle goes from wide to letterboxed and back; the window or the
display mode never changes. The frame is always 480 lines high, so the
art keeps its original pixel size, and the window or the screen scales
it. `--letterbox` starts in the 4:3 view.

## Scrolling scenes

Most scenes are larger than the screen (for example, the first chapter is
1095 x 897, and the second chapter is 2879 x 1313). A wider frame shows more of the
background. The camera rules of the original (`Scene_updateScreen`,
`Scene_updateCoordinates`) keep Max in view. Only their edges and
centring take the wider frame into account: the camera stays inside the
background and inside the scene rect in use.

### Rooms narrower than the view

Some scenes pack several rooms side by side in one background, each
room a scene rect exactly 640 wide: scene 10's rect 1, scene 12's
rect 1, and all four of scene 14's. The original's view fits such a room;
a wide view would also show the rooms beside it, and their actors. Such
a room is drawn centred, like a narrow background, and its sides are
black, drawn over the sprites too (`room_width`, `world_visible_width` in
`world.c`). Extension art for these sides is not supported yet: they
are parts of a larger background, not images of their own.

### What was checked

`--camera-check` (with `--shot`) sweeps the camera over each scene rect
through `world_update_camera` and prints its range, any view past the
art, the rooms drawn centred, and the visible objects and actors that the
wide view shows and its 640 middle does not. The results for every scene
are in NOTES.md ("Widescreen (checked)").

What to look for in a scene, because the original never showed it:

- Actors and objects that wait just off screen, and that the player must
  not see early. They become visible in the wider view. These get a fix
  that keeps them hidden, with a note in the code. None found so far.
- Scenes whose background, or room, is narrower than the wide frame.
  They are centred, with extension art or black at the sides.

## Fixed screens

Some screens are exactly 640 x 480 and cannot show more: the main menu,
the puzzle close-ups, the chapter titles, the movies and the last
chapter's scene (`SCN.017`). In the wide modes they are drawn in the
centre, at `g_screen.origin_x`, and the sides are:

1. extension art for that image, if it is installed; or
2. black.

The encounter (dialogue) screens are not fixed screens: their box is
drawn centred over the scene, which fills the wide view. The movies keep
black sides (no extension art for them).

The fixed screens, 34 in all, as `--extension-shots` finds them:

| Screens | Images | Palette |
|---|---|---|
| The menu | 0x80010000 frames 0 (behind a screen) and 1 (the main menu) | 0x80010011 |
| The credits | 0x80010017 | 0x8001001A |
| The credits after the end | 0x80010021 | 0x8001001F |
| The scene titles (SCN.005 .. 017) | each scene's WorldStats +0x2B8 | +0x2BC |
| The puzzles (15) | each puzzle's opaque 640 x 480 background, the writings' two walls | the puzzle's own |
| SCN.017 | its background 0x80110000 | the scene's |

## Extension art

Extension art is new art that fills the sides of a fixed screen. It can
be generated with an image model that extends a picture beyond its edges
(outpainting).

Rules, because the game's own art is not ours to share:

- An extension holds **only the new pixels**: the strip to the left and
  the strip to the right of the original image, and an optional inset
  (see below). It never contains a copy of any part of the original
  picture.
- The engine puts the strips next to the original image from the game
  data at run time. Without the game data, the extensions are only two
  strips of new art.
- Extensions are shipped separately from the engine, in their own folder,
  with their own license and a record of how each strip was made (the
  model, the settings, and any changes by hand).
- An extension must use the image's palette, so the engine can draw it
  in the same 8 bit frame. Palette effects of the original, such as fades
  and flashes, then also apply to it.

### The pack

All the extension art is in one file, `Extension.pak`, in the data
folder (or the file `SANITARIUM_EXTENSION` names). Its format is in
`src/extension.c`: a header (`SANX`, version 1 or 2, the entry count),
then an entry for each image (the resource id, the frame, the height,
the width of the left and the right strip, in version 2 the width of the
left and the right inset, where its pixels are), then the strips as 8
bit indexes into the image's palette. A strip can be any width; 107
pixels a side fills 16:9, and 16:10 shows its inner 64. The tool writes
version 1 when no image has an inset; the engine reads both.

The engine draws the strips beside each 640 x 480 frame drawn at the
wide view's 4:3 middle (`screen_draw`, `screen_draw_opaque`: the menu,
the credits, the puzzles, the chapter titles) and beside a background
narrower than the view (scene 17). Without a pack, or for an image the
pack does not have, the sides are black. The 4:3 view never shows them.

#### Insets

Some pictures fade to black at their own sides (a vignette). Beside a
strip that goes on with the room, the vignette becomes a dark band in
the middle of the wide picture. An inset solves this: a few columns at
each side of the image, inside the 640, that the pack repaints together
with the strip. The engine draws the image, then the strips and the
insets over its outer columns, then whatever the game draws on top (the
menu's lines, the credits' text), as before.

Why this is allowed:

- The inset is new art, generated like the strips. The original's
  pixels in those columns are not stored, only the repainted ones (a
  few of them can have the same colour index by chance).
- It is drawn only in the wide views. The 4:3 view draws no extension
  art at all, so it shows the original unchanged.
- It is optional, per image, and kept as narrow as the vignette: the end
  credits (0x80010021) have insets of 8 columns on the left (the picture
  frame starts there) and 40 on the right.

### The record

After the last strip the pack holds a record of how each strip was
made: `NOTE`, a u32 length, then UTF-8 text with a line an image (its
id and frame, the method, and what the screen is). The engine does not
read it; `tools/extension_pack.py list` prints it, and `check` warns
when a pack has none. The methods are:

- `procedural ambient fill (...)`: made by `fill`, with every
  parameter it used;
- the first line of `<name>.art.txt` for art the owner put in place of
  the fill (see below), or `hand-made, no record` without that file;
- the `--method="..."` given to `build`.

### The tool

`tools/extension_pack.py` (Python 3, standard library only) makes the
pack on the owner's computer, from the owner's copy of the game.

All the screens at once:

```sh
mkdir shots
./sanitarium --extension-shots=shots
tools/extension_pack.py generate shots data/Extension.pak
```

1. `--extension-shots=<folder>` writes every fixed screen in the 16:9
   view, with black sides, as `<id>_<frame>.ppm` (854 x 480), its
   palette as `<id>_<frame>.pal` (768 bytes RGB), and the list,
   `screens.txt`. It finds them from the data (`extension_shots.c`):
   the menu's screens, each scene's title, a background narrower than
   the view, and the puzzles that each scene's scripts start (opcode
   0x37), each started and drawn once. It also prints a scene's 640 x
   480 graphics that no puzzle drew (SCN.006's graphic 17 is the tic tac
   toe's colour-keyed overlay, not a background).
2. `generate <folder> <pack>` fills the sides of each shot into
   `<folder>/filled/` and builds the pack, with the record.

Neither the shots nor the original pixels go into the pack. The pack
stays on the owner's computer (`data/` is never published); the
extensions are shipped (if ever) separately from the engine, with their
own licence and the record.

#### The procedural ambient fill

`tools/extension_pack.py fill shot.ppm shot.pal painted.ppm` makes new
side pixels from statistics of the image, never from its pixels:

1. For each row, the mean colour of the image's outermost 6 columns on
   that side; then blurred over the rows (a 49 row box, 3 times), and
   mixed 30 % with the side's overall mean. No row's detail remains.
2. The image's dark tone: the mean of its darkest 10 % of pixels, times
   0.6.
3. From the image outwards, the colour goes from the row's mean to the
   dark tone as `(1 - d / width) ** 1.6`, with a vertical vignette
   (35 % darker at the top and bottom).
4. An 8 x 8 ordered dither (10 RGB units peak to peak), then the nearest
   colour among the ones the image itself uses, so every strip pixel is
   one of the image's palette entries and its fades and flashes apply.

The result is a calm light that continues the image's edge into the
dark; the inner 64 columns that 16:10 shows hold most of it. The
parameters are at the top of the tool (`FILL`), and go into the record.

#### Replacing one screen's art

Hand-made or outpainted art takes the place of the fill for one screen:

1. Take `shots/<id>_<frame>.ppm` (the original in the middle, black
   sides), paint or outpaint the sides with any tool, keep the size
   (854 x 480), and save it as `shots/<id>_<frame>.art.ppm`. Only the
   sides are read; any colour is mapped to the nearest palette entry.
2. Write how it was made (the tool or model, its settings, the changes
   by hand) on the first line of `shots/<id>_<frame>.art.txt`.
3. Run `generate` again: that screen takes the art, the others the fill.

A single image can also be built by hand, from any shot with its
palette (`--shot=s.ppm --palette=s.pal` in the 16:9 view):
`tools/extension_pack.py build Extension.pak --method="how" 0x80140000:0:s.ppm:s.pal ...`
(a `--method` applies to the images after it).

#### Outpainting with a local model

`tools/outpaint.py` makes the `.art.ppm` and `.art.txt` files of every
shot with image models that run on the owner's computer. No image is
sent anywhere; the model weights are downloaded once from Hugging Face
(no account needed).

Set up a Python virtual environment for it once (it is in `.gitignore`):

```sh
python3 -m venv .venv-outpaint
.venv-outpaint/bin/pip install torch diffusers transformers accelerate safetensors pillow numpy
```

If the first download of the weights stalls, run the tool once with
`HF_HUB_DISABLE_XET=1`; after that, `HF_HUB_OFFLINE=1` keeps it off the
network.

Then:

```sh
./sanitarium --extension-shots=shots
.venv-outpaint/bin/python tools/outpaint.py shots            # all screens
.venv-outpaint/bin/python tools/outpaint.py shots 80110000_0 # one screen
tools/extension_pack.py generate shots data/Extension.pak
tools/extension_pack.py check data/Extension.pak
```

Options: `--candidates=N` tries N seeds for each side and keeps the one
with the cleanest join; `--seed`, `--steps`, `--guidance` and
`--strength` change the defaults; `--out=<folder>` writes the art
somewhere else (to compare settings); `--cache=<folder>` keeps the
model's raw strips and reuses them when the settings are the same, so
that the steps after the model can be redone in seconds;
`--lama-join=N` gives the strip's first N columns LaMa's shapes (for
lines that cross the join and that the redraw moved); `--dry` only
prints what it would do with each screen. It runs on Apple silicon
(MPS), on CUDA, or slowly on the CPU. On an M5 Pro, one screen takes about 35 seconds a candidate.

An entry of `PROMPTS` can give `inset=(left, right)`. The tool then
paints the inset and the strip as one region, and the join falls at the
inset's inner edge, inside the picture; the seam work below happens
there. It writes `inset LEFT RIGHT` on the second line of the
`.art.txt`, which `extension_pack.py generate` reads. Choose the insets
by looking at where the vignette starts, and keep the picture's own
shapes (a frame, a knob) out of them where possible.

Two titles have columns at their edges that are not part of the picture:
a 2 pixel black frame (0x800D01A6) and three stray columns on the left
(0x80100094). A side continues whatever it finds at the edge, so these
drew a line at the join. A small inset covers them; `bars` tells the tool
that such a picture has black bars above and below.

A sprite's strips can cover some of the frame's own outer columns too (a
line `inset LEFT RIGHT` in its `.sprite.txt`), and can be taller than the
frame.

Where the image's palette has no colour near the new one, the dither
shows as coloured dots. `near_colours` keeps to the colours that the
original has beside the join, and gives them the short level streaks of
wood instead of a dither (the desk of 0x8005009A).

Look also at what lies near the edge. The strip takes its hue from the
original's columns there, and the red chalk of 0x80060269 made the
pavement pink; `hue` limits those columns.

How it works, for each side of each screen:

1. When the original's edge is black or one flat colour, or the picture
   has a black frame of its own, the side takes that colour. Nothing is
   invented where the original fades to black:
   - The menu (0x80010000) fades to black well inside its 640 columns,
     and its first and last columns are black. A painted side would
     stand apart from the picture, and the model draws more menu
     buttons there.
   - The credits' background (0x80010017) is one colour, (12, 8, 8);
     the face is a separate animation drawn over it, inside the 640
     columns. Its sides take that colour and darken slowly towards the
     outer edges (`vignette` in `PROMPTS`).
   - The binoculars (0x800E0123) are a black mask.
2. Only the rows of the picture are painted. The titles' black bars go
   on in black.
3. LaMa (`fashn-ai/LaMa`, `big-lama.pt`) fills the strip at the game's
   size. It continues the shapes and colours at the edge, but its
   result is soft.
4. The SDXL inpainting model (`diffusers/stable-diffusion-xl-1.0-inpainting-0.1`)
   redraws the strip at twice the size, from that fill and a short
   description of the screen (the `PROMPTS` table at the top of the
   tool), with a fixed seed. The mask covers only the new strip.
5. The strip is scaled down to 107 pixels and takes the hue of the
   original's side, for each level of light apart (dark parts take the
   hue of the original's dark parts). Where the original darkens
   towards its edge (a vignette), the strip is kept darker still, so
   that the darkest part of the vignette does not become a band.
6. The strip's detail is given the size of the original's next to it.
   The model draws its own shapes at its own sizes: measured as the
   distance at which the band-passed light (blurs 1.5 to 16 px) stops
   looking like itself (autocorrelation 1/2), the strips' shapes were up
   to twice as large or as small as the original's 12 to 100 columns
   from the join. The size difference is in the model's own output (the
   strip before any post-processing measures the same), in both
   directions, and does not follow from the 2x working scale: LaMa's
   fill alone at 1x is no closer. Where the two sizes differ by more
   than 1.2x, the strip's detail (its light above a 16 px blur) is
   resampled about the join by their ratio (at most 1.5x) and its
   layout and light stay. The resampled detail comes in over 20 columns
   from the join, so the join itself stays matched; rows with a line
   along them (a ledge, a seam, a row of rivets) keep their own detail,
   so a line stays at its row; where shapes shrink and there is no
   detail left to take, the strip keeps its own. No pixel of the
   original goes into the strip. A side whose look got worse is left
   out with `size=False` in `PROMPTS`: the right sides of 0x80060276,
   0x800B011F and 0x800A0184 (rivets, a knob and the eye's rim across
   the join grew) and the sides under a sprite strip.
   Over the 50 measured joins, the mean size difference went from 23% to
   15%, and the joins more than 25% off from 18 to 9.
   `outpaint.py SHOTS --sizes` prints the two sizes at each join of the
   installed art.
7. The join is made in the gradient domain. Row by row, the strip's
   first columns are shifted to carry on the original's edge. The shift
   spreads into the strip, smoother the further it goes, and fades out
   over 48 columns. The strip keeps its own texture. Large differences
   (a shape that does not meet) are cut down, so that they do not leave
   a ghost. A light or dark line along the strip's own first columns is
   taken away. When the original has a 1 pixel line of its own at its
   edge (the right edge of scene 9's puzzles 6 to 8), the first new column takes its
   opposite, so that the two columns together look like the picture
   beside them.
8. A light blur and noise are chosen so that, near the join, the strip
   has the texture and grain of the original. Then the strip is
   dithered (Floyd-Steinberg) to the colours that the image itself
   uses. The dither is padded with a mirror of the strip, because
   Pillow's dither makes its first and last columns darker on average:
   that alone drew a dark line at the join.
9. The join is measured: the mean difference between the last original
   column and the first new one, against that between neighbouring
   columns of the original. The record has the numbers.

The original 640 columns are never changed. The record line of each
screen gives the models, the prompt, the seed and every setting, so the
same art can be made again. Look at every screen before you share a
pack: a model can still draw a shape that does not belong. To redo one
screen, change its entry in `PROMPTS` (another seed, more words,
`strength`, `stretch` for lines that cross the edge, `reach` for the
join, `lama_join` when the redraw moved lines that cross the join, a
`left` or `right` entry for one side) and run the tool for
that screen only. A lower strength keeps more of the LaMa fill: fewer
new shapes, less detail.

### Sprite extensions

Some puzzles draw a sprite over their fixed screen that runs off the
4:3 view: its art stops flat at column 0 or 639. In the wide views the
background's strip goes on, but the sprite does not. In the VCR puzzle
(scene 5, puzzle 0) the black jack's cable at rest ended at the join,
and with the power on the left monitor's lit screen (6 frames of
static) stopped at the join while the strip still showed the dark
glass.

The pack can give such a sprite strips of its own. An entry for a
sprite has the sprite's resource id and frame, the frame's height, and
a left and a right strip that can be narrower than 107 (0 for none);
its insets are 0. Colour 0 is see-through. When the engine draws a
queued sprite (`screen_draw` or `screen_draw_opaque`) over a fixed
640 x 480 screen in a wide view, and the frame touches column 0 or 639
of the 4:3 view, it draws the entry's strips beside the frame, at the
frame's rows, with the sprite's own flags and colour key. They take the
sprite's place in the draw order. An animated sprite has one entry for
each frame. The 4:3 view never draws them. This is not in the original.

To find these sprites:

```sh
./sanitarium --extension-sprites=shots --debug --walkthrough=1 --time=...
```

`--extension-sprites=<folder>` records, while the game runs, every
sprite frame drawn over a fixed screen that touches an edge of the 4:3
view: `<id>_<frame>.spr.ppm`, `.mask.pgm` (255 where the frame is
opaque), `.pal`, and a line in `sprites.txt`
(`id:frame:x:y:width:height:edges:behind  what`, with the background
behind it). `--extension-shots` writes the list too, for the sprites
that its screens draw. Not every listed sprite is cut: a sprite that
moves in from the side (a held cable) is drawn whole, partly outside the
view, and needs nothing.

`tools/outpaint.py shots --sprites [ID ...]` makes, for each frame of
the graphics in its `SPRITES` table, `<id>_<frame>.sprite.ppm` (the
frame widened by its strip), `.sprite.pgm` (0 where see-through) and
`.sprite.txt` (the record, then `strips LEFT RIGHT`), over the
background's `.art.ppm`. `extension_pack.py generate` then adds them.
The strips are procedural and seeded, not drawn by a model: they are a
few pixels to a hundred wide and must meet the sprite exactly. Many of
these sprites are opaque boxes with the background drawn in; where a
frame's outer column is the background's own, the background's strip
already goes on from it, and that frame gets no strip.

- `sweep` (the VCR's cable, scene 9's lever handles): the frame's outer
  column is laid along a path to the edge, its slope given or fitted on
  what crosses the edge, at most `length` columns with a round end. A
  shadow under it is a share of the light of the background under it.
- `static` (the VCR's lit screen): the glass of the background's strip,
  below its dark frame and above its light rim, is filled with colours
  drawn from the frame's own static near its edge, at the same rows, at
  the light of its outer columns. A new draw for each frame, as the
  static itself changes every frame; the bezel stays the background's.
- `carry` (scene 6's lock overlay): the frame's difference from the
  background at its outer columns fades out into the background's
  strip. On the right of scene 6's overlay the cable is pulled out, so
  the part of the background's strip that went on with the cable is
  first redrawn by LaMa (with the last frame, without the cable, as
  context), and the difference is taken against that frame.
- `tube` (the VCR's cable): a round cable drawn anew along a curve, with
  the real one's width and the light across it, and a soft shadow on the
  desk. A sweep of the edge's column took some wood and shadow for cable.
- `transplant` (scene 11's knob): a part that moves out over the edge
  whole is taken from a frame where it is all in view and moved onto
  the frame by the shift that matches best; its pixels past the edge
  make the strip.

Sprites that touch an edge, found by the walkthroughs of chapters 1 to
9 (the frames seen), and what they got:

| Graphic | Where | Frames | Edge | Strips |
|---|---|---|---|---|
| 0x8005009B | scene 5 puzzle 0 (VCR) | 1 | left, (0, 411), 63 x 68 | jack at rest: tube, with 1 column of the frame covered and 1 row below it |
| 0x800500B0 | scene 5 puzzle 0 (VCR) | 6 | left, (0, 37), 106 x 209 | lit screen: static, 6 frames |
| 0x800500B5 | scene 5 puzzle 0 (VCR) | 1 | left, (-84, 431) | held cable, drawn whole: none |
| 0x80060279 | scene 6 puzzle 3 | 8 | both, (0, 264), 640 x 216 | lock pulled off: carry, frames 1 to 7 (frame 0 is the background) |
| 0x80090098, 0x800900C1 | scene 9 puzzle 5 | 11 each | right, (536, 146..236) | levers: sweep, the 4 frames whose handle crosses the edge |
| 0x800A01AF | scene 10 puzzle 16 | 13 | right, (458, ~280) | lid over the eye: none, the background's strip goes on from it (its edge differs in dither only) |
| 0x800B0128 | scene 11 puzzle 11 | 8 | right, (491, 143) | knob: transplant, frame 7 |
| 0x800B0134 | scene 11 puzzle 13 | 14 | left, (-65, -30) | drawn whole: none |
| 0x800B0138, 0x800B0139 | scene 11 puzzle 13 | 1 each | left, (0, 241), (0, 285) | knobs: none, the background's strip has their outline |

`make shots` never loads the pack (it points `SANITARIUM_EXTENSION` at
a missing file), so its shots keep the black sides with or without
`data/Extension.pak`.

On the 4:3 console (Android), the 4:3 view fills the display and the
wide view is letterboxed: the art shows only in the wide view. Copy the
pack next to the game's files (`make android-data` copies all of
`data/`, or `adb push data/Extension.pak` to the app's files folder).

## Changing the mode

F2 on the keyboard, or Select on a gamepad (for now), switches between
the wide view and the 4:3 view. Later, also in the options menu, which
will also choose 16:10 or 16:9 for the output. The choice is saved with
the settings.
