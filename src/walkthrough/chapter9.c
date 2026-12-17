/*
 * walkthrough/chapter9.c - chapter 9, the gauntlet and Morgan's last
 * game: the maze (SCN.016), the gauntlet (SCN.013) and the last game
 * (SCN.017). See docs/walkthrough.md.
 */

#include "../walkthrough_int.h"

enum {
    SCENE_MAZE = 16,
    SCENE_GAUNTLET = 13,
    SCENE_LAST_GAME = 17
};

/* The maze (SCN.016). Olmec walks three levels, each an "only while"
 * of flags 581 (the top), 604 (the second) and 606 (the bottom) that the
 * stairs' scripts set. */
enum {
    FLAG_LEVEL_BOTTOM = 606,
    FLAG_LEVEL_SECOND = 604,
    FLAG_BUTTON_LEFT = 747,     /* scripts 55 and 57 toggle them; 1952 then */
    FLAG_BUTTON_RIGHT = 749,
    FLAG_BRIDGE = 865,          /* script 54: the bridge up */
    FLAG_WEIGHT_UP = 742,       /* script 1 sets it, the statue's arm (53) drops it */
    FLAG_LEVER_ROOM = 714,      /* script 34, walked into area 1901 */
    FLAG_GATE_OPEN = 800,       /* the lever (scripts 98, 100) */
    FLAG_GATE_LOCKED = 814,     /* the lock (script 101) */
    FLAG_IN_HEAD = 1147,        /* script 31, walked into area 1897 */
    FLAG_MASK_TAKEN = 784       /* script 99, before the movie and scene 13 */
};

enum {
    AREA_BUTTON_LEFT = 1960,
    AREA_BUTTON_RIGHT = 1962,
    AREA_CONTROL_PANEL = 1952,  /* "Temp Control Panel", lit with both buttons */
    AREA_STATUE_ARM = 1951,     /* "Temp ALEVER" */
    AREA_GATE_LEVER = 2697,
    OBJECT_GATE_LOCK = 2550,    /* "lock in open position" */
    OBJECT_MASK = 2524          /* "Mask Barrier": a remark, then the mask */
};

/* The stairs (SCN.016 scripts 7 .. 29, 66): each "stairs" area. */
enum {
    STAIRS_LEVER_ROOM = 1708,   /* down from the top level's far end */
    STAIRS_LOCK_DOWN = 1714,
    STAIRS_LEVER_UP = 1716,
    STAIRS_FIRST_DOWN = 1721,
    STAIRS_SECOND_DOWN = 1723,
    STAIRS_PANEL_UP = 1732,
    STAIRS_STATUE_UP = 1748
};

/* The energy traps flash in turn while a script loops (SCN.016 scripts 3
 * and 93; Spec_chapter12 sends Olmec back to the start when one flashes
 * on him). The three below the start fire 2482, 2481, 2477 (areas 2014
 * .. 2016), so a walk that starts as the last one fires passes each
 * before it fires again; the four on the top level fire 2476 .. 2473
 * (areas 2020 .. 2017), the way he walks, so a walk that starts as the
 * third one stops keeps ahead of them. */
enum {
    TRAP_LAST_BELOW_START = 2477,
    TRAP_THIRD_TOP = 2474
};

/* Where the walks go. */
enum {
    TRAPS_BELOW_START_X = 655, TRAPS_BELOW_START_Y = 603,
    TRAPS_TOP_X = 474, TRAPS_TOP_Y = 466,
    LEVER_ROOM_IN_X = 314, LEVER_ROOM_IN_Y = 571,   /* area 1901 */
    GATE_X = 600, GATE_Y = 440,
    HEAD_IN_X = 690, HEAD_IN_Y = 434                /* area 1897 */
};

