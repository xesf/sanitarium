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
  the strip to the right of the original image. It never contains a copy
  of any part of the original picture.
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
`src/extension.c`: a header (`SANX`, version 1, the entry count), then an
entry for each image (the resource id, the frame, the height, the width
of the left and the right strip, where its pixels are), then the strips
as 8 bit indexes into the image's palette. A strip can be any width; 107
pixels a side fills 16:9, and 16:10 shows its inner 64.

The engine draws the strips beside each 640 x 480 frame drawn at the
wide view's 4:3 middle (`screen_draw`, `screen_draw_opaque`: the menu,
the credits, the puzzles, the chapter titles) and beside a background
narrower than the view (scene 17). Without a pack, or for an image the
pack does not have, the sides are black. The 4:3 view never shows them.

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
