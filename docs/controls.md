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

The same as the original:

| Action | Mouse | Touch |
|---|---|---|
| Use, look, talk | left click | tap |
| Walk towards the pointer | right button, hold | (planned: hold) |
| Inventory ring | left click on Max, right click to close | tap Max |
| Scroll the scene | pointer at the edge | drag (planned) |
| Show every hotspot (new) | middle click, hold | (planned: long press) |

## Direct mode (gamepad, keyboard)

No pointer is emulated. You walk Max directly, and the game chooses what
he can act on.

| Action | Gamepad | Keyboard |
|---|---|---|
| Walk (8 directions, sliding along walls as the mouse walk does) | left stick, d-pad | arrows |
| Act on the focused hotspot | A | E, Return, Space |
| Next / previous hotspot in reach | R1 / L1 | R / Q, Tab / Shift+Tab |
| Inventory ring | Y | I |
| Back, put away the held item, skip a line | B | Backspace, Escape |
| Show every hotspot | X or L2, hold | H, hold |
| Look around (pan the camera; walking brings it back) | right stick | WASD |
| Menu | Start | Escape |
| Wide / 4:3 with bars | Select (for now) | F2 |
| Full screen | | F11, Alt+Return |

### How focus works

The scene data already holds everything needed: each hotspot is a polygon
(the "Game Polies" of the scene file) or an actor, with an action list to
run.

1. Every frame, the game collects the hotspots that are enabled and
   visible, using the original hit test rules (`Scene_hitTest` and the
   functions it calls: `Scene_hitTestActionArea`, `Scene_hitTestObject`,
   `Scene_hitTestActor`, `Scene_hitTestPlayer`).
2. Each one gets a score from its distance to Max and from how well it
   lines up with the direction Max faces or walks. Hotspots that are
   further than a set reach are not counted, unless no other hotspot is
   in reach.
3. The best one has the focus. It is drawn with an outline, with the icon
   that the cursor would show (look, use, talk, grab) and the button to
   press.
4. R1 and L1 step through the others in reach, in screen order from left
   to right. A choice that you make with R1 or L1 stays until Max moves
   away from it.
5. A pressed on a hotspot does what a click on it does: Max walks there
   and the action runs.

Some hotspots cannot be reached on foot: things on walls and ceilings,
distant scenery, exits at the edge of the screen.
They take part in focus with their nearest walkable point as their
position, so stepping close to them works. With X held, every hotspot on
screen is marked, and the d-pad moves between them without walking, so
you can reach any of them from where you stand.

Menus, the inventory ring, dialogue choices and puzzles use the d-pad or
stick to move between their elements and A to choose. Each puzzle gets a
layout of its own: for example, the pipes and the wheel puzzles move a
selection over their pieces instead of a pointer.

### Rumble

Planned for hits and other strong moments in the story. Hosts
that cannot do it ignore it.

## Changing the bindings

The original had a keyboard settings screen (`Menu_update_keyboardconfig`,
`Config_isKeyAssigned`). It will be reimplemented and extended to the
gamepad. Until then, the bindings are in `src/input.c`.
