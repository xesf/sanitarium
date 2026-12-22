# The walkthrough: checklist and autoplay

Each chapter has a list of steps: what the player has to do, in our own
short words, what in the game's state proves it was done, and how to do
it. This list has two uses:

- **The checklist** is a guide for every player. A panel shows the
  current chapter's steps and ticks each one when the game does it,
  however the player did it.
- **Autoplay** is a testing tool, only in debug mode. It plays a chapter
  through the real game, checks each step, stops at the first step that
  fails, and writes a log for analysis.

Chapters are numbered as walkthroughs number them (9 chapters), not as
the engine numbers them (`WS_CHAPTER`, 1 to 13). The scene to chapter
table is `s_scene_chapter` in `src/walkthrough.c`; it follows the order
in which the scenes lead to each other (5, 6, 7, 8, 15, 14, 9, 10, 11,
12, 16, 13, 17):

| Chapter | Name | Scenes | Autoplay starts in | Steps |
| --- | --- | --- | --- | --- |
| 1 | The Tower Cells | 5 | a new game | 19, passes |
| 2 | The Innocent Abandoned (the town) | 6 | 6 | 65, passes |
| 3 | The Courtyard and Chapel | 7 | 7 | 23, passes |
| 4 | The Circus of Fools | 8, 15 (the cave), 14 (the mansion) | 8 | 49, passes |
| 5 | The Laboratory | 9 | 9 | 17, passes |
| 6 | The Hive | 10 | 10 | 50, passes |
| 7 | The Morgue and Cemetery | 11 | 11 | 34, passes |
| 8 | The Lost Village and the Maze | 12 | 12 | 44, passes |
| 9 | The Gauntlet and Morgan's Last Game | 16, 13, 17 | 16 | 51, passes, to the end credits |

## The checklist

Press F3, or on a pad hold Select and press Y. No option is needed. With
`--debug`, the debug menu's last line opens it too. The checklist draws
over the scene in the 4:3 middle, so it looks the same in every view.

- Up and down scroll the list.
- Left and right show another chapter.
- B, Escape or the same key close it.

`[x]` marks a step that is done, and `>` marks the next required step.
Every tick comes from the game's state (flags, objects, encounters,
items), so a loaded save shows its ticks too. Bug checks are the
exception: they show the result of this session's autoplay.

`--walkthrough-panel` opens the checklist in `--shot`, for pictures.

## Autoplay

Autoplay runs only in debug mode: `--debug`, or `SAN_DEBUG` set to
anything but 0. Without it, `--walkthrough` prints why and exits with
status 1.

From the command line:

```sh
./sanitarium --debug --walkthrough=1 --shot=out.ppm --mute   # headless, prints PASS / FAIL
./sanitarium --debug --walkthrough=1                         # in the window
./sanitarium --debug --walkthrough=1@20000                   # starts after 20 s
./sanitarium --debug --walkthrough=2 --load=3 --shot=out.ppm --mute   # from a save
./sanitarium --debug --walkthrough=1 --walkthrough-log=ch1.log ...    # the log's file
```

In the window, the debug menu's line "Autoplay this chapter (N)" (just
above the checklist's line) starts autoplay from where the game is now:
chapter N is the current scene's chapter, and every step that the game's
state already shows as done prints "already done" and is skipped. While
autoplay runs, the line reads "Stop autoplay". Choose it again, or press
Cancel (B, Backspace) or Escape, to stop it; the press goes no further
into the game. A stop prints the step it stopped at. A run that the
menu started waits while the debug menu or the checklist is open.

Chapter 1 starts as a new game does. Other chapters start in their first
scene (the table above), or in the save given with `--load`. Autoplay
implies `--direct`, and with `--shot` and no `--time` it runs for at most
an hour of game time. Each step prints `PASS` with the world frame. A
failure prints what was expected and a short state dump (where the
player is, his status and items, the cursor, the encounter and the
puzzle); the log has the full dump. A failed required step or bug check
stops the run; a missed optional step does not. The exit status is 0
when the whole chapter passed and 1 when it did not. The last line says
whether the chapter's exit happened (the scene it ended in). A chapter
with no steps yet fails at once.