static const struct wt_step s_steps[] = {
    /* The maze (SCN.016). */
    { "Past the three traps, down two flights of stairs", WT_REQUIRED,
      { FLAG(FLAG_LEVEL_BOTTOM), FLAG(FLAG_BUTTON_LEFT), FLAG(FLAG_BRIDGE) },
      { WALK(TRAPS_BELOW_START_X, TRAPS_BELOW_START_Y), WHEN_SHOWN(TRAP_LAST_BELOW_START),
        TAKE_STAIRS(STAIRS_FIRST_DOWN), TAKE_STAIRS(STAIRS_SECOND_DOWN) } },
    { "Up the short stairs, press the panel's left button", WT_REQUIRED,
      { FLAG(FLAG_BUTTON_LEFT), FLAG(FLAG_BRIDGE) },
      { TAKE_STAIRS(STAIRS_PANEL_UP), USE_AREA(AREA_BUTTON_LEFT) } },
    { "Press the right button", WT_REQUIRED,
      { FLAG(FLAG_BUTTON_RIGHT), FLAG(FLAG_BRIDGE) },
      { USE_AREA(AREA_BUTTON_RIGHT) } },
    { "Press the lit button: a bridge rises", WT_REQUIRED,
      { FLAG(FLAG_BRIDGE) },
      { USE_AREA(AREA_CONTROL_PANEL) } },
    { "Up the stairs, pull the little statue's arm", WT_REQUIRED,
      { FLAG_CLEAR(FLAG_WEIGHT_UP), FLAG(FLAG_GATE_LOCKED) },
      { TAKE_STAIRS(STAIRS_STATUE_UP), USE_AREA(AREA_STATUE_ARM) } },
    { "Past the start and four traps, down to the lever room", WT_REQUIRED,
      { FLAG(FLAG_LEVER_ROOM), FLAG(FLAG_GATE_OPEN) },
      { WALK(TRAPS_TOP_X, TRAPS_TOP_Y), WHEN_HIDDEN(TRAP_THIRD_TOP), TAKE_STAIRS(STAIRS_LEVER_ROOM),
        WALK(LEVER_ROOM_IN_X, LEVER_ROOM_IN_Y) } },
    { "Pull the lever: the gate opens", WT_REQUIRED,
      { FLAG(FLAG_GATE_OPEN) },
      { USE_AREA(AREA_GATE_LEVER) } },
    { "Up and down the stairs to the gate's lock", WT_REQUIRED,
      { FLAG(FLAG_LEVEL_SECOND), FLAG(FLAG_GATE_LOCKED) },
      { TAKE_STAIRS(STAIRS_LEVER_UP), TAKE_STAIRS(STAIRS_LOCK_DOWN) } },
    { "Lock the gate open", WT_REQUIRED,
      { FLAG(FLAG_GATE_LOCKED) },
      { USE_OBJECT(OBJECT_GATE_LOCK) } },
    { "Through the gate into the fire head", WT_REQUIRED,
      { FLAG(FLAG_IN_HEAD), FLAG(FLAG_MASK_TAKEN) },
      { WALK(GATE_X, GATE_Y), WALK(HEAD_IN_X, HEAD_IN_Y) } },
    { "Take the mask", WT_REQUIRED,
      { FLAG(FLAG_MASK_TAKEN) },
      { USE_OBJECT(OBJECT_MASK) } }
};

static const struct wt_link s_links[] = {
    { 1708, 178, 324, 216, 621 },
    { 1711, 183, 630, 197, 313 },
    { 1712, 875, 495, 994, 677 },
    { 1713, 255, 217, 405, 523 },
    { 1714, 306, 178, 404, 332 },
    { 1715, 400, 327, 285, 176 },
    { 1716, 409, 504, 246, 196 },
    { 1717, 983, 333, 1095, 180 },
    { 1718, 1072, 177, 965, 336 },
    { 1719, 966, 648, 905, 465 },
    { 1721, 316, 683, 220, 820 },
    { 1722, 238, 809, 320, 667 },
    { 1723, 284, 852, 186, 1016 },
    { 1725, 202, 1000, 259, 846 },
    { 1732, 615, 1008, 714, 832 },
    { 1733, 704, 853, 593, 1013 },
    { 1735, 1161, 382, 1038, 683 },
    { 1736, 1175, 379, 1262, 528 },
    { 1738, 1264, 525, 1163, 371 },
    { 1741, 1016, 673, 1163, 371 },
    { 1744, 1160, 1030, 1218, 858 },
    { 1746, 1240, 888, 1125, 1030 },
    { 1748, 940, 835, 864, 694 },
    { 1750, 866, 704, 948, 847 }
};

const struct wt_chapter g_wt_chapter9 = {
    9, "The Gauntlet and Morgan's Last Game", SCENE_MAZE, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
