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
| `Script_` | 6 | the action list interpreter and its queue | `script.c` (done; movies, encounters, puzzles logged) |
| `Encounter_` | 44 | dialogue: keywords, portraits, its own script | |
| `Speech_`, `Reaction_` | 21 | speech playback, subtitles, player reactions | |
| `Spec_` | 21 | the chapter specific code, one function per chapter | |
| `Puzzle_*` | 151 | the puzzles: TicTacToe, Pipes, Wheel, Lock, Clock, VCR, HiveMachine, HiveControl, three Boards, TimeMachine, Fisherman, Morgue, MorgueDoor, Writings, and one called 11 | |
| `Menu_` | 42 | main menu, load, save, options, keyboard settings, credits | |
| `Savegame_`, `Config_` | 28 | saves, settings (in the registry) | |
| `Sound_` | 33 | DirectSound, panning, volume, music | `sound.c` (a mixer; the buffers discarded) |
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

### Saves (checked)

`SAVES\SAVE%02d.SAV`, written by `Savegame_saveData` (0x4114E0, read
from its disassembly) in the scene file's block format (u32 size, u32
count, data):

| Block | Size x count | From |
|---|---|---|
| Level | 4 x 1 | `g_scene.chapter`; the load opens scene chapter + 4 |
| Game Name | 1 x 45 | |
| Version Length, Version, Build | 4, 1 x 11, 4 | 11, "v1.01 FINAL", 851 (`Savegame_writeHeader`) |
| Game Stats | 0x5E8 x 1 | 0x5431A0 .. 0x543788 |
| World Stats | 0xE8678 x 1 | `g_scene`, 0x45AB20 |
| Blowup Puzzle Data | 0x2F0 x 1 | 0x45A820 .. 0x45AB10 |
| Encounter Data | 109 x n | n: u16 at 0x45A808 (`and ecx, 0xffff`) |
| Encounter Variables | 2 x n | n: u16 at 0x45A80A |
| Action Lists | 7096 x numScripts | absent when numScripts (world + 0xD6A44) is 0 |
| Time | 4 x 1 | `Game_getTick`, the time now (not the last frame's) |

`Savegame_canSave` (0x4113C0) asks for 954315 + 45 + 109 n + 2 (m + 3548
numScripts) bytes, which is exactly the blocks and their 12 headers: a
check of the layout. numScripts at world + 0xD6A44 equals the Action
Lists count in SCN.005, 006 and 017.

`Resource_readFile` (0x410D10) refuses a block whose record size or count
is larger than expected. `Savegame_readHeader` takes any version.

**Game Stats** is not only the flags. The offsets below come from the
addresses the exe stores to (llvm-objdump over 0x401000 .. 0x440000):

| Offset | Address | What | Here |
|---|---|---|---|
| 0x000 | 0x5431A0 | gameFlags, 0x208 bytes (4160 flags; the scripts use up to 2000) | game.c |
| 0x208 | 0x5433A8 | the once ambients played, 15 x s32 | `g_world.ambient_done` |
| 0x244 | 0x5433E4 | the timed ambients' next tick, 15 x u32 | `g_world.ambient_next` |
| 0x284 | 0x543424 | g_sceneFrameCounter | kept as loaded |
| 0x288 | 0x543428 | g_scriptQueue: 10 x { script, line, actor, next, prev } (`Script_queueScript` 0x401050) | `g_scripts` |
| 0x350, 0x354 | 0x5434F0 | the queue's first and last | |
| 0x358, 0x35C | 0x5434F8 | g_object_x, g_object_y | |
| 0x360 | 0x543500 | g_skipProcessing | `g_scripts.skip` |
| 0x364 | 0x543504 | g_encounter_isRunning | never saved set |
| 0x368 | 0x543508 | g_playerIndex | |
| 0x36C .. 0x378 | 0x54350C | g_scene_xLeft, _yTop, _offsetIndex, _offsetAdd, floats (the stores at 0x402B31 .. 0x402BB4) | the camera pan |
| 0x3E0 .. 0x3F4 | 0x543580 | g_skipDrawSceneFlag, g_matteVar1, g_actorUpdateEnabledCheck, g_matteInitialized, g_mattePlaySound, g_screenUpdateCount | |
| 0x518, 0x51C | 0x5436B8 | g_sceneFlag1, g_nextScreenUpdate | |
| 0x520 | 0x5436C0 | g_viewedMovies[49] | config.ini |

The fonts and cursors (0x3B4 ..) and the other fields are kept as the
last load left them. g_flag1 (0x45755E) and the actors' timers
(0x4468F0, 0x4559B0) are outside every block: a load does not keep them,
in the original either.

**Blowup Puzzle Data** maps these (IDA's globals, and the stores of the
reset routines: `Puzzle_Lock_reset` 0x4234C0, `Puzzle_Morgue_reset`
0x42E0B0):

| Address | What |
|---|---|
| 0x45A820 .. 0x45A84C | VCR: power, rewind, play, stop; holes x 3; jacks x 3; the TV's frame (0x45A848); done |
| 0x45A854 .. 0x45A85C | the lock's wheels |
| 0x45A860 .. 0x45A8D0 | the pipes' 29 node masks |
| 0x45A8D4 | the wheel's position |
| 0x45A8D8, 0x45A914, 0x45A958 | the boards' charsUsed (9, 9, 12 ints), solvedText (20, 20, 28 bytes), textPos (0x45A910, 0x45A94C, 0x45A9A4) |
| 0x45A9D8 .. 0x45A9EC | the morgue door's bolts: steps, out, drawn open |
| 0x45AA40 .. 0x45AAAC | the time machine: dials, pressed bytes (0x45AA58), the dial points (constants), the carriage's point (0x45AA88), increments, the dial it is at, step, target |
| 0x45AAB4, 0x45AAB8 | the clock's hand and weight |
| 0x45AABC .. 0x45AAD8 | the fisherman's panels, button, count |

The rest (0x45A9A8 .. 0x45A9D4, puzzle 11 at 0x45A9F0 .., the hive at
0x45AADC ..) is kept as the last load left it.

**Quick save.** `Savegame_quickSave` (0x4150C0) sets g_savegame_index to
24, the menu's last slot, but reads the name of file 25;
`Savegame_quickLoad` (0x414F90) loads SAVE25.SAV, which nothing writes.
An original bug: a quick save overwrote slot 24 and a quick load did
nothing. Both use slot 25 here.

**Checked here** (`SANITARIUM_SAVE_DIR`, `--save`, `--load`): for each
of scenes 5 .. 17, a save at 20 s, then a load followed at once by a
save, gives the same file except for what `Scene_enterLoaded` (0x40E2C0)
sets again: the player's last update and the scroll rect. The shot after
the load is the shot at the save, pixel for pixel. A chapter 2 save with
items and flags given, and its puzzle block filled with other values,
keeps them all. Run on, a loaded game drifts from the unbroken one only
through what no block holds (the actors' timers, the random seed), as
the original's would. No save from the original game was at hand to
load.

## Walking (checked)

Fields read from the export (IDA names) and placed by the addresses in
the machine code; actor 0 is at 0x50188C, action area 0 at 0x53166C,
g_scene at 0x45AB20:

| Field | Offset | Checked by |
|---|---|---|
| WorldStats width, height | 0x80, 0x84 | Scene_updateCoordinates (0x45ABA0); data: the background sizes (1095 x 897 ...) |
| motionStatus | 0x88 | 0x45ABA8; 0 in the files, Scene_enter sets 1 |
| camera pan target, step | 0x98 .. 0xA0 | 0x45ABB8 .. 0x45ABC0 |
| sceneRects, sceneRectIndex | 0xBC (6 RECTs), 0x11C | Actor_canMove 0x45ABDC .. 0x45AC3C; data: rect 0 is the background |
| actor paths | 0xC4F74, 1448 bytes each | sub_407DD0 writes 0x51FA94 (count), +4 current, +8 points, +968 directions |
| actor area | 0x64 | Actor_updateFinish 0x5018F0 |
| actor name | 0x730 | strcmp with "Crow" at 0x501FBC; data: names |
| actor steps N/S, diagonal, E/W | 0x830, 0x880, 0x8D0 (20 each) | Actor_getDistance 0x5020BC, 0x50210C, 0x50215C; data: 2 .. 12 |
| wander area id | 0x920 | Actor_updateStatusEnabled 0x5021AC; data: -1 or an area id |
| last idle check | 0x928 | 0x5021B4 |
| actor kind | 0x944 | 0x5021D0; data: 0 people, 1, 2, 3 |
| collision half sizes | 0x948, 0x94C | Actor_canMoveCheckActors 0x5021D4, 0x5021D8 |
| action flags, scripts | 0x48, 0x4C, 0x50 | Actor_updateFinish 0x5316B4 .. 0x5316BC |
| action palette, links | 0x98, 0x9C (5 ids) | 0x531704; sub_407DD0 reads 0x531708 |
| script counter | 0x1BB4 of 7096 | Script_queueScript 0x401090 |

- `deltaPointsArray` (0x4460F0): N (0,-1), NW, W, SW, S, SE, E, NE.
- The scene runs a frame, then waits until 55 ms after the last one
  (Scene_event_update, 0x40F810): about 18 frames a second.
  g_screenUpdateCount counts them; the idle timers (300 and 500 frames)
  use it.
- The right mouse button walks (status 1, `Scene_event_clickDown`), and
  its release stands the player (`Scene_event_activate`, 0x40FDB0). A
  left click on Max opens the inventory (status 6).
- Walking to a point (Actor_processStatus) tries a straight line, then
  two legs, then a greedy search through the areas that share a link id
  with the actor's area. It fails often (for example beside the statue
  in scene 6); the game mostly walks by hand.
- Not in the original: a click on the floor walks by `src/route.c`, a
  grid search over the walkable areas cut into legs that the walk above
  does. It keeps out of the stairs, which it finds by their area's
  script (ACTION_SCRIPT, 0x4C): one that sets the player's position
  (0x0B), walks him (0x12 .. 0x14) or changes the scene (0x2B). Checked
  against the walkthrough's links: SCN.005 areas 55, 56, 58, 60, 61, 63;
  SCN.007 the 10 of chapter 3; SCN.008 405, 407, 417, 418; SCN.014 the
  mansion's 8. It found all of them and no other areas.
- The routes take the stairs: of those areas, the ones whose script
  sets the player's position (0x0B, actor param 1 the player or -1) and
  never changes the scene. Along the script (plain jumps 0x36 taken,
  up to the first 0x10 or 0x00), the foot is the first walk (0x12 ..
  0x14, x and y params 2 and 3) and the exit the last 0x0B, or a walk
  after it. Checked: the exits equal the walkthrough's `to` points
  exactly for all 6 of SCN.005 (scripts 3, 5, 6, 9, 10, 12) and all 10
  of SCN.007; the feet are 2 to 26 pixels from its `from` points (those
  are the area's edge, the feet the script's walk target inside). A
  route steps in from the doorstep (the floor node beside the area
  nearest the foot) as a free walk (status 1) and waits until the
  script has left the queue and the cursor is back. SCN.006's 0x1E2 and
  0x1E4 (scripts 25, 26) return at once while flag 53 is clear (line 1,
  0x04 with param2 1); the route runs each script's flag tests (0x04,
  0x3F) with the flags as they are before it uses the stairs.
