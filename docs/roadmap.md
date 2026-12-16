# Roadmap

Each step ends with something that runs and that can be checked against
the original game (in Wine or on Windows) by screenshot or by values
logged at the same point.

## 1. Foundation (done)

- [x] Project layout, Makefile, macOS backend (window, keyboard, mouse,
      gamepads through GameController).
- [x] RES.xxx packs, D3GR graphics, palettes, SCN.xxx files.
- [x] 8 bit frame with 4:3, 16:10 and 16:9 modes, changed at run time.
- [x] Input actions from every device (`input.h`).
- [x] Scene viewer, and `--shot` for checks without a window.

## 2. Drawing and text

- [ ] The rest of `Screen_`: the draw queue sorted by priority
      (`Screen_addGraphicToQueue`, `Screen_drawGraphicsInQueue`), masked
      blits (`Screen_blitMasked`), translucency tables
      (`Screen_setupTransTables`), crossfade, palette fades and gamma.
- [ ] `Text_`: fonts from the resources, the strings in RES.000.
- [ ] `Cursor_`: the animated cursor.
- [ ] Draw a scene's objects ("barriers") from the WorldStats.

## 3. The scene

- [ ] The full WorldStats layout: actors, objects, action areas, ambient
      sounds, each field offset checked at compile time (SAN_STATIC_ASSERT).
- [ ] `Scene_enter`, `Scene_updateScene`, `Scene_drawScene`, the camera.
- [ ] `Actor_`: walking, directions, animation, paths.
- [ ] `Polygon_` and the hit tests.
- [ ] `Script_`: the action list interpreter (`Script_process`; the
      opcode names from 2010 are in `decomp/scripts/sanityscene.py`).
- [ ] `Object_` updates.

At this point chapter 1 can be walked through with the mouse.

## 4. Sound and video

- [ ] Audio backend (CoreAudio), the engine's own mixer, panning and
      volume as in `Sound_calculatePanningAtPoint`.
- [ ] Music (`Music/MUS.xxx`), speech (pack 4), subtitles.
- [ ] Smacker decoder and `Movie_`.

## 5. Direct control

- [ ] Walk Max with the stick.
- [ ] Hotspot collection and focus, the outline and the prompt.
- [ ] Inventory ring, dialogue and menus with the d-pad.
- [ ] A pad layout for each puzzle.

See `controls.md`.

## 6. The rest of the game

- [ ] `Encounter_` (dialogue), `Speech_`, `Reaction_`.
- [ ] `Spec_` for each chapter, and the 16 puzzles.
- [ ] `Menu_`, `Savegame_`, `Config_`, loading original saves.
- [ ] Play through every chapter, and compare with the original.

## 7. Widescreen

- [ ] Camera limits for the wide frame. Check in each scene for things
      that must stay hidden.
- [ ] Fixed screens drawn centred, with extension art.
- [ ] The extension art tool and format (`widescreen.md`).

## 8. Other platforms

Linux, Windows, iOS, Android and the web, in that order. See
`platforms.md`.

## Original bugs

Bugs of the original game are fixed when they block progress or break
the game, and the fix is marked in the code:

```c
/* Original bug: <what goes wrong>. Fixed: <how>.
 * Also found by the ScummVM Asylum engine (<file or commit>). */
```

Each one also gets an entry in `docs/bugs.md`, with how to reproduce it in
the original.
