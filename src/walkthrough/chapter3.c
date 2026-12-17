/*
 * walkthrough/chapter3.c - chapter 3, the courtyard and chapel (SCN.007).
 *
 * Checked in SCN.007's scripts (our dump of the scene's 75 scripts):
 * - 64, 68, 57: the King, Skippy and the man with the fish on their
 *   benches (objects 0x346, 0x347, 0x348): encounters 39, 40, 41.
 * - 59 the hooded woman at the chapel (object 0x330): encounter 36;
 *   once it set flag 105 she moves away (flag 77).
 * - 11 the chapel door (area 0x275): with flag 77 Max kicks it open,
 *   flag 72.
 * - 44, 45: Preacher Bob (object 0x323, encounter 37) and Saint Norm
 *   (object 0x322, encounter 38). The cross (item 3) given to Bob: flag
 *   92; with flag 111 (from the talk) Max takes the broom, flag 93 and
 *   item 2.
 * - 16 the record room's door (area 0x283): flag 91.
 * - 49 Dr. Morgan (object 0x321): encounter 43.
 * - 41, 42, 43: the blue, orange and red records (objects 0x33E, 0x398,
 *   0x399): items 1, 4, 5, flags 89, 104, 103.
 * - 17 the record player (area 0x284), with nothing in hand: the record
 *   on it comes off (the yellow one first, item 6, flag 82). With a
 *   record in hand it goes on: blue, the King dances (flags 83, 86);
 *   red, Skippy dances (84, 87) and leaves his bench; orange, the man
 *   with the fish (85, 88, 137).
 * - 40 the cross under Skippy's bench (object 0x33F): flag 90, item 3.
 * - 19 the control box (area 0x290, while flags 102 and 81 are clear):
 *   with the broom (item 2) Max breaks it open, flag 102. Without an
 *   item it only remarks (the line that docs/bugs.md says freezes).
 * - 55 the open control box (object 0x377): a remark the first time,
 *   then the pipes (opcode 0x37, puzzle 1). The lever sets flag 96 + n
 *   for tank n; tank 2 (flag 98) fills the fountain (flag 101) and the
 *   hooded woman leaves it (78).
 * - 61 the fountain (object 0x396): movie 16 and the next scene.
 */

#include "../walkthrough_int.h"

/* The pipes' parts (src/puzzles/pipes.c): pieces 0 .. 20, the lever 21.
 * The pieces turned (a press each, 1 -> 2 -> 4 -> 8 -> 1) so that all
 * four sources reach the third tank alone: piece 0 three times, 1, 5,
 * 11 and 13 once, 18 three times (a search over the puzzle's links). */
enum { PIPES_LEVER = 21 };

/* Autoplay frames that a long scene of the scripts takes, about 250
 * world frames: the red record's (script 17 lines 107 .. 130: Skippy
 * rises, a wait of 39, the pan back, Max's line) or the fountain's
 * filling (script 55 lines 36 .. 57). A bug check's time counts from
 * then. */
enum { SCENE_FRAMES = 900 };

/* Where the walks go: the chapel's and the record room's entrances
 * (areas 0x278 and 0x27E, scripts 12 and 15), which make the floors
 * inside walkable (flags 73 and 74) and bring their objects in. */
enum {
    CHAPEL_IN_X = 401, CHAPEL_IN_Y = 283,
    RECORD_IN_X = 914, RECORD_IN_Y = 288
};