- SCN.005's walkway at (601, 192) is one pixel off the areas
  (polygon_contains), where stairs 1 up leave the player at (580, 195):
  a walk east from (600, 192) stops at once. The route steps aside by
  a grid node when a leg goes nowhere.
- In SCN.006 the player's position in the file is inside the statue's
  ring: the scene script must place him.
- Export glitches: Actor_processActionAll and Top pass garbage for their
  first call's last three arguments; the machine code passes the same
  ones as the other calls (0x40620F).

## Scripts (checked)

`Script_process` (0x402120) runs every queued script each scene frame
(from `Scene_updateScene`, 0x40B5B0) until it ends or waits. The layout,
placed by the machine code (queue at 0x543428):

| Field | Offset | Checked by |
|---|---|---|
| command | 0x2C bytes: +0 line count (first command only), +4 opcode, +8 .. +0x28 param1 .. param9 | the export's `Script_t`; data: opcodes 0 .. 0x63 |
| script variable | 0x1BB0 | opcodes 0x54 and 0x55 |
| queue entry | 20 bytes: script, line, actor, next, prev; 1 .. 9 used | Script_resetQueue (0x401020) clears 0x34 dwords from 0x543428: the entries, first (0x5434F0) and last (0x5434F4) |
| scene script | WorldStats 0x124 | Scene_enter, 0x40E63D: `mov eax, [0x45AC44]` then Script_queueScript(eax, 0); data: 1 in every scene |
| scene resources | WorldStats 0x128 | opcode 0x57 (palette), indexed `[reg*4 + 0x45AC48]` |
| action flags | object +0x88, area +0x54, actor +0x930 | opcodes 0x19 .. 0x3A: 0x45B294 (objects at 0x45B20C), 0x5316C0, 0x5021BC |
| actor items, count | +0x618 (8 slots), +0x940 | Actor_process_41BC00 .. 41BDB0: 0x501EA4, 0x5021CC |
| actor field_638 | +0x638 | opcodes 0x29, 0x2A: 0x501EC4 |

- A conditional jump (opcodes 0x04, 0x19, 0x1C, 0x1F, 0x26, 0x38, 0x4E,
  0x51, 0x55) only goes to a RETURN (0x10) or 0; the script then goes on
  with the line after it. Any other target ends the script (0x403C42,
  0x4049F4). The plain jumps (0x12, 0x14, 0x24, 0x2A, 0x4A, 0x56) set the
  line without that test, and the line after it runs.
- Opcode 0x04 jumps when the flag is set if param2 is 0: loc_407D90
  returns 1 for a clear flag.
- More than 1000 commands in one frame is a fatal error in the original;
  here the script is dropped.
- Opcode 0x0A writes the clock in ms (Game_getTick) into the actor's last
  idle check, which otherwise holds a frame count. Kept.
- Opcode 0x0F reads seven object ids from param4: param4 .. param9 and
  the next command's line count (Script_enableObject, 0x401A20, walks
  `&entry->param4` seven times).
- The angle tables of Actor_direction (0x4454D8, 0x4455D8, 0x4456D8) are
  `round(atan(i / 256))`, `round(atan(i / 16))` and `round(atan(i))` in
  degrees: all 768 bytes compared equal, so the engine computes them.
- Every scene's entry script runs to its end or a wait (`SAN_SCRIPT_TRACE=1`
  prints each command). In SCN.005 it plays the wake up animation (object
  1258), places Max at (150, 337) facing NE and gives control back.
- Clicks (Scene_event_clickDown, 0x40F8A0): an object, else an action
  area (find type 2 with action flags & 0x17), else an actor, by pixel;
  HitType 2 area, 3 object, 4 actor (Scene_hitTest stores 3, 2, 4 at
  0x40EA6C .. 0x40EA93). Scripts: object +0xC8 (0x45B2D4), area +0x4C,
  actor +0x92C (0x5021B8); object sound +0x6A0. A left click while the
  right button is held does nothing (cursor_state bit 2, set by
  Cursor_setState on WM_RBUTTONDOWN).
- The inventory: a left click on the player who has items sets status
  6; the items (actor +0x618, 8 slots) sit on a ring of 80 pixels
  (Game_initSinCosTables(8, 80.0, 40, 40) from Game_init; item i of n at
  90 + i * (360 / n) degrees, table 0x56DA40 from n(n - 1) / 2). Icons:
  WorldStats 0xD6A88 + 4 * item, lit 0xD6A48 + 4 * item (Actor_updateAndDraw
  reads `[4*item + 0x5315A8]` and `[4*item + 0x531568]`; data: SCN.005
  has items 1 and 2, SCN.006 items 1 .. 11; 0xD6A48 itself is the polygon
  count). The item under the pointer is WorldStats 0x120 (0x45AC40). A
  click on an icon puts that item in the player's hand (+0x638), which
  scripts test with opcode 0x2A; clicks then only hit things with action
  flag 8 (Scene_hitTestScene).
- Scene exits are scripts: in SCN.005 area 41 runs script 37, which
  leaves (movie 3, then scene 6) only once the player's field 0x638 is 2
  and the floor of area 49 is open (game flags 3 .. 6 clear). The chain
  was checked in SCN.009: `--flags=233,289 --place=1000,280 --script=46`
  walks, animates, runs the matte bars and enters SCN.010.
- Not yet:
  encounters, puzzles, the menu, reflections (0x5D), chapter 9's player
  change, the grey palette (0x3B).

