# Controls

Sanitarium was made for the mouse. The cursor changes shape over a hotspot
(look, use, talk, grab), and a left click acts on it. Holding the right
button walks Max towards the pointer. A left click on Max opens the
inventory ring, and the right button closes it (`Scene_event_clickDown`,
0x40F8A0).

This engine keeps that, and adds a second way to play that needs no
pointer at all. The game shows the method that you used last. When you
touch the mouse, the cursor comes back. When you press a pad button, the
cursor goes away and the focus highlight shows.

## Pointer mode (mouse, touch)

The same as the original, with a walk to a point added:

| Action | Mouse | Touch |
|---|---|---|
| Use, look, talk | left click | tap |
| Walk to a point (new) | left click on the floor | tap on the floor |
| Walk towards the pointer | right button, hold | two fingers, hold |
| Run (new) | double click, or Shift held | double tap |
| Inventory ring | left click on Max, right click to close | tap Max; the Menu button closes it (iOS) |
| Menu, back, put away the held item, skip | (the keyboard's Escape) | the Menu button (iOS), Back (Android) |
| View: 4:3, wide, wide in HD | (F2) | hold the Menu button (iOS) |
| Show every hotspot (new) | middle click, hold | (planned: long press) |

### The Menu button on iPhone and iPad (new)

These have no Back key, so the app draws a small, faint button at the top
right: on the black side of the picture when there is room, else over its
corner. A tap does what Escape does: it skips a movie or a line, closes
the inventory ring, puts away the held item, leaves a conversation or a
puzzle, goes back in the menu, or opens the menu. Holding it for half a
second switches the view. The game stays in pointer mode. The button goes
away while a gamepad or a keyboard plays, and a touch brings it back.

### Walking to a point (new)

In the original, a left click where there is nothing to use does
nothing, and only the right button walks Max. Here, a click or a tap
where there is nothing to use walks Max to that point. A double click or
a double tap does the same, and Max runs until he gets there.

- Max finds a way around corners, walls and other people
  (`src/route.c`). The original's own walk goes only in a line or in two
  legs, and a script's walk to a point uses the same walk.
- If the point is on another floor of the same scene, Max takes the
  stairs to get there. He walks to the foot of the stairs, steps in,
  and the game's own animation takes him up or down. Then he goes on
  from the other end. A run (double click or double tap) goes on after
  the stairs.
- If the point is not on the floor, or Max cannot reach it, he walks to
  the nearest point of the floor that he can reach. If a point on
  another floor is clearly nearer, he takes the stairs to it.
- Max does not take a way that leads to another scene. He stops on the
  floor next to it. To take it, walk into it with the right button, two
  fingers, the stick or the keys.
- Stairs that are closed for now (their script does nothing until
  something happens in the story) are not used. If stairs do not take
  Max where they should, he finds another way or stops.
- A click on a hotspot acts on it, as in the original. A new click
  replaces the walk. Walking by hand (the right button, two fingers, the
  stick, the keys) or a button that acts stops it.
- When a script takes Max on the way (a remark as he enters a place),
  he goes on afterwards, unless the script moved him. An encounter, a
  puzzle or another scene ends the walk.

## Direct mode (gamepad, keyboard)

No pointer is emulated. You walk Max directly, and the game chooses what
he can act on.

| Action | Gamepad | Keyboard |
|---|---|---|
| Walk (8 directions, sliding along walls as the mouse walk does) | left stick, d-pad | arrows |
| Run while walking (new) | R2, hold | Shift, hold |
| Act on the focused hotspot | A | E, Return, Space |
| Next / previous hotspot in reach | R1 / L1 | R / Q, Tab / Shift+Tab |
| Inventory ring | Y | I |
| Back, put away the held item, skip a line | B | Backspace, Escape |
| Show every hotspot | X or L2, hold | H, hold |
| Max says a random line (as in the original) | R3 (press the right stick) | T |
| Menu | Start | Escape |
| Quick save / quick load (slot 25) | | F5 / F9 |
| View: 4:3, wide, wide in HD (HD only with the HD pack) | Select (when let go) | F2 |
| Full screen | | F11, Alt+Return |
| Debug menu (only with `--debug`) | Select held, then Start | F1 |
| Walkthrough checklist | Select held, then Y | F3 |

On a PlayStation Vita, A, B, X and Y are Cross, Circle, Square and
Triangle, and L1 and R1 are L and R (Cross and Circle change places when
the system uses Circle to confirm). The Vita has no L2, R2, L3 and R3:

| Action | Vita | PS TV with a DualShock |
|---|---|---|
| Run while walking | R, held while walking | R2 |
| Show every hotspot | Square, held | Square or L2 |
| Max says a random line | L and R together | R3 |

While Max walks, R does not step to the next hotspot: walking gives up a
choice made with it anyway. The rear touch panel does nothing, because a
finger rests on it all the time.

The camera follows Max, as in the original. The debug menu's save and
load lines use a slot (left and right choose it; 25 is the quick
save's). Its "Autoplay this chapter" line plays the current chapter's
walkthrough steps from where the game is (a testing tool that writes a
log); choosing it again, Cancel or Escape stop it. The debug menu has a free
camera (WASD, the right stick and, when asked, the pointer at an edge);
walking brings back the follow camera.

The walkthrough checklist (docs/walkthrough.md) lists the steps of the
current chapter and ticks each one as the game does it. While it is open,
up and down scroll it, left and right show another chapter, and B,
Escape or its key again close it. It is a guide for every player, so it
needs no option; with `--debug` it also opens from the debug menu's last
line.

### How focus works

The scene data already holds everything needed: each hotspot is a polygon
(the "Game Polies" of the scene file) or an actor, with an action list to
run.

1. Every frame, the game collects what a click could use now: objects,
   then action areas, then actors, as `Scene_hitTest` (0x40EA50) tries
   them, each with a point on screen where a click hits it. While Max
   holds an item, only what takes items (action flag 8) is collected, as
   `Scene_hitTestScene` (0x40E8A0) does.
2. Each one gets a score: its distance to Max (the floor is drawn at
   half height, so up and down count twice), times a cost for where it
   lies from the way he faces: 1 straight ahead, 3 to the side, 5
   behind. So the stick held towards something focuses it, even when
   something else off to the side is nearer. A hotspot is in reach
   when any part of its box (an area's polygon, an object's or an
   actor's frame) lies within 260 pixels of his feet; those out of
   reach count only when none is in reach. While Max stands, the focus
   changes only when another hotspot is clearly better, so it does not
   flicker; while he walks, the best one takes it at once.
3. The hotspot in focus is drawn with the icon of the cursor the
   pointer would show over it (look, use, talk, grab, or the held
   item), without the pointer's arrow, and the button to press. Its
   outline (action areas) shows only with `--debug`.
4. A push into a wall or a desk (Max walks that way and stays in place)
   that starts while what lies that way is already in focus moves the
   focus on to the next hotspot beyond it, as the d-pad does with X
   held. A hotspot behind another one is reached so: in chapter 1's
   control tower, Max stands at the filing cabinet, pushes up (the
   cabinet), lets go and pushes up again (the key on top of it).
   R1 and L1 step through the others in reach, in screen order from
   left to right. A choice made with R1, L1 or a push stays until Max
   walks with the stick, the d-pad or the arrows (into a wall does not
   count), or walks away from where he was.
5. A does what a left click on the hotspot does: its script runs, and
   the script walks Max there.

With X held, every hotspot on screen is marked, Max stops, and the
d-pad moves the focus between them, so any of them can be reached from
where Max stands. Not yet: hotspots out of reach taking part from their
nearest walkable point.

The inventory ring: Y opens it (as a click on Max), the directions move
between the items, A takes one into Max's hand, B or Y puts the ring
away. B puts a held item away.

In a conversation, the d-pad moves between the keywords (the list
scrolls at its ends), A chooses one or cuts a line short, and B leaves,
as the right mouse button does. The keyword in focus is underlined.

Menus, the inventory ring, dialogue choices and puzzles use the d-pad or
stick to move between their elements and A to choose. Each puzzle gets a
layout of its own: for example, the pipes and the wheel puzzles move a
selection over their pieces instead of a pointer. In the VCR puzzle the
directions move between the buttons, the holes and the jacks (the
cursor, or the jack in hand, shows which), A presses or plugs, and B
leaves. In tic tac toe they move between the nine fields; at the lock,
between the three wheels' upper halves (A turns a wheel down a notch)
and lower halves (up a notch). In the pipes they move between the
pieces, the lever and the spiders that walk. At the wheel they move
between its two halves (A turns it right or left), the lever and the
button. On the boards they move between the letters left on the board
and, under it, the slots filled; when a letter is used the focus goes
to the nearest one left (any puzzle whose parts go away does the same).

The puzzles of the later chapters:

- The writings on the wall (chapter 7): the directions move the
  magnifying glass over a grid of places on the wall, close enough
  that every word is read whole; B leaves.
- The morgue door: the directions move between the valve, the lever's
  upper and lower half, the two small release levers, and the wheel's
  left and right half; A works the part in focus.
- The time machine: between the buttons above and below the five
  dials; A turns a dial a notch.
- The hive machine: between its five buttons (the focus follows them
  as they sway).
- The hive control: between the levers, the dial, the counters' and
  lamps' buttons and the big button.
- The fisherman: between the six panels (a lit one leaves the focus)
  and the button under them.
- The clock: between the twelve hours round its face.

Every part a click can reach, the pad can reach too: with SAN_DEBUG
and SAN_PUZZLE_CHECK set, a puzzle's start logs its parts and whether
the directions get to each of them.

### The menu

Escape or Start opens the menu (`Menu_show`), unless a cut scene runs;
Escape first cuts a line of speech short, as in the original. A click
chooses an icon or a line, as in the original. Without a pointer, the
directions move a highlight between the icons, and on a screen between
its lines (the "-" and "+" of a volume are left and right of each
other), A chooses, and B goes back: to the icons, from a Yes / No
question to its No, and from the icons to the game. The eye looks at
the line in focus.

A save's name is typed on the keyboard; Return saves it, Escape keeps
the old one, Backspace erases a letter. With a pad (new), an on-screen
keyboard shows over the list: the directions move over its keys (they
wrap), A types one, and its last row has Aa (case), Space, Erase and
Done (saves). X also erases a letter and B gives up. On a touch screen
it shows with larger keys: tap them, and Back or the Menu button gives
up. Typing on a keyboard hides it.

Text Options has a Movie View line (new): Original, Lines Doubled, Fit
or Fill, chosen in turn with a click or A (`--movie-view` and the debug
menu set it too). Settings' gamma level now brightens the scenes as
well as the menu, as in the original.

### The credits

The menu's Credits and the end credits scroll at the original's speed.
Not in the original, which leaves them on any key or click:

| Input | Effect |
|---|---|
| Down or right (stick, d-pad, arrows) | faster, up to 6 times, as far as the stick is pushed |
| Up or left | slower, then back up (no further than the start) |
| A, Enter or Space held | 4 times as fast while held |
| B, Escape, Start, a click, another key | leave the credits |

### Rumble

Planned for hits and other strong moments in the story. Hosts
that cannot do it ignore it.

## Changing the bindings

The original's keyboard settings screen (`Menu_update_keyboardconfig`,
`Config_isKeyAssigned`) chose six keys. Ours, Keyboard Config in the
menu, lists the twelve actions that have a key of their own: Up, Down,
Left, Right (walking follows them), Inventory, Hotspots, Previous and
Next Target, Remark, Quick Save, Quick Load and Screenshot. Choose one
and press a key; Escape (or B) leaves it as it was. A key another of
them has swaps the two. Return, Space, Escape, Backspace, the
modifiers and the other F keys stay fixed, so the menu can always be
worked. Restore Defaults brings the table above back. The keys are kept
in config.ini, section `[Keys]`, by name (`Inventory=I`).

The pad's buttons are fixed (the table above); the player switch of
chapter 9 is in the inventory ring.
