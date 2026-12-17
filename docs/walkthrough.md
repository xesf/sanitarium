# The walkthrough: checklist and autoplay

Each chapter has a list of steps: what the player has to do, in our own
short words, what in the game's state proves it was done, and how to do
it. This list has two uses:

- **The checklist.** A debug panel shows the current chapter's steps and
  ticks each one when the game does it, however the player did it.
- **Autoplay.** `--walkthrough=N` plays chapter N through the real game,
  checks each step, and stops at the first step that fails.

Chapters are numbered as walkthroughs number them (9 chapters), not as
the engine numbers them (`WS_CHAPTER`, 1 to 13):

| Chapter | Name | Scenes | Steps |
| --- | --- | --- | --- |
| 1 | The tower cells | 5 | written, passes |
| 2 | The town | 6 | not yet |
| 3 | The courtyard and chapel | 7 | not yet |
| 4 | The circus | 8 | not yet |
| 5 | The laboratory | 9 | not yet |
| 6 | The hive | 10 | not yet |
| 7 | The morgue and cemetery | 11 | not yet |
| 8 | The village and the maze | 12 | not yet |
| 9 | The gauntlet to the end | 13 to 17 | not yet |

## The checklist

Start with `--debug`, then press F3 (on a pad, hold Select and press
Y). The debug menu's last line opens the checklist too. The checklist
draws over the scene in the 4:3 middle, so it looks the same in every
view.

- Up and down scroll the list.
- Left and right show another chapter.
- B, Escape or the same key close it.

`[x]` marks a step that is done, and `>` marks the next required step.
Every tick comes from the game's state (flags, objects, encounters,
items), so a loaded save shows its ticks too. Bug checks are the
exception: they show the result of this session's autoplay.

`--walkthrough-panel` opens the checklist in `--shot`, for pictures.

## Autoplay

```sh
./sanitarium --walkthrough=1 --shot=out.ppm --mute    # headless, prints PASS / FAIL
./sanitarium --walkthrough=1                          # in the window
./sanitarium --walkthrough=1@20000                    # starts after 20 s
```

Chapter 1 starts as a new game does. Other chapters will start from
their first scene. Autoplay implies `--direct`, and with `--shot` and no
`--time` it runs for at most an hour of game time. Each step prints
`PASS` with the world frame. A failure prints what was expected and a
state dump (where the player is, his status and items, the cursor, the
encounter and the puzzle). A failed required step or bug check stops
the run; a missed optional step does not. The exit status is 0 when the
whole chapter passed and 1 when it did not. The last line says whether
the chapter's exit happened (the scene it ended in).

Autoplay acts as a player does and goes through the same calls as the
pad:

- **Hotspots** are used with `world_use_hotspot`, as Confirm uses the
  focused hotspot.
- **Items** come from the inventory (`world_toggle_inventory`, then
  `world_pick_item`) and are used on their target.
- **Puzzles** get the pad's focus on a part, then Confirm.
- **Encounters** are left with Cancel once their line ends.

Autoplay never sets a flag or moves the player itself. Runs are
deterministic: the same command gives the same frames.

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

What proves a step was done (any one of up to three; all of them for a
bug check):

| Condition | True when |
| --- | --- |
| `FLAG(n)`, `FLAG_CLEAR(n)` | Game flag n is set or clear. |
| `OBJECT_GONE(id)` | Object `id` was destroyed (script opcode 0x11). |
| `ENCOUNTER_RAN(n)` | Encounter n ran at least once (its record's byte +0x6C). |
| `HAS_ITEM(n)` | The player carries item n. |
| `SCENE_PAST(n)` | The game is in a scene after n. |
| `PLAYER_FREE` | The player can act: cursor shown, no script, encounter or puzzle holds him. |
| `AREA_ON(id)` | Action area `id` can be used (its game flags hold). |
| `PLAYER_IN(id)` | The player's feet are in walkable area `id`. |
| `PLAYER_AT(x, y)` | The player's feet are at (x, y). |

Pick a condition that stays true. An item gets used up, so an object
destroyed or a flag set says more than the item does.

What autoplay does (in order, up to twelve). Each action waits until the
player can act:

| Action | What it does |
| --- | --- |
| `USE_AREA(id)`, `USE_OBJECT(id)` | Walks near the hotspot and uses it. |
| `ITEM_ON_AREA(item, id)`, `ITEM_ON_OBJECT(item, id)` | Walks near, takes the item from the inventory, uses it there. |
| `WALK(x, y)` | Walks there, taking stairs if needed. Use it to step onto a trigger area, such as a cell's doorway that turns on its floor. |
| `OPEN_PUZZLE(id)` | Uses area `id` until its puzzle opens (a first use may only remark on it). |
| `PART(n)` | Presses part n of the open puzzle: the pad focus goes on it, then Confirm. |
| `WAIT(frames)` | Lets frames pass. |
| `TAKE_STAIRS(id)` | Walks into link `id`. It is done once the link's script takes over. |
| `HOLD(mask)` | Holds these actions (`1u << INPUT_...`) while a script holds the player. |

When a step's actions are done and its condition still doesn't hold,
autoplay runs them again, up to three times. A talk needs this: the
first use is often only a remark.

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
5. Run `--walkthrough=N --shot=... --mute` until it passes. A failure
   that is the engine's goes in its own commit, with the evidence.
