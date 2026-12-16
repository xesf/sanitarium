# sntrm.exe: reverse engineering notes

Target: `sntrm.exe`, Sanitarium v1.01 FINAL (the version string that
`Savegame_writeHeader` writes), Win32, DirectDraw and DirectSound.

Sources in this repository:

- `decomp/ida/sntrm.c`: the Hex-Rays export of our IDA database, 710
  functions, all but one named. `python3 tools/ida_split.py` splits it into
  `build/ida/<Name>_<ADDR>.c`, with `build/ida/index.txt` as the list.
- `decomp/scripts/`: our 2010 dumps of the scene scripts and the Python
  scene parser `sanityscene.py`. Its WorldStats field names after the
  cursors are shifted; use the offsets in `src/scene.h`.

`decomp/` comes from the original program. It is for our work only and
must be removed (or moved out of the repository) before the repository is
made public.

The struct layouts are in the IDB (`backup/Reverse/sntrm/sntrm.idb`) but
not in the export. Each layout used in the C code was checked against
the data files, and the check is noted next to it.

## Modules

From the IDA names. The count is the number of functions.

| Module | Count | Role | Engine file |
|---|---|---|---|
| `Resource_` | 13 | RES.xxx packs, CD selection, file mapping | `resource.c` (done) |
| `GraphicResource_`, `GraphicsCache_` | 8 | D3GR graphics, frame surfaces | `graphic.c` (done, no cache needed) |
| `Screen_` | 70 | DirectDraw, palettes, fades, blits, draw queue, translucency tables | `screen.c` (partly) |
| `Scene_` | 50 | scene load and enter, update, hit tests, camera, ambient sound, music | `scene.c` (file only) |
| `Actor_` | 85 | the player and NPCs: walking, paths, directions, statuses, drawing | |
| `Object_` | 12 | animated scene objects ("barriers") | |
| `Script_` | 6 | the action list interpreter and its queue | |
| `Encounter_` | 44 | dialogue: keywords, portraits, its own script | |
| `Speech_`, `Reaction_` | 21 | speech playback, subtitles, player reactions | |
| `Spec_` | 21 | the chapter specific code, one function per chapter | |
| `Puzzle_*` | 151 | the puzzles: TicTacToe, Pipes, Wheel, Lock, Clock, VCR, HiveMachine, HiveControl, three Boards, TimeMachine, Fisherman, Morgue, MorgueDoor, Writings, and one called 11 | |
| `Menu_` | 42 | main menu, load, save, options, keyboard settings, credits | |
| `Savegame_`, `Config_` | 28 | saves, settings (in the registry) | |
| `Sound_` | 33 | DirectSound, panning, volume, music | |
| `Movie_` | 8 | Smacker playback | |
| `Text_` | 18 | fonts and text drawing | |
| `Cursor_` | 16 | the animated cursor | |
| `Polygon_` | 4 | point in polygon tests | |
| `Game_` | 28 | init, main loop, timers, game flags, sin/cos tables | |
| `InsertCD_`, `Utils_`, `Global_` | 27 | CD checks, errors, memory, command line | |

## Files

### RES.xxx (resource packs)

`Resource_OpenFile` (0x4309C0) opens `RES.<cd><pack:02>` and falls back
to CD 0. `Resource_openGlobalResourceFiles` (0x430C40) opens packs 0..4
and 18 at start. Pack n of a chapter scene is n = scene number (RES.005
to RES.017).

```
u32 count
u32 offset[count]        from the start of the file
```

The original copies `count + 1` offsets. The extra one is the file size in
RES.001, but in RES.000 it is text. `Resource_getSize` (0x430CF0)
refuses the last entry for that reason. The engine ends the last entry at
the end of the file instead.

Resource id: `(pack & 0x7FFF) << 16 | index`; bit 31 is set on most ids in
the scene files and is ignored (`Resource_splitId`, 0x430CC0).

Contents seen so far:

