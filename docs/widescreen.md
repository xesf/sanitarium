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
the encounter (dialogue) screens, the puzzle close-ups, the chapter
titles, the movies and the last chapter's scene (`SCN.017`). In the wide
modes they are drawn in the centre, at `g_screen.origin_x`, and the sides
are:

1. extension art for that image, if it is installed; or
2. black.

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

### The tool

`tools/extension_pack.py` (Python 3, standard library only) makes the
pack on the owner's computer, from the owner's copy of the game:

1. A shot of the screen in the 16:9 view, with its palette:
   `./sanitarium ... --aspect=16:9 --shot=s.ppm --palette=s.pal`.
2. The black sides of `s.ppm` painted or outpainted, with any tool, at the
   same size. The tool never reads the middle 640 columns.
3. `tools/extension_pack.py build Extension.pak 0x80010000:1:s.ppm:s.pal ...`
   cuts the two strips, maps their colours to the palette and writes the
   pack. `list` and `check` read one back.

Neither the shots nor the original pixels go into the pack. The
extensions are shipped (if ever) separately from the engine, with their
own licence and a record of how each strip was made.

## Changing the mode

F2 on the keyboard, or Select on a gamepad (for now), switches between
the wide view and the 4:3 view. Later, also in the options menu, which
will also choose 16:10 or 16:9 for the output. The choice is saved with
the settings.