## Sound (checked)

- Sounds are RIFF WAVE resources, 16 bit mono: 22050 Hz in the shared
  pack 18 (interface: 0x80120000 item taken, 1 and 6 objects fading out
  and in, 2 inventory closed, 3 item under the pointer, 4 item picked, 5
  inventory opened or closed by a pick), 11025 Hz for speech (pack 3:
  Max, pack 4: the others) and music; some music entries are 22050 Hz.
  The mixer steps any rate to 44100 Hz. Checked with SAN_SOUND_DUMP on
  SCN.007: its music (MUS.007 entry 5, at -1500) matches the source,
  correlation 0.93 at lag 0, RMS 521 for 511 expected, the rest being
  its ambient loop.
- Volumes are DirectSound's hundredths of a decibel. Settings
  (Config_load, 0x41A970): music -1500, ambient -2000, SFX -1000, voice
  -750. A pan lowers the other side by as much.
- Music: pack 2 is Music/MUS.<chapter + 4> (the original copies it to
  RES.002). Most of its 28 offsets are 0, absent entries; MUS.010 holds
  only entry 16. The state (WorldStats 0x6D8 .. 0x6E8, after the 15
  ambient sounds) was matched against SCN.005 .. 017: entry in use at
  0x6DC (-666 none), status byte 0x6D8. Scene_enter starts the entry in
  use except in chapter 1. Opcode 0x32 changes it at once or with a
  fade (150 a frame to -2500, then back), 0x33 stops it.
- Ambient sounds: 15 records of 0x38 at WorldStats 0x38C, count at 0x6D4;
  game flags at +0x18 as Object_isVisible reads them. Random ones play 10
  times in 10000 a frame. All resources are in the scene's own pack.
- Object sounds: 16 slots of 16 bytes at object +0xCC, then 50 frame
  sounds of 24 bytes at +0x1CC (resource, frame, slot, attenuation,
  loops, delta), ending at +0x67C; the position at +0x680 / +0x684, 0, 0
  for the frame's centre. 417 objects have sounds. Objects with flag 4
  read the resource's first bytes as a size; none has sounds and no
  position.
- Speech: a line is a sound and a text in pack 0. The player's voice per
  chapter is the table 0x441298 (1, 2 and 3 in chapters 4, 6, 8, 10, 11,
  12), written at WorldStats 0x2C0. Fonts: WorldStats 0x54 ("{" texts)
  and 0x5C. Subtitles are drawn 600 wide at x 20 of the 640 view, at y
  40 when the player is in the lower half, else 320.
- The speech packs RES.104 / 204 / 304 are the same file on each CD; 13
  of their offsets go back to earlier data from entry 1004 on, so an
  entry's size is up to the next larger offset.

## Encounters (checked)

- SNTRM.DAT: u16 variable count (102), the variables (s16), u16 0, u16
  encounter count (80), then 109 byte records; 8930 bytes, nothing left.
- A record: +0 u32 the first text of its lines, +4 u32 its script (a
  pack 0 resource), +8 50 x u16 keywords, +0x6C u8 the times it ran
  (variable 2 when it starts). A keyword: bits 0 .. 11 its number
  (text 0x80000E61 + n), 0x8000 shown, 0x4000 seen from another
  encounter, 0x2000 chosen.
- Script commands are 4 bytes: u8 opcode, u8 param1, s16 param2 (a
  negative param2 names a variable). Checked in Encounter_runScript's
  disassembly (0x412A7C, 0x412C78).
- A line's sound is pack 4 entry (text - encounter 0's first text).
- WorldStats 0x58 font of chosen keywords, 0x74 / 0x78 the scroll
  arrows, 0x7C the box, 0x128 + 4n the scene's graphics (portraits).
  Portrait tables: 0x4413A0 (16, by chapter) and 0x4413E0 (80, by
  encounter), copied.
- The portraits' frames are the expressions ('N' 0, 'H' 1, 'E' 2, 'S'
  3): Encounter_setupSpeechData writes +0xC of the portrait block
  (0x455B50 / 0x455A70), its frame. The animation field (+0) is only
  ever 0.
- The keyword list: 3 columns 145 apart, 8 rows 16 apart, from the
  right of the player's portrait plus the arrow's width.
- The box cross-fades with the scene's background (cfgPerformance > 1,
  the default 4), not with the actors. Here it does so only in HD;
  without HD it is drawn opaque, as at cfgPerformance <= 1.
- "Goodbye" is compared with the keyword's text (English data); other
  languages would mark it chosen.

## Cursor (checked)