enum {
    ITEM_BLUE = 1, ITEM_BROOM = 2, ITEM_CROSS = 3, ITEM_ORANGE = 4, ITEM_RED = 5,
    AREA_CHAPEL_DOOR = 0x275,
    AREA_RECORD_DOOR = 0x283,
    AREA_RECORD_PLAYER = 0x284,
    AREA_CONTROL_BOX = 0x290,
    OBJECT_KING = 0x346,
    OBJECT_SKIPPY = 0x347,
    OBJECT_FISH_MAN = 0x348,
    OBJECT_HOODED_WOMAN = 0x330,
    OBJECT_BOB = 0x323,
    OBJECT_NORM = 0x322,
    OBJECT_MORGAN = 0x321,
    OBJECT_BLUE = 0x33E,
    OBJECT_ORANGE = 0x398,
    OBJECT_RED = 0x399,
    OBJECT_CROSS = 0x33F,
    OBJECT_OPEN_BOX = 0x377,
    OBJECT_FOUNTAIN = 0x396,
    FLAG_WOMAN_MOVED = 77,
    FLAG_CHAPEL_OPEN = 72,
    FLAG_RECORD_DOOR_OPEN = 91,
    FLAG_YELLOW_OFF = 82,
    FLAG_KING_DANCES = 86,
    FLAG_SKIPPY_DANCES = 87,
    FLAG_FISH_MAN_DANCES = 88,
    FLAG_BLUE_TAKEN = 89,
    FLAG_RED_TAKEN = 103,
    FLAG_ORANGE_TAKEN = 104,
    FLAG_CROSS_TAKEN = 90,
    FLAG_BROOM_TAKEN = 93,
    FLAG_BOX_OPEN = 102,
    FLAG_TANK_3 = 98,
    FLAG_FOUNTAIN_FULL = 101,
    FLAG_WOMAN_AT_FOUNTAIN_GONE = 78
};

static const struct wt_step s_steps[] = {
    { "Talk to the King (first bench)", WT_OPTIONAL,
      { ENCOUNTER_RAN(39) },
      { USE_OBJECT(OBJECT_KING) } },
    { "Talk to Skippy (bench below)", WT_OPTIONAL,
      { ENCOUNTER_RAN(40) },
      { USE_OBJECT(OBJECT_SKIPPY) } },
    { "Talk to the man with the fish", WT_OPTIONAL,
      { ENCOUNTER_RAN(41) },
      { USE_OBJECT(OBJECT_FISH_MAN) } },
    { "Control box before the door opened: no freeze", WT_BUG_CHECK,
      { PLAYER_FREE, AREA_ON(AREA_CONTROL_BOX), AREA_ON(AREA_RECORD_DOOR) },
      { USE_AREA(AREA_CONTROL_BOX), WAIT(30), USE_AREA(AREA_CONTROL_BOX) } },
    { "Talk to the hooded woman until she moves", WT_REQUIRED,
      { FLAG(FLAG_WOMAN_MOVED) },
      { ASK_ALL, USE_OBJECT(OBJECT_HOODED_WOMAN) } },
    { "Kick the chapel door open", WT_REQUIRED,
      { FLAG(FLAG_CHAPEL_OPEN) },
      { USE_AREA(AREA_CHAPEL_DOOR) } },
    { "Talk to Preacher Bob", WT_OPTIONAL,
      { ENCOUNTER_RAN(37) },
      { WALK(CHAPEL_IN_X, CHAPEL_IN_Y), ASK_ALL, USE_OBJECT(OBJECT_BOB) } },
    { "Talk to Saint Norm", WT_OPTIONAL,
      { ENCOUNTER_RAN(38) },
      { WALK(CHAPEL_IN_X, CHAPEL_IN_Y), ASK_ALL, USE_OBJECT(OBJECT_NORM) } },
    { "Open the record room's door", WT_REQUIRED,
      { FLAG(FLAG_RECORD_DOOR_OPEN) },
      { USE_AREA(AREA_RECORD_DOOR) } },
    { "Talk to Dr. Morgan", WT_OPTIONAL,
      { ENCOUNTER_RAN(43) },
      { WALK(RECORD_IN_X, RECORD_IN_Y), USE_OBJECT(OBJECT_MORGAN) } },
    { "Take the blue record", WT_REQUIRED,
      { FLAG(FLAG_BLUE_TAKEN) },
      { WALK(RECORD_IN_X, RECORD_IN_Y), USE_OBJECT(OBJECT_BLUE) } },
    { "Take the orange record", WT_REQUIRED,
      { FLAG(FLAG_ORANGE_TAKEN) },
      { USE_OBJECT(OBJECT_ORANGE) } },
    { "Take the red record", WT_REQUIRED,
      { FLAG(FLAG_RED_TAKEN) },
      { USE_OBJECT(OBJECT_RED) } },
    { "Take the yellow record off the player", WT_REQUIRED,
      { FLAG(FLAG_YELLOW_OFF) },
      { USE_AREA(AREA_RECORD_PLAYER) } },
    { "Play the blue record: the King dances", WT_OPTIONAL,
      { FLAG(FLAG_KING_DANCES) },
      { ITEM_ON_AREA(ITEM_BLUE, AREA_RECORD_PLAYER) } },
    { "Records off and on: the player keeps working", WT_BUG_CHECK,
      { PLAYER_FREE, AREA_ON(AREA_RECORD_PLAYER), FLAG(FLAG_SKIPPY_DANCES) },
      { USE_AREA(AREA_RECORD_PLAYER), ITEM_ON_AREA(ITEM_ORANGE, AREA_RECORD_PLAYER),
        USE_AREA(AREA_RECORD_PLAYER), ITEM_ON_AREA(ITEM_BLUE, AREA_RECORD_PLAYER),
        USE_AREA(AREA_RECORD_PLAYER), ITEM_ON_AREA(ITEM_RED, AREA_RECORD_PLAYER),
        WAIT(SCENE_FRAMES) } },
    { "Play the red record: Skippy leaves his bench", WT_REQUIRED,
      { FLAG(FLAG_SKIPPY_DANCES) },
      { ITEM_ON_AREA(ITEM_RED, AREA_RECORD_PLAYER) } },
    { "Take the cross from Skippy's bench", WT_REQUIRED,
      { FLAG(FLAG_CROSS_TAKEN) },
      { USE_OBJECT(OBJECT_CROSS) } },
    { "Give the cross to Preacher Bob: the broom", WT_REQUIRED,
      { FLAG(FLAG_BROOM_TAKEN) },
      { WALK(CHAPEL_IN_X, CHAPEL_IN_Y), ASK_ALL, ITEM_ON_OBJECT(ITEM_CROSS, OBJECT_BOB) } },
    { "Break the control box open with the broom", WT_REQUIRED,
      { FLAG(FLAG_BOX_OPEN) },
      { ITEM_ON_AREA(ITEM_BROOM, AREA_CONTROL_BOX) } },
    { "Pipes: all the water to the third outlet, pull the chain", WT_REQUIRED,
      { FLAG(FLAG_TANK_3) },
      { USE_OBJECT(OBJECT_OPEN_BOX), USE_OBJECT(OBJECT_OPEN_BOX),
        PART(0), PART(0), PART(0), PART(1), PART(5), PART(11), PART(13),
        PART(18), PART(18), PART(18), PART(PIPES_LEVER) } },
    { "The fountain fills, control comes back (#13109)", WT_BUG_CHECK,
      { PLAYER_FREE, FLAG(FLAG_FOUNTAIN_FULL), FLAG(FLAG_WOMAN_AT_FOUNTAIN_GONE) },
      { WAIT(SCENE_FRAMES) } },
    { "Look into the fountain", WT_REQUIRED,
      { SCENE_PAST(7) },
      { USE_OBJECT(OBJECT_FOUNTAIN) } }
};