| Pack | File | Contents |
|---|---|---|
| 0 | RES.000 | text, one string per entry |
| 1 | RES.001 | shared graphics: menus, cursors, palettes, translucency tables |
| 4 | RES.104, .204, .304 | 300 MB, one per CD (the same bytes in the GOG release) |
| 5..17 | RES.005 ... RES.017 | one per chapter scene: background, sprites, palettes, sounds (RIFF WAV) |
| 18 | RES.018 | opened at start with packs 0..4; not examined yet |

### D3GR (graphics)

See `src/graphic.h`. Frames are uncompressed 8 bit rows.
`Screen_copyGraphicToSurface` (0x433F50) copies a frame into a surface
row by row. When the desktop runs in 256 colours, it also remaps indexes
1..9 and 246..254, the colours that Windows reserves. The engine does not
need that.

Palettes are D3GR resources with flag 0x2000. Their colours are 6 bit;
`Screen_setupPalette` (0x4320E0) multiplies them by 4.

Checked against the data (milestone 2):

- Cursors have flag 0x1000 and a table of u8 x, u8 y per frame at the
  offset in header +0x10 (`Cursor_getHotspot`, 0x432770). Pack 1 entries 2
  and 3: flags 0x1002, 7 frames, table at 0x38.
- Fonts are graphics of 256 frames, one per byte value (pack 1 entries 16,
  22, 25 and 32). The pen moves by frame width + frame x - spacing, with the
  spacing in bits 4..7 of the flags (`Text_getFontFlags`, 0x435620); it is
  0 in every font of pack 1. Drawing a string with entry 32 gives readable
  letters.
- Masks for `Screen_drawDest` (0x435010) are not D3GR: u32 height, u32
  width, then 1 bit per pixel rows of width / 8 bytes, the leftmost pixel in
  bit 0 (`Screen_bltMasked`, 0x432CF0, shifts the byte right). Scenes 5 and
  6 have 7 and 13 such entries, all with widths that are multiples of 8;
  each entry is 8 + height * width / 8 bytes, plus up to 12 bytes of padding.
- Translucency tables are 64 KB entries indexed [source << 8 | destination]
  (`Screen_blitTransTable`, 0x432990). The source pixel 0 is skipped.

### SCN.xxx (scenes)

Objects (milestone 2), checked against all 13 files: the count is at
WorldStats +0x94, the records start at +0x6EC and are 0x6A8 bytes, and
every record's resource id lies in the scene's own pack. Flags at +0x38,
priority at +0xC4 (Actor_updateAndDraw reads it as flags + 35 dwords),
translucency at +0x67C (Object_draw, 0x40E1A0), ten condition flags at
+0x8C. Actors (milestone 3): count at +0xB4, records at +0xA6D6C, 0x9A4 bytes
each (the export indexes `2468 * actorIndex`; the 2010 script read 0x9A0
and drifted). Action areas: count at +0x90, records at +0xD6B4C, 180 bytes
each (`Scene_world_getActionAreaIndexById`, 0x407970); every scene's
records end at the count, followed by zeros.
Action areas: type at +0x54, ten condition flags at +0x58, polygon index at
+0x84 (Scene_findActionArea reads the flags at polyIndex - 44).
Polygons ("Game Polies"): 1620 byte records, a u32 count, 200 s32 x,y
points, and the bounding rect at +0x644; in all 1756 polygons the rect is
the points' bounding box (0 for the 13 empty ones), at most 108 points.
Actor fields from Actor_draw (0x40E050), which reads them relative to the
flags at +0x4C: drawing offset +0x00/+0x04, resource +0x08, mask object
+0x0C, frame +0x10, frame count +0x14, position +0x18/+0x1C, rect +0x28,
direction +0x38, priority +0x48, translucency +0x96C. In all 13 files every
actor's flags are 0: actors become visible only when Scene_enter and the
scripts set them up.
Scene_enter (0x40E460), checked in the machine code with llvm-objdump
(IDA MCP was not reachable): for every actor after the player it sets the
visible flag, writes 1 to the direction (+0x38), sets status 4 (enabled),
moves the position (+0x18/+0x1C) by -(x2, y2) (+0x20/+0x24), and sets the
rect's right to 2 * x2 and bottom to y2. Status is at +0x40 (the last store
of Actor_updateStatus). Status numbers come from its jump table at
0x407838 (index status - 1): 1/12 walking (slot 0), 4/6/14 standing
(slot 5), 15 (slot 10), 16 (slot 15), 8/10/17 (slot 20). The 55 entry
graphics table is at +0x654: all 3070 non-zero entries are resource ids.
Condition flag numbers go up to 9999; the flags live in the 1512 byte
"Game Stats" block that the saves write.

