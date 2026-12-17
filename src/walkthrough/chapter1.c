/*
 * walkthrough/chapter1.c - chapter 1, the tower cells (SCN.005).
 *
 * Checked in SCN.005's scripts (decomp/scripts, the scene 5 dump):
 * - 21 the alarm lever: flag 47 while it is off.
 * - 46 the towel (object 0x1B1): item 1, the object destroyed.
 * - 49, 48, 47: encounters 0 (Martin), 1 (Don), 2 (Lenny).
 * - 41 the cable (area 0xF4) with the towel held (item 1): the slide,
 *   object 0x168 destroyed.
 * - 20 the control panel (area 0x141): the bridge, flag 40.
 * - 52 the tower door (object 0x74): flag 7.
 * - 18 the television and safe (area 0xF5): the VCR puzzle (opcode 0x37,
 *   puzzle 0) until flag 220; then the short circuit, flag 28.
 * - 19 the key (area 0xF6): flag 28 cleared, 29 set, item 2.
 * - 24 the filing cabinet (area 0x358): encounter 73, the files.
 * - 37 the angel (area 0x372) with the key held (item 2): movie 3 and
 *   the next scene.
 *
 * The bug checks: ScummVM's Asylum tickets #13089 (the interface freezes
 * after the stairs in the first scene) and #13173 (the player moves
 * during cut scenes), on each staircase.
 */

#include "../input.h"
#include "../walkthrough_int.h"

/* The VCR's parts (src/puzzles/vcr.c): the buttons, the holes (black,
 * red, yellow), the jacks resting (black, red, yellow). Red goes in the
 * black hole, yellow in the red, black in the yellow; then power, play. */
enum {
    VCR_STOP = 1, VCR_PLAY = 2, VCR_POWER = 3,
    VCR_HOLE_BLACK = 4, VCR_HOLE_RED = 5, VCR_HOLE_YELLOW = 6,
    VCR_JACK_BLACK = 7, VCR_JACK_RED = 8, VCR_JACK_YELLOW = 9
};

/* Where the walks go: the cells' doorways (areas whose scripts make the
 * cell's floor walkable: 0x56 script 15, 0x59 script 17). */
enum {
    CELL3_DOOR_X = 355, CELL3_DOOR_Y = 306,
    CELL4_DOOR_X = 953, CELL4_DOOR_Y = 440,    /* area 0x59, script 17 */
    TOWER_DOOR_X = 662, TOWER_DOOR_Y = 636     /* area 0x47, script 4: the tower's floor */
};

/* The stairs' areas, where their scripts leave the player (the bug
 * checks look there), and the walkable areas they lead to. */
enum {
    STAIRS_1_DOWN = 0x37, STAIRS_1_UP = 0x38, STAIRS_2_DOWN = 0x3A, STAIRS_2_UP = 0x3C,
    STAIRS_3_DOWN = 0x3D, STAIRS_3_UP = 0x3F,
    STAIRS_1_FOOT_X = 420, STAIRS_1_FOOT_Y = 309,
    STAIRS_2_FOOT_X = 925, STAIRS_2_FOOT_Y = 424,
    STAIRS_3_TOP_X = 963, STAIRS_3_TOP_Y = 566,
    WALKWAY_C = 0x87D, WALKWAY_CC = 0x884, LOWER_WALK_3 = 0x3E
};

/* What the bug checks hold through a cut scene: a direction and Confirm. */
#define HELD ((int)((1u << INPUT_RIGHT) | (1u << INPUT_CONFIRM)))

enum {
    ITEM_TOWEL = 1,
    ITEM_KEY = 2,
    AREA_ALARM = 0x14C,
    AREA_CABLE = 0xF4,
    AREA_CONTROL_PANEL = 0x141,
    AREA_SAFE = 0xF5,
    AREA_KEY = 0xF6,
    AREA_CABINET = 0x358,
    AREA_ANGEL = 0x372,
    OBJECT_TOWEL = 0x1B1,
    OBJECT_MARTIN = 0x62E,
    OBJECT_DON = 0x630,
    OBJECT_LENNY = 0x1B9,
    OBJECT_SLIDE = 0x168,
    OBJECT_TOWER_DOOR = 0x74,
    FLAG_ALARM_OFF = 47,
    FLAG_BRIDGE_OUT = 40,
    FLAG_TOWER_OPEN = 7,
    FLAG_VCR_SOLVED = 220,
    FLAG_SAFE_OPEN = 28,
    FLAG_KEY_TAKEN = 29
};