- WorldStats 0x20 holds 13 cursors: 0 .. 7 the walking directions, 8
  the inventory, 9 the arrow (still) or use (bouncing, action flag 1),
  10 talk (flag 2) and encounters, 11 over the player with items, 12
  flag 16 (and chapter 2's other player).
- 0xD6AC8 and 0xD6B08: the cursor while holding item 1 .. 16 (+4 per
  item), still and over something it can be used on
  (cursorResourcesAlternate[31 + item] and [47 + item] in Scene_updateCursor,
  0x5315E8 and 0x531628 in the exe). Checked in SCN.005: items 1 and 2
  only, 0x80050096 .. 0x80050099, after the icons at 0xD6A48 / 0xD6A88.
- Cursor_set takes the old cursor's frame count as the last frame;
  kept.

## Movies (checked)

- Vids/MOVnnn.SMK, all "SMK2": 640 x 160 with interlaced lines (shown
  640 x 320 at y 80), except mov000 (640 x 320), 66.66 ms a frame, one
  track of 16 bit mono 22050 Hz compressed sound. All 40 files decode to
  their last frame; sound length matches the frames (MOV004: 10.26 s
  for 154 frames).
- Captions: vids.cap, [MOVnnn] CAPTION = "first last index" triples; the
  text is pack 0 entry 0x445810[movie] + index (47 entries, checked
  against the exe), font 0x80010039, drawn from row 400.
- The movie plays in the matte state at 85 (Encounter_drawScreen): the
  bars grow 4 a frame with the palette moving to grey (/85), then shrink
  from 90 to 170 with it moving back (/80). The bars cover the whole
  wide view.
- Views (not in the original): the picture is 2:1, so "fit" keeping the
  80 caption rows is 768 x 384 in 16:10 (x1.2, width bound) and 800 x 400
  in 16:9 (x1.25, height bound); "fill" is 960 x 480, cropping 96 / 53
  pixels a side. Pixels are repeated, not blended (8 bit colour).
- Volume: Utils_convertVolume makes "Cinematic Volume" (-500) linear,
  32768 at 0.
- Enhanced's movies (not in the original; `webm.c`, `vp8.c`):
  `StreamingAssets/vids/movNNN.webm`, the same 40 numbers. Each is
  DocType "webm" by Lavf: EBML header, one Segment of known size with
  SeekHead, Void, Info (TimecodeScale 1 ms), Tracks, Tags, 15 to 100
  Clusters of known size and Cues. One track: V_VP8, 640 x 320,
  DefaultDuration 66 666 666 ns; no sound track. Every frame is a
  SimpleBlock without lacing (no BlockGroup); all are shown (no altref
  frame left hidden). Times are whole ms (0, 67, 133, ...), so
  round(time / DefaultDuration) gives the SMK's frame number exactly.
  The picture is not line doubled: it is a 640 x 320 picture of its own.
  Frame counts match the SMKs' except MOV000 (the ASC logo): 477 frames
  (31.8 s) against 582. Checked by walking the elements of every file
  (a script) and by decoding all 25 227 frames, the same as ffmpeg's.
- Enhanced's caption texts: its res.000 (en, de, fr) holds two entries
  more from 0x4B5 (a caption of MOV029 cut in three) and one more from
  0x4D2 (an empty one that MOV039's captions skip); its vids.cap counts
  them. So MOV033 .. MOV044 start 2 or 3 entries later than in GOG
  (`s_caption_texts_enhanced`, every movie's first caption matched to
  GOG's text).
- Enhanced's other ids (checked entry by entry, a script over the packs
  of GOG and of en, de, fr): only packs 0, 1 and 18 are renumbered.
  `text_own` (text.c) maps the ids that the engine names itself; the
  scenes' and talks' ids are already Enhanced's own. The keywords start
  at 0xEC3 (en), 0x742 (de), 0x731 (fr); the credits, from 0x5DD, have
  433, 356 and 339 lines and end at an empty text, as on the CD (362).
  Pack 1 has a palette more at 0x3A, pack 18 a sound more at 8.
- Enhanced's sounds (`unity.c`, `fsb.c`, `clip.c`, `vorbis.c`): in the
  packs each is an empty RIFF file of 44 bytes; the clip of the same pack
  and entry is in the Unity assets. Checked with scripts over all files:
  - `sharedassets1` to `4.assets`: serialized format 22, Unity
    6000.3.18f1, no type descriptions. `audioData_<LANG>` and
    `movieData_<LANG>` are in 1 (EN), 3 (DE), 4 (FR), and the movies' DE
    and FR in 2; found by name. Every clip's name is its entry in hex.
  - 3 677 entries a language; German and French take packs 2 and 7
    to 16 (510 of them) and pack 17's entry 0x78 from the English file.
  - Pack 2 is the music, the 28 entries that GOG spreads over `MUS.005`
    .. `017` by the same numbers. Pack 4 is the same in GOG's three
    speech packs, 2 442 entries.
  - Each clip is an FSB5 bank, version 1, one mono sound: Vorbis at
    11000, 22050 or 44100 Hz (block sizes 256 and 2048, floor 1; no
    header but the setup's CRC-32: 0x39E4F39A, 0x8D00698D, 0xD6E0BBD4),
    or PCM16. 11000 Hz where GOG has 11025, with the same length in ms.
- Chapter 4's tickets: a player who pays his last ones sets flag 326,
  which shows three "Ticket" objects (1592 to 1594); one gives 1 to 3.
- Chapter 8's gongs (SCN.012 scripts 105 to 110) test which gongs still
  sound (opcode 0x4A; each lasts 8.8 s): without sound, no solution.

## Menu and the game's start (checked)

- Start (Menu_eventHandler's first WM_ASYLUM_INIT, 0x41A500): MOV000
  (the logo), then a new game when no slot 0 .. 24 has a save, else the
  menu. A new game (Game_restart 0x415830, Game_startGame mode 0,
  Game_playIntro 0x41B630): scene 5, MOV001, the scene's music, game
  flags 4 and 12, then sound 0x80120007 over black, waited for.
  Its text is in res.000 though nothing shows it: 0x80000441 .. 0x80000443
  (checked in GOG's and Enhanced's res.000; Enhanced rewords 0x441 and
  0x443 to match the voice and shows them; viewer.c uses Enhanced's
  wording when it reads GOG's English text). The sound (RIFF, 22050 Hz
  mono 16-bit, 13.42 s) has quiet spots near 5.6 - 6.4 s and 8.6 - 9.2 s;
  the captions first started there (6.2 and 9.0 s), which was late when
  heard: they start at 0, 5.2 and 7.0 s.
- Pack 1: 0x00 the background (frame 1 with the icons, 0 behind a
  screen), 0x01 the eye (10 frames; drawn through table 3 behind a
  screen), 0x02 / 0x03 the cursors, 0x04 + i the icons, 0x10 the font,
  0x16 the lit font, 0x11 the palette, 0x12 .. 0x15 the tables; the
  credits 0x17 .. 0x1E, the end's 0x1F .. 0x25; music 0x26 (credits),
  0x27 (menu), 0x28 (end); test sounds 0x29 .. 0x2B; the icons' names
  spoken 0x2C + i; the end's line 0x38. All drawn at (0, 0).
- Tables in the exe, read from the file and matching the values IDA
  named them after: the icons' rectangles 0x4418C0 (12 x RECT), the eye
  0x4418B0 (260, 229, 379, 245), the eye's frame per direction 0x441560
  (3 5 1 7 4 8 2 6), the line positions from 0x441650 (Yes 247,273;
  No 369,273; Prev 30,340; Next 550,340; Main Menu 300,340; audio's
  Main Menu 220,360 and Test 360,360; Return To Game's 285,273), the
  default save name's number per chapter 0x441520 (0 1 .. 9 4 4 8 9).
- Text (pack 0): the icons' names 0x51D + i, the screens 0x529 .. 0x5A6,
  the movies' names 0x54F + n, the credits 0x5A7 + line (362 lines of
  24 pixels, from x 320), "No game has been loaded" 0x712, the chapter
  names 0x713 + chapter.
- The menu runs at 55 ms ticks: the icons' frames, the blink of the
  name's cursor, the credits' 2 pixels, the messages (30 ticks saved,
  60 for a failed load).
- Scene titles (SceneTitle_*): World Stats 0x2B8 is the title graphic and
  0x2BC its palette, the two entries before the scene pack's last
  (checked in SCN.005 .. SCN.017, e.g. 0x800500CC / 0x800500CD); the
  spinner 0x80120011 at x -290 + 580 x progress, the font 0x80120012,
  the chapter's name centred on x 332, y 30.

## Chapter code and puzzles (checked)

- g_specFunctions at 0x445158: 14 entries by chapter, 0 for chapter 0;
  chapter 1 is 0x41BE10. Object_update calls it for each object with
  actor -1; Actor_update calls it for each actor but the player after a
  step on a path, except in chapter 9.
- Spec_playSoundChapter1's actor half compares the actor index with
  1582 and 1584 (object ids); no scene has that many actors, so it never
  runs. Utils_getRandomBool is rand() % 10000 < 30.
- Objects start at 0x45B20C, 0x6A8 bytes each; +0x68C holds 5 resource
  ids (Object_getRandomResourceId reads them; Object_update tests the
  first), not a count. An idle object switches to one at random when it
  restarts.
- Actor_isResourcePresent: in status 9, the animation is one of the
  actor's graphics 15 .. 19 (found among 10 .. 19); then Max (player
  type 0, not chapter 9) says line 13 at its first frame.
- Chapter 2's state is one block read through four names:
  dword_543540, g_data (0x543564), g_actorData (0x543598) and
  g_actorData2 (0x543660); g_data[13..20] is g_actorData[0..7] (the
  creatures' height above their shadows, 160 at rest), and
  actorUpdateEnabledCounter (0x54368C, actor 8's round) is
  g_actorData2[11]. Actors start at 0x50188C, 0x9A4 bytes each (from
  the code's addresses; IDA's Actor_t agrees).
- Kept from the original: status 14 and 15 reset dword_543540[actor]
  (the wrong array: g_data[actor - 9]); the creatures are hit-tested
  against actor 12's first frame; the shadows take their graphic from
  actor 13's direction; object 1486 at frame 15 resets object 0's frame;
  g_globalDirection (0x45599C) is never written, so the big one takes
  its graphic 0 in status 18.
- The scene's sound ids are at WS 0x2C4 (soundResourceIds; SCN.006
  holds pack 6 resources there).
- Game_reset (0x4158F0) calls the 14 entries at 0x4463EC; 0x4234C0
  Puzzle_Lock_reset sets the lock's wheels to 4 and chapter 2's block.
- Scene_changePlayer 666 / 667 swap 11 cursors, 3 fonts, the encounter
  arrows and box (WS 0x74 up, 0x78 down, 0x7C) and the shade tables
  for the scene's graphics 20 .. 37 and 48 .. 50, and back.
- g_puzzle_eventHandlers at 0x445030: 17 entries, entry 4 empty, entry
  0 the VCR (0x41D250).
- The VCR's state is 0x45A820 .. 0x45A84F: power, rewind, play, stop,
  the 3 holes, the 3 jacks, the TV frame (0x45A848), done (0x45A84C).
  Its 10 rectangles at 0x446780 (checked against the exe): the 4
  buttons, the 3 holes, the 3 jacks' resting places.
- The VCR palette (scene resource 29) holds white in entry 0: in its
  full screen mode, Screen_setupPalette sets entries 0 and 255 from the
  system palette (black and white), so graphic_palette does too.
- Kept from the original: a jack can be taken from its resting place
  while it is in a hole, and the hole still names it.
- After the VCR is solved, Movie_play(2, Scene_handleEvent) hands back
  to the scene; the bars then shrink from 82 with the grey fading back,
  as world_matte_step does from 85 (matte_once removes the bars at the
  end).
- The cursor gates the mouse: the window procedure
  hands button messages on only while g_cursorDisplay_count (0x457428)
  is above 0 or g_flag1 (0x45755E) is set. Cursor_show caps the count
  at 1; Cursor_set hides and shows, so it keeps it. The scene's
  WM_ASYLUM_INIT ends with Cursor_show, so every scene starts with it
  shown. The VCR sets g_flag1 with each Cursor_hide for a jack in hand
  and clears it with Cursor_show; the lock sets it when it opens, and
  Scene_changePlayer(668) clears it. game_takes_clicks() is that test;
  the puzzles use it (the scene and the speech skip do not yet).
- Tic tac toe (0x422570): the 9 fields' points at 0x456478 (4 points
  each, set by WM_ASYLUM_INIT), the marks' places from
  Puzzle_TicTacToe_initPositions, the strikes from drawField's switch.
  O picks at random (CRT rand) among: its winning fields, the ones that
  block X, the fields beside its own lone marks, the fields of empty
  lines, any empty field. Flags 114 (X won), 215 (O won). No click
  comes while a mark is drawn in: the cursor is hidden.
- Chapter 3 (0x426320 Spec_chapter3) has only sounds and
  Reaction_chapter3 (0x426620: items 0 .. 5 say lines 170, 182, 181,
  172, 171, 169; past them, line n itself).
- Chapter 4 (0x4266B0 Spec_chapter4): sounds (objects 1402, 1449,
  1450 and 1424 play without Utils_getRandomBool, object 1455 only while
  flag 358 is clear, 1470 has two chances), object 1338 at frame 15 sets
  flag 387 and 1343 at frame 6 clears it. Reaction_chapter4 (0x426C60):
  item 2 says line 64 when the player's numberValue01 (0x940) is 1, else
  65. Actor_updateNumbers (0x426D40) puts that count, in font 1,
  centred 40 wide at the item's y + 8; Scene_update draws it after the
  scene, and it goes when the items do.
- Chapter 5 (0x428DC0 Spec_chapter5): its sound routine is a null one.
  Spec_setPaletteGamma (0x4290F0) runs on each call, object or actor:
  every 5 s one chance in 5 to flash to palette 0x8001003B; the count
  then goes on each call and switches the palette at 500 (back), 1000
  (flash) and 1500 (back), and 1 to 2 s later an ambient sound, 2 to 6,
  thunders. Its globals 0x456960 .. 0x45696C are 0 in the exe. Objects
  1185 to 1189 start the next one (Object_setNextFrame) at their last
  frame while flags 244 to 248 pass along; 1190 starts 1191 at frame 7;
  1191's last frame sets 243. 1186 (flag 245 clear) and 1190 at frame 1
  zero their first frame sound's three first fields (0x1CC .. 0x1D4).
  Reaction_chapter5: item 1 says line 197.
- Scene_drawRain (0x40AD80): tile 0x8001003A every 64 pixels over 704 x
  512, moved by (camera % 64) / 8, a frame further each call; Scene_
  update draws it in chapter 5 while flag 249 is set, and the wheel over
  its screen. Here it covers the whole view.
- The wheel (puzzle 5, script 45:14), tables checked in the exe:
  contacts 0x4424E0 (24), flags 0x442540 (32, then 8 spark graphics at
  0x4425C0: 57, 63, 62, 61, 58, 60, 64, 59, read as flags[lock + 31] by
  Puzzle_Wheel_toggleLocks, which writes 0x446A2C + 4 g: the spark
  frames at 0x446B10 by graphic), turns 0x4425E0 (16), points 0x442620
  (56; a turn's place is read as resourceIndexes[2 g + 2], that is
  points[g - 7], all 342,87), rects 0x4427E0 (4). The lever at position
  p toggles flags[3p .. 3p + 2]; pulling it once at each of the 8
  positions opens all eight locks (253 .. 260), which sets 261. The
  sounds are the scene's graphics 65 to 69 used as sound ids.
- The boards (puzzles 6 to 8, scripts 22 to 24 at line 11): letter maps
  are { c, x, y } (12 bytes) at 0x442850 (9), 0x4428C0 (9) and 0x442930
  (12), found with Puzzle_*_findRect, which reads x at y - 4 from
  &map[0].y. The youth's map ends with an empty entry at (0, 0), "key
  hides to"'s with two; a click there put a 0 into the slots. They are
  left out. Riddle lines { index, played } at 0x446B30 (0, 1, 2),
  0x446B50 (3, 4) and 0x446B68 (5, 6, 7): text 0x8000042C + index,
  voice 0x80040961 + index. Solved: sound 0x80030001, then flag 281,
  282 or 283 once it ends. "A N A L " on salvation's board plays one of
  0x80030000 + {5, 6, 7, 10, 11, 28, 29, 30, 31, 32, 36} (0x442820) on
  leaving. Puzzle_Wheel_reset (0x428D50) clears the three boards'
  state (60, 68 and 80 bytes from 0x45A8D8, 0x45A914, 0x45A958).
- Tested with the pad: the wheel solved by lever, left, at each of the
  8 positions (the last pull opens three locks, then the scene goes on);
  each board spelled in order, and salvation's also as SALVATOIN then
  two slots swapped; each sets its flag and returns to the scene. A scan
  of SCN.009's 53 scripts found nothing not written.
- Chapter 6 (0x42A6C0 Spec_chapter6): objects 2324, 2337, 2399, 2410,
  2418, 2469, 2504 play a sound (Utils_getRandomBool); each call for
  actor 2 or 3 moves ambient sound 0 (0x38C + 0x30) to the actor's
  feet. Reaction_chapter6: items 1 to 10 say 59, 81, 60, 84, 88, 54,
  74, 139, 97, 121.
- The hive machine (puzzle 15, script 6:15): 5 buttons at 0x4429F0
  (then where the result shows, wrong at [5], right at [6]), each with
  its sound graphic at 0x4429D8 (27, 25, 26, 23, 24); the tune at
  0x4429C0 is 24 25 25 23 27 26 (buttons 4, 1, 1, 3, 0, 2); dots at
  0x442A28. A button sways between 13 + i (frame / 2, up then down,
  512 / 1024 in its third field) and plays 18 + i once when pressed;
  the hit test is by pixel (Scene_hitTestPixel). The check runs when a
  press's animation ends and there are six: right sets 834 and plays
  86, wrong plays 85; 60 frames later out, or a new try.
- The hive control (puzzle 16, script 97:17): records of { frame, x,
  y } from 0x446C08 (44; 1 and 2 unused); clicks by pixel, the parts at
  0x442ED8 as { graphic, record } (14: dial positions 0 .. 5, the two
  counters, three levers, the reset button, display 0's lamp button
  (graphic 42), display 1's (41)). State at 0x446BD8: per display 5
  ints (3 levers, its counter, the display number 0 or 1, 24 bytes
  apart); a lever sets its bit in both. Puzzle_HiveControl_
  updateScreenHelper1 looks the 5 ints up in 48 rows at 0x442A58: the
  number is lever bits 1, 2, 4 plus 8 times the counter (all rows
  checked), drawn as the frame of graphic 55 or 56. Lamp i lights when
  display i / 6 shows pairs[i][0] with the dial at pairs[i][1]
  (0x442F48: 5 12 22 13 20 6 / 21 4 14 13 20 6 at dials 0 .. 5); the
  dial's frame per position at 0x442FA8 (14 12 8 5 2 0), start 3. All
  12 lamps (0x45AADC .. 0x45AB0C): flag 640, sound 83, out. Each lamp
  lowers the hive's hum (73) by 50. The gates draw through
  translucency table graphic 70; Puzzle_HiveControl_reset (0x42AA30,
  in Game_reset's table) keeps the lamps, a new game here clears them.
- Tested with the pad: the machine's tune (left, confirm, right right,
  confirm confirm, down left, confirm, up up, confirm, down, confirm)
  leaves and script 6 goes on; six presses of one button show the
  wrong result and start over. The control solved at dial 3, 0, 4, 1,
  2, 5 (36 presses), flag 640, back; script 97 then waits at line 22
  for object 2566, which shows only with flag 594 (set before in the
  game): with it, the script runs to its end. A scan of SCN.010's 116
  scripts (queued at 2 s; script 1 never ends here) found nothing not
  written.
- Chapter 7 (0x42AB00 Spec_chapter7): object 1276 plays 0x80040749
  with flag 423 and not 405, object 1377 0x8004074A, each one time in 5
  (Spec_playSoundChapter7). Actors 1 and 2 follow the player by actor
  0's direction (x at 0x5018A4, records 0x9A4 apart) until flag 1108;
  object 1261 frees the player when flag 1009's line ends; object 1337
  (visible with flag 384) opens the item ring on flag 1021 and queues
  area 2447 (item 3 held), 2448 (another item) or 2445 (none).
  Reaction_chapter7: items 1 .. 8 say 239, 234, 249, 259, 260, 272,
  237, 262. Scene_hitAreaChapter7 (0x42AA90): the 21st click on area
  2504 sets flag 1108 and shows actor 1 at (570, 225); its counter is a
  static that the original never resets. Left out: flag 1144 on area
  1088 with Control held (a key, not an action).
- The writings (puzzle 9, scripts 69:25, 99, 102): 12 lines, texts
  0x80000721 + i, at the points in Puzzle_Writings_update (left
  aligned at x 70 / 130, the last two centred at 320); drawn once into
  a copy of graphic 5. With item 3 (the glass) the lens (graphic 9,
  mask 8, rim 7 at frames 0 .. 26) shows that copy shrunk by 95 / 75
  around the pointer; flag 481. The palette flickers to graphic 6
  seven times in 10. Text_drawEx's width there is 24 pixels, less than
  any first word: its line of length -1 draws each text whole, and the
  byte before each of the 12 texts is 0 (checked), which ends its loop.
  So each text is one line (writings.c), not a column of words.
- Puzzle 10 (Puzzle_11_*, 0x42B530 .. 0x42C470) is a cut furnace:
  script 60 (area 1259, "Furnace Controls") returns at line 18 before
  its puzzle line 21, and scene 11's graphics 11 .. 18 are all
  0x800B011E (a palette, no frame) and 54 .. 57 the one-frame button
  0x800B0141. Listed in docs/discarded.txt. Puzzle_hitTest2 (0x42E490)
  stays for the fisherman, which calls it too.
- The morgue door (puzzle 11, scripts 13:14, 97): hot rectangles and
  draw points from 0x42C610 / 0x42D1E0, graphics 19 .. 33, sounds 0 ..
  8. The valve winds the right gear (a frame in 3 of its 16, to 14);
  the lever beside it (frame 4 at rest) sends it to the upper (up, to
  0) or lower gear (down, to 7), a step of 0 .. 3; a bolt lever stands
  at 5 times its step. The small levers let a gear run back (only the
  upper one sets its gear's frame to 10 first). The wheel turned left
  draws every bolt at step 3 (frame 15 .. 25) in the same turn; both
  out: flags 608, 384, 391, a 2 s wait (a busy loop there), out.
  Puzzle_Morgue_reset sets the lever to 4 and both steps to 0.
- The time machine (puzzle 13, scripts 62:14, 98; area 1781 "Aztec
  Calender"): button rectangles at 0x45A1A0 (edges in), carriage stops
  at 0x45AA60, pressed state bytes at 0x45AA58 (the export's state[8 *
  i] there is stops[i - 1]), turns at 0x45AA90. A press sends the
  carriage (5 frames a stop, sound 17 on arrival) and turns the dial a
  notch of 4 frames, one each 6 frames. Dial frames start 0, 4, 20, 16,
  20 (counts 32, 32, 64, 96, 96); 28, 0, 0, 0, 0 sets flag 925 (sound
  18 the first time) and leaves 31 frames later.
- Tested with the pad, from the line before each puzzle, the scene's
  start script done (the cursor shows at 12.7 s): the morgue door in 6
  winds (3 valve turns, lever down x 3, up x 3) and one wheel turn; script
  13 goes on (area 2632, script 111). The time machine in 16 presses
  (dial 0 back 1, 1 back 1, 2 back 5, 3 back 4, 4 back 5); script 62
  goes on to scene 12. The writings with and without the glass, left
  from 69:25 (the script goes on to flag 1021 and the ring). A scan of
  SCN.011's 115 scripts (queued at 14 s) found nothing not written.
- Chapter 8 (SCN.012, 0x42E5E0 Spec_chapter8). g_scene is at 0x45AB20
  (WS_RESOURCES 0x128 = 0x45AC48), so the pushes 0x543130 / 0x543148 /
  0x543180 + 4k are world-record offsets 0xE8610 (a light's timer),
  0xE8628 (its step) and 0xE8660, and 0x543160 .. 0x543178 the seven
  wheels' object indexes (0xE8640, Scene_world_setWheelObjecs 0x42F9B0
  at each Scene_enter: discarded, chapter8.c finds 2113 .. 2119 by id).
  Object field 0x67C (stride 0x6A8 from 0x45B20C) is OBJ_TRANSPARENCY.
  - Spec_checkFlags (0x42F110, checked against the disassembly): six
    lights (objects 2579, 2580 or 2634 with flag 881, 2581 .. 2584),
    each with flags on / done / hold / shown / wake (543 .. 545, 875,
    1062; 816 .. 818, 876, 1063; ...). The timer starts up to 2 s early
    (rand % 2000); every 10 s (unsigned compare) the light steps 8
    calls in (translucency 4, 4, 4, 5, 5, 5, 5, 6) or out (6 - step / 4),
    then off; hold keeps the timer at now; wake starts it at once.
  - Spec_updateObjectFlags (0x42FB50): objects 2593, 2590, 2594, 2596,
    2591, 2592 lose OBJECT_ANIMATING while sounds 0 .. 5 are silent.
  - The wheels 2113 .. 2119: flag 612 + n steps wheel n a frame; it
    runs on to a frame that is a multiple of 4 below 17, or 3 mod 4
    from 17 (the original's (char) % -4). Frames 0, 4, 8, 12, 16, 23,
    27 set flag 866 once, with sound 6 at the effects volume - 10.
  - Object 2500: frame 23 gives item 1 (once, flag 815), frame 50 is
    destroyed and gives the player back (direction 4, cursor shown
    twice, motion 1, global flag 1 clear, actor 0 shown). Object 2674
    at its last frame with no speech sets 897. Object 2445 lowers
    ambient 4's delta (and 5's with flag 937) by 5 to -100.
  - Spec_playSoundChapter8 (0x42ECB0): 2123 and 2543 use rand() % 100
    < 30, 2578 every time, 1786 only while 553 is clear and no speech;
    actors 1 .. 6 hum (sounds 8, 7, 11, 12, 13, and for 6 the original
    tests sound 14 but plays 7) while flag 528 is clear.
  - Reaction_chapter8 (0x42F060): items 1 .. 8 say 58, 59, 60, 111,
    75, 76, 77, 78.
  - Ambient 1 of SCN.012 has flag 99999 (world-record 0x3E0), which
    the ambient code logs as out of range; not chapter 8's code.
- The fisherman (puzzle 14, scripts 93:0, 116:20): six panels and a
  clear button. g_puzzle_fisherman_polygons at 0x4572E0 (immediates
  in Puzzle_Fisherman_reset 0x42F770, [6] = 277, 398 at 0x457310):
  lit-panel points [0 .. 5], the button [6] (70 x 30, edges out), the
  panels' corners [7 + 4n]. Puzzle_hitTest2 (0x42E490) is
  Puzzle_hitTest with the ray to points[2].x + x + 700. Graphics 38
  (background, no key), 39 (palette), 40 .. 45 (lit), 47 (cursor, 7
  frames); sounds 9 (panel) and 10 (button), effects volume - 10.
  setFlags (0x42FA30): flags 801 .. 806; the count goes on for 4, 2,
  0, 1, 5, 3 (4 only from 0), else back to 0; the sixth ends it.
  update sets `ready` every frame; the button clears the flags and,
  after 5 more frames, the panels (the 0x1C memset clears 45AAD4 too);
  solved, 10 frames later flag 619, the scene's palette, out. Entering
  again after a solve clears 619. Its reset also clears 0xE8610 /
  0xE8628, which Scene_load reads again from the scene.
- Tested with the pad (the puzzle queued at 15 s: scene 12's start
  scripts hide the cursor before that): "right x4 confirm left confirm
  left left confirm confirm right confirm confirm" presses 4, 2, 0, 1,
  5, 3; flag 619 is set and script 116 goes on from line 22 to its
  return at 56. A wrong order (4, 0) then the button puts them out, and
  panel 4 can be pressed again. A scan of SCN.012's 197 scripts (queued
  at 2 s) found nothing not written.
- Chapter 9 (0x42FBA0 Spec_chapter9): objects 2514 .. 2519 at frame 3
  count flags 776 .. 781 and queue the script of area 2524, 2518 ..
  2523 for 0 .. 6 of them; its sound half is nullsub_2. Reaction_chapter9
  (0x42FD10): lines 284, 285, 286, 329 .. 332, 322, (8: none), 465.
- Chapter 9's player change, read from the disassembly:
  - opcode 0x61 calls Actor_updatePlayerChapter9 (0x409270) once, then
    waits while g_scene.nextPlayer (0x54312C) is not -1;
  - 0x409270: g_playerIndex is at 0x543508; actors are 0x9A4 bytes from
    base 0x50188C, so 0x502238, 0x502BDC and 0x503580 are actors 1, 2
    and 3's graphic. 1 to 2 / 3 takes graphic 7 / 8 from its last
    frame; 2 to 1 / 3 graphic 4 / 3 from frame 0; 3 to 1 / 2 graphic 5
    from frame 0 / 6 from its last; then status 21. The frame count is
    the new graphic's (the export passes the player instead);
  - Actor_updateStatus21 (0x40C250): graphics 3, 4, 5 play forwards and
    switch the palette half way, the others backwards and set it every
    frame; at the end Scene_changePlayer(next), status 4, next -1;
  - the palettes: g_scene + 0x124 + 4 n, the scene's graphic n - 1;
  - Scene_changePlayer (0x405140), chapter 9: the new one takes the
    player's feet and direction, 8 item slots (rep movsd ecx 8 at
    +0x618), the palette and one of flags 635 .. 637; the old one is
    hidden. Scene_enter ends with Scene_changePlayer(1) in chapter 9.
  - Checked: SCN.013's script 1 turns 1 into 3 (frames 28 .. 43), then
    into 2 (43 .. 58).
- Reflections (opcode 0x5D, 0x401830 Actor_process_401830; 0x401320
  Actor_updateDirection), from the disassembly: fields at actor +0x974
  (has), +0x978 (side 0 .. 8), +0x97C (area index or -1), +0x980 (the
  image actor), +0x984 / +0x988 (the line: the area polygon's corner on
  that side when param 8 is 0), +0x98C / +0x990 (added), +0x994 ..
  +0x9A0 (the ends, unread). The image's graphic is its own set's
  [k - k % 5 + direction folded to 0 .. 4], where k is the actor's
  graphic's slot; its frame count is that graphic's (the export passes
  the direction). Original bug: with the graphic not found the image's
  is set from an unset local; here it is kept. Checked: SCN.014 script
  6 at (520, 790) puts actor 1 at (520, 694) (line y 750, dy -16).
- Chapter 10: Spec_chapter10 (0x41D7F0) calls only nullsub_2 (discarded);
  Reaction_chapter10 (0x41D860): lines 91 .. 95.
- The clock (puzzle 12, 0x41D3E0), from the disassembly: 12 hour rects
  at 0x441A30 (to 0x441AF8), the hand's frame per hour at 0x441990
  (2, 4, 6, 8, 10, 11, 13, 15, 17, 19, 21, 0); the pendulum (graphic 2)
  at 0x441A00, the hand (3) at 0x441A08, the weight (4, frame 6) at
  0x441A10. State: 0x456394 pendulum, 0x45AAB4 hand (10 at start),
  0x45AAB8 weight, 0x456398 target, 0x45638C turning, 0x456390 leave.
  A click sets the target and steps once, the cursor hidden; each update
  steps the hand towards it; on arrival the cursor shows and the hand on
  frame [11] (0, twelve) sets flag 511, which ends it. Checked: hour 12
  with the pad sets flag 511 and script 25 plays line 36's sound; hour 1
  then cancel leaves on the other branch (line 48).
- The pipes (0x425F50), checked against the disassembly (the export's
  arrays overlap):
  - nodes: 0x45A860 holds 29 masks, sources 0 .. 3 and tanks 25 .. 28
    at 15, the 21 pieces (nodes 4 .. 24, 0x45A870) one bit each, first
    set by Puzzle_Pipes_reset (0x4261D0);
  - links: 0x441EF8, 52 bytes a node: its index, then 4 links of
    { node, edge, byte mask here, byte mask there } (node -1: none).
    Every edge shows from both ends;
  - setupHelper fills 0x456700 (source x tank), 0x456910 (tanks a source
    reaches), 0x456920 (sources reaching a tank) and 0x456740 (41 wet
    edges). Point i (4 .. 43, at 0x441D68) shows edge i - 3; points 12,
    31, 39 are (-1, -1) and the switch skips them; graphic 32 for points
    8, 9, 22, 23, 26, 27, 15 for the others (byte table 0x425EA0);
  - the levels: 25 / (tanks the source reaches) per source, bytes at
    0x4567EC; the gauges at 0x4567E8 step toward them. setup clears 16
    bytes from 0x4567EC, so frames 0 .. 2 of 0x4567F0 too;
  - piece graphic: 0x441B50[piece] + 0x441B18[position] (3, 7 or 11
    plus 0 .. 3); g_puzzlePipes_frameIndexes (0x4568B0) is never set;
  - the spiders: 0x4565B0, 52 bytes each (active, squashed, moving,
    direction, frame, frame count, target x, y, x, y, width at header
    +0xE, height at +0xC, graphic); findRect tests them dead or alive;
  - the lever sets flags 96 .. 99 (0x441B40) when all four sources reach
    one tank and no other; the cursor hides while it drains.
- The lock (0x423250): its 16 points at 0x4564E0; Puzzle_hitTest takes
  four from 0, 2, 4 (a notch down) and 8, 10, 12 (a notch up). The
  wheels have 44 frames, a notch every 4; open at 32, 28, 0, which sets
  flag 52 (115 on entry). Lights _4 and _5 start at -1 (0x446AF8, in the
  exe's data) and keep their state between visits. While it opens the
  original blits only every 10th frame.

- Chapter 11 (src/chapters/chapter11.c), the fight in the dark, from
  the disassembly (the export's Spec 0x41D900 is _PARTIAL):
  - its fields in the world record (g_scene 0x45AB20 + offset): hits
    0xE848C, wake timer 0xE8490 (-666 unset), light cycle 0xE8494,
    target 0xE849C (666: area 1670), tickValueArray 0xE84A0 (by actor;
    Distance uses [actor + 10]), swings 0xE8518, tickCountArray
    0xE851C, the fallers' landing y 0xE8594, tickCount01 0xE865C.
    Outside it: g_actor_tickCount 0x4468F0 (-1) and the step of object
    1957, dword_4563A0 (0 until Game_reset sets it to 1: 0x41F220 is
    chapter 11's entry in the Game_reset table at 0x4463EC, called here
    from puzzle_reset);
  - actorRects at 0x446820: 13 RECTs, read from the exe; rise() takes
    0 .. 3 for actors 10 .. 13, drop() 6 .. 12 for actors 2 .. 8 and
    4, 5 for actors 16, 17;
  - 0x407D90 is "flag clear" (neg; sbb; inc), the export's loc_407D90;
    the stagger (0x41EA60) holds at frame 5 while flag 570 is set;
  - tick comparisons are unsigned, so -666 is never due;
  - Actor_update returns for status 12 of actors 1 .. 8 and 10 .. 15
    (no spec, direction or area update); 0, 9 and 16+ walk.
  - "_UNUSED" in the IDB is wrong for 0x41EDD0, 0x41EF20 and 0x41F220
    (object 1899 calls the first two), and 0x41ED50 (_Chapter2) is only
    called in chapter 11.
  Checked: script 10 from line 1 with flag 990 (area 1507, which the
  walk to (1450, 200) needs) puts Max in status 14; creatures 10 and 11
  rise (14 -> 12 -> 14) and drift to his y - 5; three bites (14 -> 15,
  Max 16) fell him (17), actor 1 gets up 2 s later and the wake queues
  area 1574's script (script 3). With the pad, confirm on creature 10
  queues script 33 (flag 561), Max swings (15) and it dies (17, hidden).
  Flags 564 and 572 (script 4) start the light cycle 565 -> 570 -> 567,
  568, 569; flags 598 and 685 drop actors 2 and 3 (shadow 1.5 s, 27 a
  frame, burst at frame 4).
- Chapter 12 (src/chapters/chapter12.c): Spec 0x41F410 (named _UNUSED,
  it is g_specFunctions[12]): twelve (object, flag) pairs, read from the
  disassembly; past frame 1 with the flag set, area 1971's script.
  Reaction 0x41F8F0 (chapters 12 and 13): Reaction_play(0).
- Chapter 13 (src/chapters/chapter13.c): Spec 0x41F900. While flag 1122
  is clear: object 2859 steps every 50 frames (g_sceneFrameCounter,
  [0x543424]) and at 59 sets 1121, takes the scene script's entry off
  the queue (Script_updateQueue with WS_SCENE_SCRIPT, guarded here: only
  an entry in use) and queues area 2578's script. Nine switches, at
  frame 0, queue area 2237's (2876 .. 2878), 2329's (2892 .. 2894) or
  2331's (2895 .. 2897) script when actor 0's area id is in their list
  (0x4468F8 .. 0x446AB8, zero ended, read from the exe). Checked: the
  countdown reaches 59 at frame 2950 and scripts 21, 22 and 24 run.
  Actor_updateStatusEnabled's idle line is Speech_playPlayer(507) in
  chapter 13, Speech_playIndexed(4) elsewhere.

## Widescreen (checked)

`--camera-check` in each scene (SCN.005 .. SCN.017), at 16:10 and 16:9:
the art's size against the WorldStats size, the camera's range for
each scene rect through `world_update_camera`, and, at 3, 12, 30 and
60 s, the visible objects and actors only the wide view shows.

- Backgrounds: SCN.007, 008, 009, 015 are 1 pixel wider or taller than
  their WS size, SCN.011 3 pixels narrower and shorter (1195 x 892 art,
  1198 x 895 WS). With no rect the camera could show 3 columns and rows
  past SCN.011's art, as in the original's 640 view; its rect 0
  (0, 0) - (1194, 891) is the one in use and keeps it inside.
- The bytes after a scene's own rects read as rects with huge values
  (rects 4 and 5 in several scenes); SCN.011's rect 1
  (2000, 50) - (2879, 150) lies outside its art (a copy of SCN.006's
  numbers?). Neither is ever in use here.
- Rooms 640 wide, narrower than the wide view, now drawn centred with
  black sides: SCN.010 rect 1 (1762, 0) - (2401, 1316), SCN.012 rect 1
  (0, 838) - (639, 1313), SCN.014 rects 0 .. 3 (the house's rooms). Before,
  16:10 and 16:9 showed the rooms beside them (SCN.014's cellar with the
  house's upstairs rooms at its left).
- Only in the wide view's sides: scenery (walls, fences, rails, rocks,
  traps, drops of water) and three ever-present actors (SCN.006 Meg on
  her swing and the blowing paper, SCN.007 orderlies 3 and 4 in the
  courtyard). No actor or object waits off screen for a cue there, so
  nothing is hidden on purpose.
- SCN.017 is 640 x 480, drawn centred; its rect 0 is 641 wide.
- Fixed screens at 16:9 (lit columns 107 .. 746 of 854): the chapter
  title, a puzzle (the fisherman), SCN.017, a movie in the original view;
  the main menu 108 .. 723; an encounter's box is centred over the
  scene.
- `--extension-shots` finds 34 fixed screens: the menu (0x80010000
  frames 0 and 1), the credits (0x80010017), the end's credits
  (0x80010021), the 13 scene titles, 15 puzzle backgrounds (the writings
  have two walls, 0x800B0119 and 0x800B011A) and SCN.017's background.
  The puzzles come from opcode 0x37 in each scene's scripts: SCN.005
  puzzle 0, 006 puzzles 2 and 3, 007 1, 009 5 .. 8, 010 15 and 16, 011
  9, 10 (the cut furnace: no screen), 11 and 13, 012 14, 014 12. Each
  one, started and drawn once, draws its background opaque at the 4:3
  middle. The only other 640 x 480 graphic among a scene's resources
  (+0x128) is SCN.006's 17 (0x8006027A), the tic tac toe's overlay,
  drawn colour-keyed over everything: not a background, so no art.
- With extension art, 4:3 shots of the menu, the credits, a title, the
  VCR, the fisherman and SCN.017 are byte for byte the ones without it.

## Draw order (checked)

`Scene_drawScene` (0x40DD30) sorts the visible actors by their feet
(`Scene_buildUpdateList`, 0x40A300, into 0x451988 with the CRT's qsort at
0x437690: MSVC's, `cmp eax, 0x8` before its shortsort) and gives each a
priority against the objects it overlaps (`Scene_processUpdateList`,
0x40A3C0). Larger priorities are drawn first.

| Field | Offset | Checked by |
|---|---|---|
| object mask line | +0x74 .. +0x80 | 0x40A532: `[edi+0x3C .. 0x48]`, edi = &flags (+0x38), with flag 2 |
| object mask polygon | +0x84 | 0x40A565: `[edi+0x4C]` times 0x654, with flag 0x40 |
| actor mask object | +0x0C | 0x40A618 writes 0x501898 |
| actor field_934, field_938 | +0x934, +0x938 | the export; flag "an object set the priority" |
| actor reflection | +0x974, +0x980 | Actor_process_401830 |

- An actor whose feet are inside an object's polygon, or not below its
  line, is behind it: drawn masked by an object with flag 4, else given
  the object's priority + 3; otherwise the object's priority - 1.
- Objects with flag 0x2000 stay hidden (0x4000) until an actor has been
  behind them (0x8000).
- The loop over earlier actors that lowers a priority takes its rects
  from actors 0, 1 ... rather than from the list (0x40A74C). Kept.
- The objects are tested against the wide view, so that actors in the
  extension are hidden behind them too.

## The walkthrough's chapter 1 (checked)

What `src/walkthrough/chapter1.c` relies on, checked in SCN.005's
scripts (the `decomp/scripts` dump) and by running `--walkthrough=1`:

- The cells' floors (areas 0x51, 0x53, 0x57, 0x58) need flags 3 to 6,
  the walkways (0x87B to 0x898) need them clear. A cell's doorway area
  sets its flag (scripts 13 to 17); walking onto the floors outside
  (script 7, script 8) clears them. The tower's floor (0x48) needs flag 1,
  set by its threshold (0x47, script 4, which needs the door's flag 7).
- The stairs are walkable step areas whose scripts (5, 6, 3, 9, 10, 12)
  hide the player and place him on the other floor. Where stairs 1 down
  leaves him, (420, 309), is inside the stairs-up area (0x38) too, but
  Scene_findActionArea (0x408980) takes the higher index, the west floor
  (0x39), so the stairs do not run again.
- The stairs scripts jump to a bare RETURN (line 16 in 5 and 6, 15 in
  the others) when their first walk fails or ends short, after hiding
  the cursor and disabling Max; the lines that give them back come after
  it. Not met in a normal climb (the bug checks pass), but a lead for
  ScummVM ticket #13089 (see docs/bugs.md).
- Talks (objects 0x630, 0x62E, 0x1B9; scripts 48, 49, 47) remark first
  (an object flag bit) and start encounters 1, 0 and 2 the next time;
  an encounter record's byte +0x6C counts its runs (Encounter notes).
- The VCR's solution is in `src/puzzles/vcr.c`; its success cut scene
  sets flag 28 itself, so the safe is open without using the screens
  again.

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
2. Open `backup/Games/Sanitarium GOG/sntrm.exe` in IDA as a new database and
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

## Gamma

- Screen_setGammaLevel (0x415360): with cfgGammaLevel (0 .. 8) not 0,
  the palette resource's block goes through Screen_setPaletteGamma
  (0x4153F0) into g_palette_main, then Screen_setupPalette. Per entry
  (0 .. 254, from the block's first colour, its first-entry and count
  fields ignored), with the 6-bit values c and top = max(r, g, b):
  v = top + (level * (63 - top) + 31) / 63, and each non-zero channel
  becomes 4 * ((top >> 1) + c * v) / top; a zero channel keeps what the
  palette had. Its raw form (id 0, a 4-byte-per-entry palette in
  reverse order) is never called with id 0.
- Its callers (39 sites) follow nearly every Screen_setPalette: scene
  entry and area palettes (Scene_handleEvent, Actor_updateStatus21),
  the puzzles' palettes, encounters, scene titles, the menu
  (0x80010011), InsertCD. screen_load_palette applies it.
- Screen_palette_doFade (0x432460) runs Screen_setPaletteGamma on its
  target at every level: at 0 the rounding lifts each non-zero channel
  by 4 * (top >> 1) / top, 1 or 2 of 255. Ours applies it only from 1 up
  (the default fade lands on the stored palette, as the shots expect).
- Movie_setupPalette (0x433350) does not call it: movies keep their
  colours.
