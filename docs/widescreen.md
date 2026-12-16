# Widescreen

The original runs at 640 x 480. The engine's output is always wide, and
the game starts wide:

| Output | Frame | |
|---|---|---|
| 16:10 | 768 x 480 | the default (Steam Deck) |
| 16:9 | 854 x 480 | `--aspect=16:9` |

The toggle changes the view inside that output, not the output's shape:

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
centring take the wider frame into account.

What to check in each scene, because the original never showed it:

- Actors and objects that wait just off screen, and that the player must
  not see early. They become visible in the wider view. These get a fix
  that keeps them hidden, with a note in the code.
- Scenes whose background is narrower than the wide frame. They are
  centred, with extension art or black at the sides.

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

### Planned format

One file for each extended image, in `extensions/`, named after the
resource it extends:

```
extensions/80110000.ext     resource 0x80110000, frame 0
extensions/80110000-3.ext   frame 3
```

Contents: a small header (the magic number, the resource id, the frame,
the width of each strip, 480 lines), then the left strip and the right
strip as 8 bit indexes into the image's palette, compressed with deflate.
The engine has its own inflate, so no library is needed. The strips are
214 pixels wide, which is enough for 16:9: (854 - 640) / 2 = 107 pixels a
side. The extra width gives room to pan.

The tool that makes the strips (`tools/`, planned) does these steps:

1. Takes a 640 x 480 image from the game data.
2. Has the image model extend it.
3. Cuts away the original area.
4. Maps the colours of the strips to the image's palette.
5. Writes the `.ext` file.

The tool runs on the developer's computer, with the developer's own copy
of the game. Neither the tool's inputs nor the original pixels are
shipped.

## Changing the mode

F2 on the keyboard, or Select on a gamepad (for now), switches between
the wide view and the 4:3 view. Later, also in the options menu, which
will also choose 16:10 or 16:9 for the output. The choice is saved with
the settings.