Autoplay acts as a player does and goes through the same calls as the
pad:

- **Hotspots** are used with `world_use_hotspot`, as Confirm uses the
  focused hotspot.
- **Items** come from the inventory (`world_toggle_inventory`, then
  `world_pick_item`) and are used on their target.
- **Puzzles** get the pad's focus on a part, then Confirm.
- **Encounters** are left with Cancel once their line ends, or a keyword
  is chosen (`KEYWORD`, `ASK_ALL`).

Autoplay never sets a flag or moves the player itself. Runs are
deterministic: the same command gives the same frames.

### The log

Each run writes a log, for analysis: `walkthrough.log` in the save folder
(on macOS `~/Library/Application Support/Sanitarium`, or
`SANITARIUM_SAVE_DIR`), or the file given with `--walkthrough-log=file`.
The run prints its path as it starts and writes it anew each time. Each
line is one event: the world frame (`g_world.frames`), then the event.

| Line | When |
| --- | --- |
| `chapter N "name" starts in scene S (K steps)` | The run starts. |
| `step N "text" starts` | A step starts (its flags are counted from here). |
| `walkthrough: step N ... PASS / FAIL / already done / MISSED`, `<op> a b`, `strike actor N`, ... | Every line that autoplay prints on stdout. |
| `route (x, y) -> (x, y): on this floor` or `: K link(s), first link area A (from) -> (to)` or `: none` | A route is planned. |
| `leg (x, y) -> (x, y), N path points[, around the actors]` | The game's walk starts a leg. |
| `steer from (x, y) towards (x, y), direction D` | The stick walks into a link's area. |
| `script S queued (actor A, entry E)`, `script S ended at line L (actor A)` | The script queue. Empty scripts (a lone `RETURN`) are left out. |
| `script S line L: OP p1 .. p6` | A script reaches a command. A line that the same entry ran in the last 120 frames is left out, so a loop shows once. |
| `script S waits at line L: OP p1 .. p6` | The command leaves the script waiting (once per wait). |
| `flags +n -m ...` | Game flags set (`+`) and cleared (`-`) since the last frame. |
| `item N added`, `item N removed`, `items now: ...` | The player's 8 item slots changed. |
| `scene S (was T)` | The scene changed. |
| `encounter N started (actor A)`, `encounter N: keyword K "text"`, `encounter N ended` | A talk, and each keyword chosen in it. |
| `puzzle N opened`, `puzzle N closed` | A puzzle. |
| `cursor hidden/shown, line cut C, takes clicks T, busy B, inventory open/shut` | The cursor's gate changed (what drops the player's presses). |
| `player (x, y) area A status S direction D` | Every 30 frames, and when his status changes. |
| `dump: ...` | After a failure: the player, the actors within 240 pixels (name, place, status, script), every flag the step changed, each queued script with its line and command, the puzzle, the encounter, the cursor's state, the matte and the next scene. |
| `chapter N FAIL at step K` | The run ended on a failure. |

An excerpt (chapter 1, the first stairs):

```
    115 script 22 queued (actor 0, entry 2)
    115 script 22 line 0: 04 214 0 9 0 0 0
    115 script 22 line 1: 01 214 0 0 0 0 0
    115 script 22 line 2: 1A 101 0 0 0 0 0
    115 script 22 line 3: 0D 0 0 0 0 0 0
    115 script 22 line 4: 05 0 0 0 0 0 0
    115 script 22 line 5: 3C 1 0 0 0 0 0
    115 script 22 waits at line 5: 3C 1 1 0 0 0 0
    116 flags +214
    116 cursor hidden, line cut 0, takes clicks 0, busy 0, inventory shut
    116 player (212, 380) area 841 status 5 direction 4 (status changed)
    116 script 22 line 6: 41 87 1 0 0 0 0
    116 script 22 waits at line 6: 41 87 1 0 2 -2147286953 0
    146 player (212, 380) area 841 status 5 direction 4
```

