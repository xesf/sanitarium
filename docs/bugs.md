# Bugs of the original

Bugs that players of the original game run into. We aim to fix each one;
the walkthrough runs (`docs/walkthrough.md`) check the ones they can
reach. A fix is marked in the code:

```c
/* Original bug: <what goes wrong>. Fixed: <how>.
 * Also found by the ScummVM Asylum engine (<file or commit>). */
```

ScummVM's Asylum engine may be read only to learn about one of these bugs,
and a fix it inspired credits it.

| Status | Meaning |
|---|---|
| open | not reproduced or fixed yet |
| fixed | fixed, with how it was checked |
| not ours | the bug cannot happen in this engine, and why |
| not reproduced | tried through the real game by a walkthrough bug check; it did not happen |

## Players' reports

### Chapter 2: buildings no longer open (not reproduced)

After a while in the town, walls and roofs stop fading out when Max walks
up to a building, so he cannot enter any of them and the game cannot go
on. The original's 1.01 patch fixed it (the version shows with "v"); our
data is from the GOG release. Check that we behave as 1.01: the fade of
the buildings' objects (the action areas' scripts and the objects'
fades) after long play and after loading.

`--walkthrough=2` walks in and out of the shed ten times (its enter and
leave scripts 16 and 35 each run ten times) and plays the whole chapter:
the buildings keep opening. Not yet tried after a load.

### Chapter 3: the water control box before Morgan's door (not reproduced)

Using the control box (looking at it or using an item on it) before the
door of Dr. Morgan's office was ever opened: the cursor goes away and the
game waits forever, as in a cut scene. A save made then has lost the
box's hotspot. Check the box's and the door's scripts: a script waiting
on something the closed door never does.

`--walkthrough=3` uses the box twice before the door was ever opened:
script 19 takes its remark branch both times and control comes back
after 86 frames, the hotspot still there.

### Chapter 3: the record player stops (not reproduced)

Sometimes the record player's hotspot goes away, or a record put on it
never plays and the game waits. Taking a record off and putting another
on seems to cause it; swapping records directly much less. If the man
with the fish keeps dancing, the control box cannot be reached. Check
the phonograph's scripts for a state they can leave unfinished.

### Chapter 5: the chalkboard letters (not reproduced)

Moving letters in the bottom row before every letter was brought down:
a letter's hotspot goes away and it never comes down. Bringing all the
letters down first avoids it.

`--walkthrough=5` brings A and S down, swaps them in the bottom row,
then brings the other seven down: the board reads SALVATION and no letter
loses its hotspot. Neither the original's slot routines (0x427AD0 and
near) nor src/puzzles/boards.c clear a letter's used state.

### Chapter 5: the microphone forgets the words (not reproduced)

After the message on the board is solved, the door's microphone can show
an empty dialogue, as if the clues were never found. Unknown cause:
check which flags or encounter variables the board sets and the
microphone reads, and whether a load or the order of the steps loses
them.

The words come from encounter 79's own script, which reads the boards'
flags (281 .. 283); saves keep them. `--walkthrough=5` talks to the
microphone before the boards, gives a wrong code, and leaves after half
the words (flags 284 .. 288 start over): each later talk shows all seven
words and the right order sets 289. A save between the third board and
the microphone, loaded, shows the words too.

### Chapter 9: the angel statue (not reproduced)

In the players' numbering this is chapter 8; the statue is in SCN.013,
the gauntlet, which is our chapter 9.

Max sometimes does not put the angel statue together although every part
is held. Saving and loading on the spot makes it work, so some state
outside the save file is stale. Check what the statue's script tests.

`--walkthrough=9` assembled it in four orders, by Sarah, Olmec and
Grimwall: it always completed; a part before the torso is refused with
a remark and the player stays free. The scripts test the held item
before and after the walk to (890, 643), a flag on the torso's area
2176, and flags 928 .. 930. A guess at the cause: with no path to
(890, 643) the scripts end silently, and after the walk a held item that
is neither the head nor the left wing counts as the right wing; the held
item is not in the save, which fits "a load fixes it".

### The cinematics list (open, checked in the code)

The menu's cinematics screen counts 49 movies, but there are only 40
files (no Mov011, 014, 018, 024, 030 .. 032, 038, 040 in our data). Our
list shows only the movies marked as seen, so a missing one is never
listed. But the church entrance movie, seen in chapter 3, is reported as
never playable from the menu: check that the "seen" mark is set for the
movie that played, under the number the menu uses. Movies 31 .. 33 are
parts of Mov029.

In our code a movie is marked seen under its own number, and the menu
lists and plays it under that number. Autoplay plays no movies, so this
is not checked in play, nor the church entrance itself.

### Saving after the end (not reproduced)

After the end credits the menu still offered Save, and that save loads
as a black screen. Our menu saves only while a game runs (`s.game`), and
the end credits leave no game: check it at the end of the walkthrough's
last chapter.

`--walkthrough=9` ends on the end credits: the end-of-game opcode opens
the menu with no game, where the save rows and "return to game" do
nothing (menu.c).