static const struct wt_step s_steps[] = {
    { "Switch off the alarm (the lever on the floor below)", WT_REQUIRED,
      { FLAG(FLAG_ALARM_OFF) },
      { USE_AREA(AREA_ALARM) } },
    { "Take the towel in the next cell", WT_REQUIRED,
      { OBJECT_GONE(OBJECT_TOWEL) },
      { WALK(CELL3_DOOR_X, CELL3_DOOR_Y), USE_OBJECT(OBJECT_TOWEL) } },
    { "West stairs up: control comes back (#13089)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_IN(WALKWAY_C) },
      { TAKE_STAIRS(STAIRS_1_UP) } },
    { "West stairs down: held buttons do nothing (#13173)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_AT(STAIRS_1_FOOT_X, STAIRS_1_FOOT_Y) },
      { TAKE_STAIRS(STAIRS_1_DOWN), HOLD(HELD) } },
    { "Talk to Don (upper level)", WT_OPTIONAL,
      { ENCOUNTER_RAN(1) },
      { USE_OBJECT(OBJECT_DON) } },
    { "Talk to Martin (lower level, in the corner)", WT_OPTIONAL,
      { ENCOUNTER_RAN(0) },
      { USE_OBJECT(OBJECT_MARTIN) } },
    { "Talk to Lenny (side room)", WT_OPTIONAL,
      { ENCOUNTER_RAN(2) },
      { WALK(CELL4_DOOR_X, CELL4_DOOR_Y), USE_OBJECT(OBJECT_LENNY) } },
    { "East stairs down: control comes back (#13089)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_IN(LOWER_WALK_3) },
      { TAKE_STAIRS(STAIRS_3_DOWN) } },
    { "East stairs up: held buttons do nothing (#13173)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_AT(STAIRS_3_TOP_X, STAIRS_3_TOP_Y) },
      { TAKE_STAIRS(STAIRS_3_UP), HOLD(HELD) } },
    { "Middle stairs up: control comes back (#13089)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_IN(WALKWAY_CC) },
      { TAKE_STAIRS(STAIRS_2_UP) } },
    { "Middle stairs down: held buttons do nothing (#13173)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_AT(STAIRS_2_FOOT_X, STAIRS_2_FOOT_Y) },
      { TAKE_STAIRS(STAIRS_2_DOWN), HOLD(HELD) } },
    { "Slide down the cable with the towel", WT_REQUIRED,
      { OBJECT_GONE(OBJECT_SLIDE) },
      { ITEM_ON_AREA(ITEM_TOWEL, AREA_CABLE) } },
    { "Extend the bridge (control panel)", WT_REQUIRED,
      { FLAG(FLAG_BRIDGE_OUT) },
      { USE_AREA(AREA_CONTROL_PANEL) } },
    { "Open the control tower's door", WT_REQUIRED,
      { FLAG(FLAG_TOWER_OPEN) },
      { USE_OBJECT(OBJECT_TOWER_DOOR) } },
    { "Wire the VCR and play the tape (red, yellow, black)", WT_REQUIRED,
      { FLAG(FLAG_VCR_SOLVED) },
      { WALK(TOWER_DOOR_X, TOWER_DOOR_Y), OPEN_PUZZLE(AREA_SAFE),
        PART(VCR_JACK_RED), PART(VCR_HOLE_BLACK),
        PART(VCR_JACK_YELLOW), PART(VCR_HOLE_RED),
        PART(VCR_JACK_BLACK), PART(VCR_HOLE_YELLOW),
        PART(VCR_POWER), PART(VCR_PLAY) } },
    { "The short circuit opens the safe (after the tape)", WT_REQUIRED,
      { FLAG(FLAG_SAFE_OPEN), FLAG(FLAG_KEY_TAKEN) },
      { USE_AREA(AREA_SAFE) } },
    { "Take the key from the safe", WT_REQUIRED,
      { FLAG(FLAG_KEY_TAKEN) },
      { USE_AREA(AREA_KEY) } },
    { "Read the files in the cabinet", WT_OPTIONAL,
      { ENCOUNTER_RAN(73) },
      { USE_AREA(AREA_CABINET) } },
    { "Unlock the angel statue with the key", WT_REQUIRED,
      { SCENE_PAST(5) },
      { ITEM_ON_AREA(ITEM_KEY, AREA_ANGEL) } }
};

/* The stairs (SCN.005 scripts 5, 6, 3, 9, 10 and 12): where each step
 * area is walked into, and where its script leaves the player. */
static const struct wt_link s_links[] = {
    { STAIRS_1_DOWN, 567, 190, STAIRS_1_FOOT_X, STAIRS_1_FOOT_Y },  /* walkway to the west floor */
    { STAIRS_1_UP, 422, 305, 580, 195 },
    { STAIRS_2_DOWN, 834, 249, STAIRS_2_FOOT_X, STAIRS_2_FOOT_Y },  /* to the east floor */
    { STAIRS_2_UP, 915, 416, 819, 241 },
    { STAIRS_3_DOWN, 956, 574, 958, 662 },                          /* to the bottom floor */
    { STAIRS_3_UP, 952, 659, STAIRS_3_TOP_X, STAIRS_3_TOP_Y }
};

const struct wt_chapter g_wt_chapter1 = {
    1, "The Tower Cells", 5, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