The parameters are the command's own, as the script changed them: a
waiting command keeps its state there.

The watchers cost nothing when no run goes on: `g_script_watch` and
`g_encounter_watch` are NULL then, and the rest is read once a frame by
the run itself.

### Walking

The game's walk finds only short paths: a line, two legs, or its search
along the linked areas. A player gets further by clicking along the way.
Autoplay does the same:

1. A grid search through the walkable areas finds the way (4 pixel grid,
   the same area test as `Actor_canMove`).
2. The player walks it in legs. Each leg is the furthest route point
   that the game's walk reaches as a line or two legs.

The walk's search can stop a pixel outside the areas, and no walk starts
from there, so autoplay doesn't use it.

The stairs are **links**: areas whose script moves the player to another
floor. Each chapter lists its links, with the point to walk into and the
point where the script leaves the player. When the goal is on another
floor, the route goes through the fewest links. It stays out of every
other link's area, so the player doesn't take stairs by accident.

Before using a hotspot, autoplay walks to where the hotspot's script
first walks the player (its first opcode 0x12 to 0x14). The script only
does something when the game's walk gets there.

## The step format

A chapter is a table in `src/walkthrough/chapterN.c`. The format is in
`src/walkthrough_int.h`.

```c
{ "Take the towel in the next cell", WT_REQUIRED,
  { OBJECT_GONE(OBJECT_TOWEL) },                              /* done when any holds */
  { WALK(CELL3_DOOR_X, CELL3_DOOR_Y), USE_OBJECT(OBJECT_TOWEL) } },  /* what autoplay does */
```

The kind of step:

| Kind | Meaning |
| --- | --- |
| `WT_REQUIRED` | The chapter needs it. A failure stops the run. |
| `WT_OPTIONAL` | Talks and extras. A miss prints and the run goes on. |
| `WT_BUG_CHECK` | Tries the trigger of a known bug (see below). |
| `WT_REPEAT` | Required, and its actions run again until its condition holds (a game of chance), up to 40 rounds, each with the whole step time. |

What proves a step was done (any one of up to three, `WT_CONDS`; all of
them for a bug check):

