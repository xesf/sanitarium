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

/* The gauntlet (SCN.013). Sarah, Grimwall and Olmec (actors 1 .. 3) take
 * turns: using the doll, the comic or the statue (items 1 .. 3) queues
 * area 2206, 2207 or 2208's script, which makes him the player unless
 * flag 1044 holds (on the vine, in a crawl). Only Olmec walks the vines
 * (scripts 3, 66, 67, 73, 80, 81 send the others back); only Sarah
 * crawls to and from the floor panels (61, 62) and goes into the pipe
 * (54); Grimwall rings the bell (32), climbs the big head (116) and works
 * the hive's machine (53) and grate (52). */
enum {
    ITEM_SARAH = 1,             /* the doll */
    ITEM_GRIMWALL = 2,          /* the comic */
    ITEM_OLMEC = 3,             /* the statue */
    ITEM_ANGEL_HEAD = 4,        /* script 31 */
    ITEM_WING_LEFT = 5,         /* object 2993, inside the clown (script 133) */
    ITEM_WING_RIGHT = 6,        /* script 47 */
    ITEM_TORSO = 7,             /* object 2733 (script 128) */
    ITEM_PINCERS = 8,           /* object 2689 (script 129) */
    ITEM_SKULL = 10             /* script 30 */
};

enum {
    FLAG_SARAH = 635,           /* which of them is the player (chapters/chapter9.c) */
    FLAG_GRIMWALL = 636,
    FLAG_OLMEC = 637,
    FLAG_GHOST = 658,           /* script 17: the gravestones show the ghost */
    FLAG_PUMPKINS_LIT = 673,    /* script 13, walked into the patch */
    FLAG_PUMPKINS_DONE = 674,   /* the right order (scripts 24 .. 29) */
    FLAG_CRYPT_OPEN = 679,      /* script 127 */
    FLAG_BELL_RUNG = 718,       /* script 32 */
    FLAG_TORSO_DOWN = 579,      /* script 54, into the pipe after the rope */
    FLAG_ON_BIG_HEAD = 787,     /* script 116 */
    FLAG_BODIES_DOWN = 847,     /* scripts 107 .. 123, all six (776 .. 781) */
    FLAG_HOLE_D = 890,          /* script 51 */
    FLAG_GRATE_OFF = 913,       /* script 52, Grimwall */
    FLAG_OUTSIDE = 915,         /* script 52, Sarah down the grate */
    FLAG_ROPE_CUT = 924,        /* script 57 */
    FLAG_TORSO_SET = 927,       /* script 59 */
    FLAG_LEFT_WING_SET = 928,   /* script 60, with 929 and 930 */
    FLAG_RIGHT_WING_SET = 929,
    FLAG_HEAD_SET = 930,
    FLAG_GAUNTLET_BRIDGE = 948, /* script 60, the angel whole */
    FLAG_MACHINE_ON = 1025,     /* script 53 */
    FLAG_PANELS_DONE = 1053,    /* script 45, the fifth panel in order */
    FLAG_TEETH_DONE = 1084,     /* script 34, the fourth tooth in order */
    FLAG_CRYPT_UP = 1113        /* script 125, the skull given */
};

