/*
 * walkthrough/chapter7.c - chapter 7, the morgue and cemetery (SCN.011).
 *
 * Checked in SCN.011's 115 scripts (the decomp/scripts dump; its
 * JMP_ISSET / JMP_NOTSET names are wrong: "select" 0 jumps when the flag
 * is set; a jump lands on a RETURN and goes on after it) and the action
 * areas' game flags:
 * - 1 Max wakes in drawer 8 of the freezer.
 * - 19, walked into (area 1038, while flag 408 is clear): the dead woman
 *   on the table, encounter 15 (flag 408).
 * - 13 the freezer's door (area 1010): a remark, then puzzle 11 (the
 *   morgue door); both bolts drawn set flag 608, the door opens and
 *   script 111 walks Max into the hall and shuts it (flag 1134).
 * - 110 the door from the hall (area 2631, with 1134): opens it once the
 *   furnace burns (flag 423), else a remark.
 * - 11 the study's doorway (area 1006): the first time, movie 39 (flag
 *   1010).
 * - 52, 32, 22: the urn (area 1220, item 4, flag 474), the matches (area
 *   1079, item 7, flag 477) and the iron bust (area 1052, item 2, flag
 *   414). 24 the bust thrown at the wall (area 1056): 416 and 418 (it
 *   lies on the table again); 23 takes it back (area 1055); 25 the
 *   second throw (area 1057) breaks the wall, 417.
 * - 26 over the wood (area 1217) into the courtyard, flag 475; 51 back
 *   (area 1219).
 * - 56 the u-joint (area 1254: item 1, flag 489); 57 the valve (area
 *   1255) turns the gas on and off (flag 491).
 * - 38 the toolbox (area 1087): the wrench (item 8, flag 1120); 46 the
 *   wrench on the pipes (area 1046): flag 410; 59 the u-joint between
 *   them (area 1049): 411.
 * - 60 the furnace's controls (area 1259): with the gas (491) it lights,
 *   424; with the pipes joined (411) the freezer warms, 423, which opens
 *   the drawers (scripts 63 .. 90).
 * - 20 the top right drawer (area 1041): Arthur (405); 29 (area 1073)
 *   talks, encounter 16.
 * - 41 the furnace's door (area 1062): open, 421; 27 the body (area
 *   1061) goes in and burns, 420, 744 and 683; opened again, the eye
 *   shows (745). 66 (area 1242): with nothing in hand the glass eye
 *   (item 3); with the urn, the ashes (item 5, objects 2288 and 2289
 *   gone).
 * - 67 drawer 7 opens (area 1853, flag 399); 69 with the matches Max
 *   climbs in (area 1855): the writings (puzzle 9) by match light, then
 *   the items open for a choice (flag 1021, chapter7.c): the eye (item 3)
 *   runs area 2447's script 102, the writings through the eye, flag 481;
 *   101 climbs out.
 * - 44 the gardener's tombstone (area 1092): the ashes (item 5) on it,
 *   425; looked at then, its name, 486.
 * - 54 the tree (area 1246, with 481): encounter 17; when it lets him by
 *   (483) it walks off, 482. 58 the prism behind it (area 1256): item 6,
 *   flag 492. 94 the prism in the beam (area 1243): the temple opens,
 *   478.
 * - 5 the temple's doorway (area 987, with 478) lights it (flags 378,
 *   30); 4 inside (area 986, with 30): Morgan leaves, 991.
 * - 49 the telephone (area 1101): a line; the script returns before its
 *   SHOW_CURSOR. Object 1261 (the globe, shown with flag 380) gives the
 *   player back when flag 1009's line ends (chapter7.c).
 * - 62 the Aztec calendar (area 1781): puzzle 13, the time machine; set,
 *   flag 925 and scene 12.
 */

#include "../walkthrough_int.h"

enum {
    ITEM_UJOINT = 1,
    ITEM_BUST = 2,
    ITEM_EYE = 3,
    ITEM_URN = 4,
    ITEM_ASHES = 5,
    ITEM_PRISM = 6,
    ITEM_MATCHES = 7,
    ITEM_WRENCH = 8
};