## From ScummVM's tracker

ScummVM's Asylum tickets, sorted by their titles only (the tracker's
pages could not be read here). Most could be bugs of ScummVM's own
code rather than of the original; each is something our engine could
get wrong too, so the walkthrough runs check it. The tickets about
detection, versions, save thumbnails, start-up crashes and blitting are
left out: they concern ScummVM only.

| Ticket | Chapter | What to check |
|---|---|---|
| 13089 | 1 | The interface freezes after climbing the stairs in the first scene. Checked: control comes back 25 .. 42 frames after each of the 3 staircases (`--walkthrough=1`). Lead: each stairs script jumps to a bare `RETURN` when its first walk fails, before the lines that give control back (NOTES.md); seen once, not reproduced. |
| 13173 | all | The player can move during cut scenes. Checked in chapter 1: held Right and Confirm through the stairs do nothing (`--walkthrough=1`). |
| 13130 | 2 | A crash on an invalid direction in the town. Open: no trigger found through the game; directions are masked with `& 7` (actor.c) and the fight folds 5 .. 7 (chapters/chapter2.c); nothing crashed in `--walkthrough=2`. |
| 13147 | 2 | The town's Easter egg cannot be triggered. Not reproduced: object 0xC01 runs script 196 ("Publisher's head", 0xBFD) and the player is free after it (`--walkthrough=2`). |
| 13577 | 2 | The general store's door is open when it should not be. Not reproduced: door 0x355 used twice without the key leaves flag 48 clear and the player free (`--walkthrough=2`). |
| 13185 | 2 to 3 | A movie between chapters 2 and 3 was missing. Open: the portal (script 185) changes the scene with no movie, as the original's CHANGE_SCENE does; where such a movie would come from is not found yet. |
| 13109 | 3 | The fountain is not triggered. Not reproduced: script 55 fills it (flag 101) and the fountain then changes the scene (`--walkthrough=3`). |
| 13558 | 4 | The bodies in the water animate faster than in the original. Not reproduced: Object_update (0x40CBD0) steps a frame when 1000/fps ms have passed, checked each 55 ms scene frame, so an object never runs faster than its data (SCN.008's bodies: 5, 6 and 4 fps in the data, 4.55, 4.55 and 3.64 measured). |
| 16653 | all | Animations faster than in the original. Not reproduced in chapter 4: the same rule as 13558, nothing runs faster than its data. Chapter 6 by its data: no SCN.010 object can step faster than once a scene frame. |
| 13853 | 6 | A crash in the furnace room of the hive. Not reproduced: `--walkthrough=6` uses every hotspot of the furnace room before the lamps and after the furnace goes out; the player stays free and the hotspots answer. The ticket's exact trigger is unknown. |
| 13145 | 7 | The magnifying glass is drawn corrupted. Fixed (9b7d3e6): the original wraps the writings at 24 px, so each text is one line (Text_drawEx 0x4359E0's length -1 case); our wrap gave every word its own line and stacked all twelve texts. Each text is now drawn whole on its line. |
| 16967 | 4 | The game stops responding while talking to Timber (the circus freak show). Not reproduced: `--walkthrough=4` talks to Timber and goes on. |
| 13143 | ? | "A strange apparition": something shows that should not. |
| 13136 | all | The player yawns (the idle animation) during play. |
| 13135 | all | A subtitle line shows twice. |
| 17044 | all | The encounter's cursor still shows after the encounter. |
| 14059 | all | Holding Escape skips only one line of dialogue. |
| 13912 | all | The effects volume also changes the voices' volume. |
| 13579 | all | Hot keys behave inconsistently. |

## Found by us

- `actor.c`: an animation missing from the actor's graphics.
- `world.c`: an object at 0 frames a second divided by zero.
- `walk.c`: the walkable area test.
- `text.c`: a first word wider than the line.

See each place in the code for the details.

### The cursor stays hidden (not reproduced)

`SCN.011` script 49 and `SCN.015` script 36 have `RETURN` before
`SHOW_CURSOR`, so the cursor stays hidden after them; the Enhanced
release swaps the two (docs/releases.md). The scripts do end with the
cursor hidden, but each chapter's own code shows it again: in SCN.011
the globe (object 1261, `Spec_` of chapter 7) when flag 1009's line
ends, about 70 frames later; in SCN.015 Sarah's stagger (status 15, set
by flag 561). `--walkthrough=7` and `--walkthrough=4` check both. No
data fix needed.

### A talk left in the wrong frame locks the game (fixed)

A talk's script can play an animation or a movie (its commands 17 and
23), which hides the cursor until it ends. Leaving the talk is refused
while it plays, but only from the next update on: in the one frame
between, a right click or Escape ended the talk, nothing showed the
cursor again, and the game was locked. Found with the Enhanced release
without its sounds: Inferno's animation in chapter 4 (encounter 48,
"Fuel") starts as soon as her line ends. `idle` (`encounter.c`) now
refuses it from the command on. Checked with `--walkthrough=4` on that
copy, which stopped there and now passes.