| Condition | True when |
| --- | --- |
| `FLAG(n)`, `FLAG_CLEAR(n)` | Game flag n is set or clear. |
| `OBJECT_GONE(id)` | Object `id` was destroyed (script opcode 0x11). |
| `ENCOUNTER_RAN(n)` | Encounter n ran at least once (its record's byte +0x6C). |
| `HAS_ITEM(n)` | The player carries item n. |
| `ITEM_COUNT(n, k)` | The player carries item n, at least k of it. |
| `MENU_SHOWN` | The menu is open (the game's end). |
| `SCENE_PAST(n)` | The game is in a scene after n. |
| `PLAYER_FREE` | The player can act: cursor shown, no script, encounter or puzzle holds him. |
| `AREA_ON(id)` | Action area `id` can be used (its game flags hold). |
| `PLAYER_IN(id)` | The player's feet are in walkable area `id`. |
| `PLAYER_AT(x, y)` | The player's feet are at (x, y). |

Pick a condition that stays true. An item gets used up, so an object
destroyed or a flag set says more than the item does. Every step of an
earlier chapter counts as done once the game is in a later chapter.

What autoplay does, in order, up to 32 actions (`WT_OPS`; the hive control needs 31 presses). Each waits
until the player can act (or the puzzle takes presses):

| Action | What it does |
| --- | --- |
| `USE_AREA(id)`, `USE_OBJECT(id)` | Walks to where the hotspot's script first walks the player, then uses it. An area is used only while its flags hold. |
| `USE_SHOWN(id)` | As `USE_OBJECT`, but does nothing when the object is not shown now (chapter 4's lost tickets, there only for a player without any). |
| `ITEM_ON_AREA(item, id)`, `ITEM_ON_OBJECT(item, id)` | Walks near, takes the item from the inventory, uses it there. |
| `USE_ACTOR(n)` | Walks to actor n (or where its script walks the player) and uses him: a talk with someone who walks about. |
| `WALK(x, y)` | Walks there, taking stairs if needed. Use it to step onto a trigger area, such as a cell's doorway that turns on its floor. |
| `TAKE_STAIRS(id)` | Walks into link `id`. It is done once the link's script takes over. |
| `OPEN_PUZZLE(id)` | Uses area `id` until its puzzle opens (a first use may only remark on it). |
| `PART(n)` | Presses part n of the open puzzle: the pad focus goes on it, then Confirm. |
| `PRESS(n, k)` | Presses part n k times, each followed by 30 world frames for its animation. |
| `LEAVE` | Presses Cancel in the open puzzle (for puzzles with nothing to solve). |
| `CHOOSE_ITEM(n)` | Takes item n from a choice of items the game itself opens. |
| `USE_ITEM(n)` | Opens the items as a click on the player does and takes item n (this is how the player changes). |
| `WHEN_SHOWN(id)`, `WHEN_HIDDEN(id)` | Waits until object `id` is shown, or hidden (timing traps). |
| `KEYWORD(n)` | In the talk that opens, chooses keyword number n. When no talk opens (a first use may only remark), this try ends and the step tries again. |
| `ASK_ALL` | The step's talks choose every keyword never chosen before they are left. |
| `STRIKE(a, b)` | From now to the step's end, uses (strikes) whichever of actors a .. b attacks within reach of the player. Chapter 2's fight follows its own rules (the scythe swings only while he stands). |
| `AREA_WAIT(id)` | Waits until action area `id` can be used (its flags hold). |
| `HOLD(mask)` | Holds these actions (`1u << INPUT_...`) while a script holds the player. |
| `WAIT(frames)` | Lets frames pass. |

When a step's actions are done and its condition still doesn't hold,
autoplay runs them again, up to three times (`WT_REPEAT`: 40). A talk
needs this: the first use is often only a remark. A step has 9000 frames
for its actions and its condition.

## Bug checks

A bug check tries the trigger of a known lock-up of the original
(docs/bugs.md) in the order that caused it. It then checks that the game
came back: the player is free, the hotspot is still there, and the step
completes. All of its conditions must hold within 110 world frames
(6 s) after its actions, and it has no second try. Examples for later
chapters:

- Chapter 3: use the water control box before opening Morgan's door,
  then `PLAYER_FREE` and `AREA_ON` for the door.
- Chapter 5: arrange the letters before bringing all of them down.

Chapter 1 checks two ScummVM Asylum tickets on each of the three
staircases:

- **#13089** (the interface freezes after the stairs): take the stairs,
  then `PLAYER_FREE` and `PLAYER_IN` the floor they lead to.
- **#13173** (the player moves during cut scenes): take the stairs while
  holding Right and Confirm all through the cut scene, then
  `PLAYER_FREE` and `PLAYER_AT` the point where the script puts him.

## Adding a chapter

1. Find the conditions in the scene's scripts (the `decomp/scripts` dump,
   or `script.c`'s trace from the debug menu). Note in the chapter file's
   header which scripts set what.
2. Name every id, flag and point in an `enum` at the top of the file. Use
   no bare numbers.
3. List the chapter's stairs as links.
4. Write the steps. Add the chapter to `s_chapters` in
   `src/walkthrough.c` and to `sources.mk`.
5. Run `--debug --walkthrough=N --shot=... --mute` until it passes, and
   read the log of each failure. A failure
   that is the engine's goes in its own commit, with the evidence.