See `src/scene.h`. All 13 files parse to their exact end with the block
sizes 0xE8678, 1620 and 7096.

WorldStats offsets checked so far (on all 13 files):

| Offset | Field |
|---|---|
| 0x00 | chapter (scene - 4) |
| 0x04, 0x08 | camera x, y |
| 0x1C | background graphic |
| 0x20 ... 0x5C | cursors and other shared graphics |
| 0x60 | palette |
| 0x64 ... 0x6C | three 64 KB colour tables (shading or translucency) |

Backgrounds by scene (frame 0 of the background graphic):

| Scene | Chapter | Size |
|---|---|---|
| 5 | 1 | 1095 x 897 |
| 6 | 2 | 2879 x 1313 |
| 7 | 3 | 1199 x 895 |
| 8 | 4 | 1760 x 1317 |
| 9 | 5 | 1199 x 897 |
| 10 | 6 | 2402 x 1317 |
| 11 | 7 | 1195 x 892 |
| 12 | 8 | 2319 x 1316 |
| 13 | 9 | 1757 x 894 |
| 14 | 10 | 1920 x 960 |
| 15 | 11 | 1761 x 480 |
| 16 | 12 | 1398 x 1121 |
| 17 | 13 | 640 x 480 |

### Saves

`Savegame_saveData` (0x4114E0) writes blocks in the same format as the
scene file (u32 size, u32 count, data): level, name, version header, Game
Stats (1512 bytes), World Stats (951928 bytes), Blowup Puzzle Data (752),
Encounter Data (109 x n), Encounter Variables (2 x n), Action Lists
(7096 x n), Time. Loading original saves is a goal.

## Globals found in the machine code

The export names these but gives no address; `tools/ida_make_idc.py` sets
them in a new database:

| Global | Address | How |
|---|---|---|
| g_scene (WorldStats) | 0x45AB20 | Scene_enter reads numActors (+0xB4) at 0x45ABD4 and passes &boundingRect (+0x0C) as 0x45AB2C; the actors land at 0x50188C, the export's `2468 * g_playerIndex + 5249164` |
| g_playerIndex | 0x543508 | the actor index Scene_enter scales by 0x9A4 |
| gameFlags | 0x5431A0 | Game_setGameFlag (0x407C90) |
| g_drawStruct | 0x56DA00 | pushed for Screen_clearGraphicsInQueue |

Scene_findActionArea (0x408980) walks 0x5316F0 = g_scene + 0xD6B4C + 0x84,
the action areas' polygon index, and reads their flags 0x2C before it.

## Rebuilding the IDA database

The old .idb no longer opens. Make a new one from the export:

1. `python3 tools/ida_make_idc.py` (writes `build/ida/sntrm_names.idc` and
   `build/ida/sntrm_types.idc`; they are derived from decomp/, so they stay
   in build/).
2. Open `backup/Games/Sanitarium/sntrm.exe` in IDA as a new database and
   let the auto analysis finish.
3. File > Script file: `sntrm_names.idc`, then `sntrm_types.idc`. Each
   prints a count in the output window; the second lists the prototypes
   IDA refused.

## Notes on the export

- `g_clipRect` is typed as a RECT, but `Screen_clip` (0x432840) reads its
  fields as left, right, top, bottom, with right and bottom inclusive.
- Many functions are typed `__thiscall` where the argument really comes
  in ecx from the caller's last call. For example, `Resource_getData`
  (0x430C80) shows its id in the wrong variable. Read the disassembly
  where the pseudocode does not make sense.