/* The stairs (SCN.007 scripts 2 .. 10 and 18): where each step area is
 * walked into, and where its script leaves the player. The first point
 * is the area's first pixel (where no floor area listed after it covers
 * it) on the way from the floor it is taken from: the walk must end as
 * it enters the area, for a script that starts while the player still
 * walks gives up (opcode 0x13 does not wait, then 0x14 fails). */
static const struct wt_link s_links[] = {
    { 0x19B, 354, 625, 364, 484 },     /* script 2, up the middle left */
    { 0x1C4, 361, 491, 356, 629 },     /* script 10, down the middle left */
    { 0x1A3, 338, 711, 461, 839 },     /* script 3, down the lower left */
    { 0x1AC, 457, 833, 332, 702 },     /* script 18, up the lower left */
    { 0x1A7, 966, 736, 796, 516 },     /* script 4, up the middle */
    { 0x1AF, 798, 520, 972, 742 },     /* script 5, down the middle */
    { 0x1B7, 730, 273, 851, 327 },     /* script 6, down the upper back */
    { 0x1B8, 850, 326, 727, 279 },     /* script 7, up the upper back */
    { 0x1BA, 966, 352, 1082, 483 },    /* script 8, down the lower right */
    { 0x1BB, 1074, 469, 958, 338 }     /* script 9, up the lower right */
};

const struct wt_chapter g_wt_chapter3 = {
    3, "The Courtyard and Chapel", 7, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