enum {
    AREA_DEAD_WOMAN = 1038,
    AREA_FREEZER_DOOR = 1010,
    AREA_HALL_DOOR = 2631,
    AREA_URN = 1220,
    AREA_MATCHES = 1079,
    AREA_BUST = 1052,
    AREA_THROW = 1056,
    AREA_BUST_AGAIN = 1055,
    AREA_THROW_BREAK = 1057,
    AREA_WOOD = 1217,
    AREA_WOOD_BACK = 1219,
    AREA_UJOINT = 1254,
    AREA_VALVE = 1255,
    AREA_TOOLBOX = 1087,
    AREA_PIPES = 1046,
    AREA_JOIN_PIPES = 1049,
    AREA_FURNACE_CONTROLS = 1259,
    AREA_ARTHUR_DRAWER = 1041,
    AREA_ARTHUR = 1073,
    AREA_FURNACE_DOOR = 1062,
    AREA_BODY = 1061,
    AREA_ASHES = 1242,
    AREA_DRAWER_7 = 1853,
    AREA_INTO_DRAWER_7 = 1855,
    AREA_TOMBSTONE = 1092,
    AREA_TREE = 1246,
    AREA_PRISM = 1256,
    AREA_BEAM = 1243,
    AREA_PHONE = 1101,
    AREA_CALENDAR = 1781
};

enum {
    FLAG_DEAD_WOMAN = 408,
    FLAG_DOOR_OPEN = 608,
    FLAG_HALL_DOOR_OPEN = 607,
    FLAG_STUDY_SEEN = 1010,
    FLAG_URN = 474,
    FLAG_MATCHES = 477,
    FLAG_BUST = 414,
    FLAG_WALL_CRACKED = 416,
    FLAG_WALL_BROKEN = 417,
    FLAG_COURTYARD = 475,
    FLAG_UJOINT = 489,
    FLAG_GAS = 491,
    FLAG_WRENCH = 1120,
    FLAG_PIPES_OFF = 410,
    FLAG_PIPES_JOINED = 411,
    FLAG_FURNACE_LIT = 424,
    FLAG_FREEZER_WARM = 423,
    FLAG_ARTHUR = 405,
    FLAG_FURNACE_OPEN = 421,
    FLAG_BODY_BURNT = 420,
    FLAG_EYE_SHOWN = 745,
    FLAG_DRAWER_7 = 399,
    FLAG_WRITING_READ = 481,
    FLAG_ASHES_POURED = 425,
    FLAG_NAME_READ = 486,
    FLAG_TREE_MOVED = 482,
    FLAG_PRISM = 492,
    FLAG_TEMPLE_OPEN = 478,
    FLAG_MORGAN_GONE = 991,
    FLAG_PHONE_LINE = 1009,     /* object 1261 gives the player back after it */
    OBJECT_ASHES = 2288,        /* "Oven Opening With Ashes" */
    ENCOUNTER_DEAD_WOMAN = 15,
    ENCOUNTER_ARTHUR = 16,
    ENCOUNTER_TREE = 17
};

/* Puzzle 11's parts (src/puzzles/morguedoor.c): the valve winds the
 * right gear (three turns wind it), the lever's upper or lower half lets
 * it turn the upper or lower bolt's gear a step, three steps a bolt; the
 * wheel turned left draws both bolts. */
enum {
    DOOR_VALVE = 0,
    DOOR_LEVER_UP = 1,
    DOOR_LEVER_DOWN = 2,
    DOOR_WHEEL_LEFT = 4,
    VALVE_TURNS = 3
};

/* Puzzle 9's parts (src/puzzles/writings.c): places for the eye over the
 * wall, a grid of 6 x 6 from the top left; a press there does nothing,
 * the eye only looks. */
enum {
    WALL_TOP_LEFT = 0,
    WALL_MIDDLE = 14,
    WALL_LOW_RIGHT = 23,
    WALL_BOTTOM = 32
};

/* Puzzle 13's parts (src/puzzles/timemachine.c): dial n's button above
 * (2n, back a notch) and below (2n + 1). Set at dial 0 back 1, 1 back 1,
 * 2 back 5, 3 back 4, 4 back 5 (NOTES.md). */
#define DIAL_BACK(n) (2 * (n))

/* Where the walks go. The rooms' floors are walkable only while their
 * flags hold, which walking through a doorway sets: into the study (area
 * 1006, out of area 1007 that overlaps it) and back to the hall (1007,
 * flag 391), into the furnace room (997, out of 998) and back (998). And
 * the temple's doorway (area 987) and inside it (area 986). */
enum {
    STUDY_IN_X = 888, STUDY_IN_Y = 715,
    STUDY_OUT_X = 850, STUDY_OUT_Y = 700,
    FURNACE_IN_X = 840, FURNACE_IN_Y = 570,
    FURNACE_OUT_X = 795, FURNACE_OUT_Y = 608,
    TEMPLE_DOOR_X = 330, TEMPLE_DOOR_Y = 356,
    TEMPLE_IN_X = 250, TEMPLE_IN_Y = 300,
    DEAD_WOMAN_X = 655, DEAD_WOMAN_Y = 745
};