enum {
    AREA_PUMPKIN1 = 1818,       /* scripts 24 .. 29 */
    AREA_PUMPKIN2 = 1819,
    AREA_PUMPKIN3 = 1820,
    AREA_PUMPKIN4 = 1821,
    AREA_PUMPKIN5 = 1822,
    AREA_PUMPKIN6 = 1823,
    AREA_SKULL = 1849,
    AREA_GRAVESTONE = 1808,     /* "Jeddah" */
    AREA_ANGEL_HEAD = 1877,
    AREA_CLOWN_HAND = 1266,
    AREA_STRENGTH_TEST = 1904,
    AREA_TOOTH_RED = 1924,
    AREA_TOOTH_YELLOW = 1936,
    AREA_TOOTH_GREEN = 1935,
    AREA_TOOTH_BLUE = 1927,
    AREA_CLOWN_NOSE = 1943,
    AREA_CLOWN_EAR = 1947,
    AREA_PANELS_WALK = 2386,
    AREA_PANEL1 = 1963,         /* "button 1" .. "button 5" */
    AREA_PANEL2 = 1964,
    AREA_PANEL3 = 1965,
    AREA_PANEL4 = 1966,
    AREA_PANEL5 = 1967,
    AREA_WING_RIGHT = 2136,     /* "angel wing click" */
    AREA_TO_WEB = 1279,         /* "to web walk", where Sarah's crawl back ends */
    AREA_MACHINE = 2149,
    AREA_HOLE_D = 2145,
    AREA_GRATE = 2148,
    AREA_ROPE = 2161,
    AREA_PIPE = 2151,
    AREA_TORSO_PLACER = 2176,   /* script 59 */
    AREA_ANGEL_PLACER = 2181,   /* script 60, once the torso is set */
    OBJECT_GHOST = 1963,        /* "Ghost statquo" */
    OBJECT_CRYPT = 2250,        /* "Coffin rises": a remark, then Grimwall opens it */
    OBJECT_WING_LEFT = 2993,    /* "left wing barrier" */
    OBJECT_BIG_HEAD = 1978,
    OBJECT_BODY1 = 2514,        /* "body slides 1" .. "body 6" */
    OBJECT_BODY2 = 2515,
    OBJECT_BODY3 = 2516,
    OBJECT_BODY4 = 2517,
    OBJECT_BODY5 = 2518,
    OBJECT_BODY6 = 2519,
    OBJECT_PINCERS = 2689,      /* "hole pincer" */
    OBJECT_TORSO = 2733         /* "torso on ground" */
};

/* The last game (SCN.017). Scene script 1 shows three patterns in turn
 * (50, 50 and 80 frames), each with its area script making only its lit
 * tiles walkable; Spec_chapter13 sends Max back to the start when a
 * pattern shows while he stands on one of its dark tiles. An orb's tile
 * is walkable only in the third pattern of its round. The orbs' tiles
 * are taken as stairs: their scripts walk Max themselves and give up if
 * he is still walking. */