static const struct wt_step s_steps[] = {
    { "Talk to the dead woman on the table", WT_OPTIONAL,
      { FLAG(FLAG_DEAD_WOMAN), ENCOUNTER_RAN(ENCOUNTER_DEAD_WOMAN) },
      { ASK_ALL, WALK(DEAD_WOMAN_X, DEAD_WOMAN_Y) } },
    { "Open the freezer's door: wind both bolts out, turn the wheel", WT_REQUIRED,
      { FLAG(FLAG_DOOR_OPEN) },
      { OPEN_PUZZLE(AREA_FREEZER_DOOR),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_UP, 1),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_UP, 1),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_UP, 1),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_DOWN, 1),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_DOWN, 1),
        PRESS(DOOR_VALVE, VALVE_TURNS), PRESS(DOOR_LEVER_DOWN, 1),
        PART(DOOR_WHEEL_LEFT) } },
    { "Enter Morgan's study: a memory", WT_REQUIRED,
      { FLAG(FLAG_STUDY_SEEN) },
      { WALK(STUDY_IN_X, STUDY_IN_Y) } },
    { "Take the urn from the cabinet", WT_REQUIRED,
      { FLAG(FLAG_URN) },
      { USE_AREA(AREA_URN) } },
    { "Take the matches from the desk", WT_REQUIRED,
      { FLAG(FLAG_MATCHES) },
      { USE_AREA(AREA_MATCHES) } },
    { "Take the iron bust from the desk", WT_REQUIRED,
      { FLAG(FLAG_BUST) },
      { USE_AREA(AREA_BUST) } },
    { "Throw the bust at the wall", WT_REQUIRED,
      { FLAG(FLAG_WALL_CRACKED) },
      { ITEM_ON_AREA(ITEM_BUST, AREA_THROW) } },
    { "Pick the bust up again", WT_REQUIRED,
      { HAS_ITEM(ITEM_BUST), FLAG(FLAG_WALL_BROKEN) },
      { USE_AREA(AREA_BUST_AGAIN) } },
    { "Throw it again: the wall breaks", WT_REQUIRED,
      { FLAG(FLAG_WALL_BROKEN) },
      { ITEM_ON_AREA(ITEM_BUST, AREA_THROW_BREAK) } },
    { "Climb over the wood into the courtyard", WT_REQUIRED,
      { FLAG(FLAG_COURTYARD) },
      { TAKE_STAIRS(AREA_WOOD) } },
    { "Take the pipe's u-joint", WT_REQUIRED,
      { FLAG(FLAG_UJOINT) },
      { USE_AREA(AREA_UJOINT) } },
    { "Turn the valve: the gas flows", WT_REQUIRED,
      { FLAG(FLAG_GAS) },
      { USE_AREA(AREA_VALVE) } },
    { "Take the wrench from the furnace room's toolbox", WT_REQUIRED,
      { FLAG(FLAG_WRENCH) },
      { WALK(FURNACE_IN_X, FURNACE_IN_Y), USE_AREA(AREA_TOOLBOX) } },
    { "Undo the pipes in the hall with the wrench", WT_REQUIRED,
      { FLAG(FLAG_PIPES_OFF) },
      { WALK(FURNACE_OUT_X, FURNACE_OUT_Y), ITEM_ON_AREA(ITEM_WRENCH, AREA_PIPES) } },
    { "Join the warm and cold pipes with the u-joint", WT_REQUIRED,
      { FLAG(FLAG_PIPES_JOINED) },
      { ITEM_ON_AREA(ITEM_UJOINT, AREA_JOIN_PIPES) } },
    { "Light the furnace at its controls", WT_REQUIRED,
      { FLAG(FLAG_FREEZER_WARM) },
      { WALK(FURNACE_IN_X, FURNACE_IN_Y), USE_AREA(AREA_FURNACE_CONTROLS) } },
    { "Open the furnace", WT_REQUIRED,
      { FLAG(FLAG_FURNACE_OPEN), FLAG(FLAG_BODY_BURNT) },
      { USE_AREA(AREA_FURNACE_DOOR) } },
    { "Put the body into the furnace", WT_REQUIRED,
      { FLAG(FLAG_BODY_BURNT) },
      { USE_AREA(AREA_BODY) } },
    { "Open the furnace again: ashes and an eye", WT_REQUIRED,
      { FLAG(FLAG_EYE_SHOWN), HAS_ITEM(ITEM_EYE) },
      { USE_AREA(AREA_FURNACE_DOOR) } },
    { "Take the glass eye", WT_REQUIRED,
      { HAS_ITEM(ITEM_EYE), FLAG(FLAG_WRITING_READ) },
      { USE_AREA(AREA_ASHES) } },
    { "Collect the ashes in the urn", WT_REQUIRED,
      { OBJECT_GONE(OBJECT_ASHES) },
      { ITEM_ON_AREA(ITEM_URN, AREA_ASHES) } },
    { "Open the freezer door from the hall", WT_REQUIRED,
      { FLAG(FLAG_HALL_DOOR_OPEN), FLAG(FLAG_WRITING_READ) },
      { WALK(FURNACE_OUT_X, FURNACE_OUT_Y), USE_AREA(AREA_HALL_DOOR) } },
    { "Open the top right drawer: Arthur", WT_OPTIONAL,
      { FLAG(FLAG_ARTHUR) },
      { USE_AREA(AREA_ARTHUR_DRAWER) } },
    { "Talk to Arthur", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_ARTHUR) },
      { ASK_ALL, USE_AREA(AREA_ARTHUR) } },
    { "Open drawer 7", WT_REQUIRED,
      { FLAG(FLAG_DRAWER_7), FLAG(FLAG_WRITING_READ) },
      { USE_AREA(AREA_DRAWER_7) } },
    { "Climb in with the matches, read the writing through the eye", WT_REQUIRED,
      { FLAG(FLAG_WRITING_READ) },
      { ITEM_ON_AREA(ITEM_MATCHES, AREA_INTO_DRAWER_7), LEAVE, CHOOSE_ITEM(ITEM_EYE),
        PRESS(WALL_TOP_LEFT, 1), PRESS(WALL_MIDDLE, 1), PRESS(WALL_LOW_RIGHT, 1),
        PRESS(WALL_BOTTOM, 1), LEAVE } },
    { "Pour the ashes on the gardener's tombstone", WT_REQUIRED,
      { FLAG(FLAG_ASHES_POURED) },
      { ITEM_ON_AREA(ITEM_ASHES, AREA_TOMBSTONE) } },
    { "Read the name on it", WT_REQUIRED,
      { FLAG(FLAG_NAME_READ) },
      { USE_AREA(AREA_TOMBSTONE) } },
    { "Talk to the tree until it lets you by", WT_REQUIRED,
      { FLAG(FLAG_TREE_MOVED) },
      { ASK_ALL, USE_AREA(AREA_TREE) } },
    { "Take the green prism", WT_REQUIRED,
      { FLAG(FLAG_PRISM) },
      { USE_AREA(AREA_PRISM) } },
    { "Hold the prism in the beam of light: the temple opens", WT_REQUIRED,
      { FLAG(FLAG_TEMPLE_OPEN) },
      { ITEM_ON_AREA(ITEM_PRISM, AREA_BEAM) } },
    { "Enter the temple: Morgan leaves", WT_REQUIRED,
      { FLAG(FLAG_MORGAN_GONE) },
      { WALK(TEMPLE_DOOR_X, TEMPLE_DOOR_Y), WALK(TEMPLE_IN_X, TEMPLE_IN_Y) } },
    { "The telephone: control comes back after its line", WT_BUG_CHECK,
      { PLAYER_FREE, AREA_ON(AREA_PHONE), FLAG_CLEAR(FLAG_PHONE_LINE) },
      { USE_AREA(AREA_PHONE) } },
    { "Set the Aztec calendar's dials: the time machine", WT_REQUIRED,
      { SCENE_PAST(11) },
      { OPEN_PUZZLE(AREA_CALENDAR), PRESS(DIAL_BACK(0), 1), PRESS(DIAL_BACK(1), 1),
        PRESS(DIAL_BACK(2), 5), PRESS(DIAL_BACK(3), 4), PRESS(DIAL_BACK(4), 5) } }
};

/* Over the wood between the study and the courtyard (scripts 26 and 51):
 * where each area is walked into, and where its script leaves Max. */
static const struct wt_link s_links[] = {
    { AREA_WOOD, 972, 736, 1093, 663 },
    { AREA_WOOD_BACK, 1067, 672, 954, 744 }
};

const struct wt_chapter g_wt_chapter7 = {
    7, "The Morgue and Cemetery", 11, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