enum {
    FLAG_OLMEC_ORB = 952,       /* script 4 (it sets 978: the second round) */
    FLAG_GRIMWALL_ORB = 951,    /* script 3 (977: the third round) */
    FLAG_FINISHED = 901,        /* script 5: movie 46, then the menu's end credits */
    AREA_OLMEC_ORB = 2219,      /* "Break Ball Pattern 1" */
    AREA_GRIMWALL_ORB = 2218,
    AREA_SARAH_ORB = 2220,
    PATTERN1 = 2876,            /* the patterns' objects, rounds 1 .. 3 */
    PATTERN2 = 2877,
    PATTERN3 = 2878,
    PATTERN4 = 2892,
    PATTERN5 = 2893,
    PATTERN6 = 2894,
    PATTERN7 = 2895,
    PATTERN8 = 2896,
    PATTERN9 = 2897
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
      { USE_OBJECT(OBJECT_MASK) } },

    /* The gauntlet (SCN.013). A change of player puts the new one where
     * the last one stood. */
    { "Become Olmec (the statue)", WT_REQUIRED,
      { FLAG(FLAG_OLMEC), FLAG(FLAG_PUMPKINS_DONE) },
      { WAIT(200), USE_ITEM(ITEM_OLMEC) } },
    { "Walk into the pumpkin patch: the pumpkins light up", WT_REQUIRED,
      { FLAG(FLAG_PUMPKINS_LIT), FLAG(FLAG_PUMPKINS_DONE) },
      { WALK(560, 300) } },
    { "Press the pumpkins in the order they lit", WT_REQUIRED,
      { FLAG(FLAG_PUMPKINS_DONE) },
      { USE_AREA(AREA_PUMPKIN5), USE_AREA(AREA_PUMPKIN3), USE_AREA(AREA_PUMPKIN4), USE_AREA(AREA_PUMPKIN1), USE_AREA(AREA_PUMPKIN2), USE_AREA(AREA_PUMPKIN6) } },
    { "Take the skull", WT_REQUIRED,
      { HAS_ITEM(ITEM_SKULL), FLAG(FLAG_CRYPT_UP) },
      { USE_AREA(AREA_SKULL) } },
    { "Back to the graveyard; become Grimwall (the comic)", WT_REQUIRED,
      { FLAG(FLAG_GRIMWALL), FLAG(FLAG_CRYPT_UP) },
      { WALK(380, 405), USE_ITEM(ITEM_GRIMWALL) } },
    { "Look at the gravestones until the ghost shows", WT_REQUIRED,
      { FLAG(FLAG_GHOST), FLAG(FLAG_CRYPT_UP) },
      { USE_AREA(AREA_GRAVESTONE) } },
    { "Give the skull to the ghost: a crypt rises", WT_REQUIRED,
      { FLAG(FLAG_CRYPT_UP) },
      { ITEM_ON_OBJECT(ITEM_SKULL, OBJECT_GHOST) } },
    { "Open the crypt", WT_REQUIRED,
      { FLAG(FLAG_CRYPT_OPEN), HAS_ITEM(ITEM_ANGEL_HEAD), FLAG(FLAG_HEAD_SET) },
      { USE_OBJECT(OBJECT_CRYPT) } },
    { "Take the angel's head", WT_REQUIRED,
      { HAS_ITEM(ITEM_ANGEL_HEAD), FLAG(FLAG_HEAD_SET) },
      { USE_AREA(AREA_ANGEL_HEAD) } },
    { "Become Olmec, the only one who takes the narrow path down", WT_REQUIRED,
      { FLAG(FLAG_OLMEC), FLAG(FLAG_BELL_RUNG) },
      { USE_ITEM(ITEM_OLMEC) } },
    { "Down to the strength test", WT_REQUIRED,
      { PLAYER_IN(AREA_CLOWN_HAND), FLAG(FLAG_BELL_RUNG) },
      { WALK(534, 612) } },
    { "Become Grimwall; ring the strength test's bell", WT_REQUIRED,
      { FLAG(FLAG_BELL_RUNG) },
      { USE_ITEM(ITEM_GRIMWALL), USE_AREA(AREA_STRENGTH_TEST) } },
    { "Become Olmec", WT_REQUIRED,
      { FLAG(FLAG_OLMEC), FLAG(FLAG_TEETH_DONE) },
      { USE_ITEM(ITEM_OLMEC) } },
    { "Press the clown's teeth: red, yellow, green, blue", WT_REQUIRED,
      { FLAG(FLAG_TEETH_DONE) },
      { USE_AREA(AREA_TOOTH_RED), USE_AREA(AREA_TOOTH_YELLOW), USE_AREA(AREA_TOOTH_GREEN), USE_AREA(AREA_TOOTH_BLUE) } },
    { "Become Sarah (the doll)", WT_REQUIRED,
      { FLAG(FLAG_SARAH), HAS_ITEM(ITEM_WING_LEFT), FLAG(FLAG_LEFT_WING_SET) },
      { USE_ITEM(ITEM_SARAH) } },
    { "Climb into the clown's nose", WT_REQUIRED,
      { PLAYER_AT(144, 731), HAS_ITEM(ITEM_WING_LEFT), FLAG(FLAG_LEFT_WING_SET) },
      { USE_AREA(AREA_CLOWN_NOSE) } },
    { "Take the angel's wing inside the clown", WT_REQUIRED,
      { HAS_ITEM(ITEM_WING_LEFT), FLAG(FLAG_LEFT_WING_SET) },
      { USE_OBJECT(OBJECT_WING_LEFT) } },
    { "Out through the clown's ear", WT_REQUIRED,
      { PLAYER_AT(444, 854), FLAG(FLAG_PANELS_DONE) },
      { USE_AREA(AREA_CLOWN_EAR) } },
    { "Up the stairs; Sarah crawls through to the floor panels", WT_REQUIRED,
      { PLAYER_IN(AREA_PANELS_WALK), FLAG(FLAG_PANELS_DONE) },
      { WALK(1305, 404) } },
    { "Become Olmec; press the floor panels 2, 5, 3, 1, 4", WT_REQUIRED,
      { FLAG(FLAG_PANELS_DONE) },
      { USE_ITEM(ITEM_OLMEC), USE_AREA(AREA_PANEL2), USE_AREA(AREA_PANEL5), USE_AREA(AREA_PANEL3), USE_AREA(AREA_PANEL1), USE_AREA(AREA_PANEL4) } },
    { "Become Grimwall; climb the big head", WT_REQUIRED,
      { FLAG(FLAG_ON_BIG_HEAD) },
      { USE_ITEM(ITEM_GRIMWALL), USE_OBJECT(OBJECT_BIG_HEAD) } },
    { "Pull the six bodies down", WT_REQUIRED,
      { FLAG(FLAG_BODIES_DOWN) },
      { USE_OBJECT(OBJECT_BODY1), USE_OBJECT(OBJECT_BODY2), USE_OBJECT(OBJECT_BODY3), USE_OBJECT(OBJECT_BODY4), USE_OBJECT(OBJECT_BODY5), USE_OBJECT(OBJECT_BODY6) } },
    { "Take the angel's wing from the crystal", WT_REQUIRED,
      { HAS_ITEM(ITEM_WING_RIGHT), FLAG(FLAG_RIGHT_WING_SET) },
      { USE_AREA(AREA_WING_RIGHT) } },
    { "Become Sarah; crawl back", WT_REQUIRED,
      { PLAYER_IN(AREA_TO_WEB), FLAG(FLAG_MACHINE_ON) },
      { USE_ITEM(ITEM_SARAH), WALK(1189, 468) } },
    { "Into the hive; become Grimwall, start the machine", WT_REQUIRED,
      { FLAG(FLAG_MACHINE_ON) },
      { WALK(1450, 820), WALK(1500, 700), USE_ITEM(ITEM_GRIMWALL), USE_AREA(AREA_MACHINE) } },
    { "Reach into the fourth hole", WT_REQUIRED,
      { FLAG(FLAG_HOLE_D) },
      { USE_AREA(AREA_HOLE_D) } },
    { "Take the pincers from it", WT_REQUIRED,
      { HAS_ITEM(ITEM_PINCERS), FLAG(FLAG_ROPE_CUT) },
      { USE_OBJECT(OBJECT_PINCERS) } },
    { "Pull the grate off", WT_REQUIRED,
      { FLAG(FLAG_GRATE_OFF) },
      { USE_AREA(AREA_GRATE) } },
    { "Become Sarah; down the grate and out", WT_REQUIRED,
      { FLAG(FLAG_OUTSIDE), FLAG(FLAG_ROPE_CUT) },
      { USE_ITEM(ITEM_SARAH), USE_AREA(AREA_GRATE) } },
    { "Become Olmec, the climber; up the vine; cut the rope with the pincers", WT_REQUIRED,
      { FLAG(FLAG_ROPE_CUT) },
      { USE_ITEM(ITEM_OLMEC), WALK(1730, 735), WALK(1738, 596), WALK(1695, 508), WALK(1600, 500), ITEM_ON_AREA(ITEM_PINCERS, AREA_ROPE) } },
    { "Down the vine; become Sarah, into the pipe", WT_REQUIRED,
      { FLAG(FLAG_TORSO_DOWN), HAS_ITEM(ITEM_TORSO), FLAG(FLAG_TORSO_SET) },
      { WALK(1683, 758), USE_ITEM(ITEM_SARAH), USE_AREA(AREA_PIPE) } },
    { "Take the angel's torso", WT_REQUIRED,
      { HAS_ITEM(ITEM_TORSO), FLAG(FLAG_TORSO_SET) },
      { USE_OBJECT(OBJECT_TORSO) } },
    { "Out of the hive; set the torso on the angel", WT_REQUIRED,
      { FLAG(FLAG_TORSO_SET) },
      { WALK(1423, 829), ITEM_ON_AREA(ITEM_TORSO, AREA_TORSO_PLACER) } },
    { "Give the angel its head", WT_REQUIRED,
      { FLAG(FLAG_HEAD_SET) },
      { ITEM_ON_AREA(ITEM_ANGEL_HEAD, AREA_ANGEL_PLACER) } },
    { "Give the angel its wings: a bridge forms", WT_REQUIRED,
      { FLAG(FLAG_GAUNTLET_BRIDGE) },
      { ITEM_ON_AREA(ITEM_WING_LEFT, AREA_ANGEL_PLACER), ITEM_ON_AREA(ITEM_WING_RIGHT, AREA_ANGEL_PLACER) } },
    { "Over the bridge, out of the gauntlet", WT_REQUIRED,
      { SCENE_PAST(SCENE_GAUNTLET) },
      { WALK(1090, 175) } },

    /* Morgan's last game (SCN.017): each walk starts as a pattern shows
     * and ends on a tile the next pattern keeps lit (see above). */
    { "Break Olmec's orb: on the floor's lit tiles, as each pattern comes", WT_REQUIRED,
      { FLAG(FLAG_OLMEC_ORB) },
      { WHEN_SHOWN(PATTERN1), WALK(273, 319), WHEN_SHOWN(PATTERN2), WALK(200, 334),
        WHEN_SHOWN(PATTERN3), TAKE_STAIRS(AREA_OLMEC_ORB) } },
    { "Break Grimwall's orb", WT_REQUIRED,
      { FLAG(FLAG_GRIMWALL_ORB) },
      { WHEN_SHOWN(PATTERN4), WALK(175, 318), WHEN_SHOWN(PATTERN5), WALK(223, 291),
        WHEN_SHOWN(PATTERN6), TAKE_STAIRS(AREA_GRIMWALL_ORB) } },
    { "Break Sarah's orb: the end", WT_REQUIRED,
      { FLAG(FLAG_FINISHED) },
      { WHEN_SHOWN(PATTERN7), WALK(168, 291), WHEN_SHOWN(PATTERN8), WALK(223, 348),
        WHEN_SHOWN(PATTERN9), TAKE_STAIRS(AREA_SARAH_ORB) } },
    { "The end: the last movie, then the credits", WT_REQUIRED,
      { MENU_SHOWN },
      { WAIT(1) } }
};

/* Stairs and the like: the area, where he steps in, where he comes out. */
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
    { 1750, 866, 704, 948, 847 },
    /* the gauntlet: stairs, and Sarah's crawl to and from the floor panels */
    { 1308, 1096, 699, 1063, 517 },
    { 1309, 1075, 535, 1106, 722 },
    { 1957, 1061, 422, 962, 308 },
    { 1959, 978, 308, 1067, 426 },
    { 2204, 1215, 459, 1305, 404 },
    { 2205, 1298, 407, 1189, 468 },
    /* the last game: the orbs' tiles, stepped on as stairs (a walk that
     * ends inside makes their scripts' own walk fail) */
    { 2219, 170, 261, 178, 262 },
    { 2218, 219, 233, 222, 232 },
    { 2220, 120, 289, 124, 293 }
};

const struct wt_chapter g_wt_chapter9 = {
    9, "The Gauntlet and Morgan's Last Game", SCENE_MAZE, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
