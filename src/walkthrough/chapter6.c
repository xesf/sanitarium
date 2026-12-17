/*
 * walkthrough/chapter6.c - chapter 6, the hive (SCN.010). Grimwall plays
 * it.
 *
 * Checked in SCN.010's scripts (our dump of its 116 scripts; script 1,
 * the scene's, starts as Grimwall without his harness, actor 4) and in
 * the talks' flags (the autoplay's log):
 * - 83 the dead bug (object 2601): the ID harness, flag 850, actor 0.
 * - 37 walking into the force field (area 2047) with 850: it goes, 849.
 * - 33 the purple panel (area 2009): without the upgrade (763) a refusal
 *   (654); with it the egg chamber opens (634).
 * - 32 the yellow button (area 2008): the cybernetics hut (628); 8 its
 *   doorway (area 1683) brings its inside in (584, 585).
 * - 102 Gravin there (object 2324), encounter 67: the first talk, 639.
 * - 104 Chik-Tok (object 2469), encounter 71: "Upgrade" first sets 642
 *   (which shows "Authorization" to Gravin); after 655 it sets 762.
 * - 100 the pincer (object 2587): item 3, flag 831.
 * - 34 the orange button (area 2010) with 639: Gravin's hut (631); 12
 *   its doorway (area 1686) brings its inside in (588, 589).
 * - 113, 112 the sledgehammer and the tools (objects 2047, 2052): items
 *   10 and 6, flags 808 and 835.
 * - 31 the furnace's yellow button (area 2004): 629; 16 its doorway
 *   (area 1694) brings its inside in (594, 595); 29 there (area 1988)
 *   runs the furnace bug's talk, encounter 72.
 * - 95 the patched pipe (object 2024) with the sledgehammer: 785 (659
 *   too, which the talk clears), and the bugs leave the bellows (770);
 *   30 the bellows (area 1990): the blast (772) throws out a limb (811);
 *   88 the limb (object 2572): item 2, flag 812.
 * - 97 the furnace controls (object 2045) after 772: puzzle 16, the
 *   hive control; its twelve lamps set 640 and the furnace goes out.
 * - 111 Gravin in his hut (object 2327), encounter 67: "Authorization"
 *   sets 655. With the bottle (item 4), "Proof" sets 643: he goes to
 *   Gromna's door (645, 652).
 * - 27 the limb scanner (area 1978) with the limb, once Chik-Tok agreed
 *   (762): the upgrade, 763.
 * - 10 the egg chamber's doorway (area 1685): 586, 587. 99 Gritza
 *   (object 2399), encounter 68: a first talk sets 644, which shows
 *   "Team" to Gravin. 36 the bottled babies (area 2022) with the
 *   pincer: the bottle (item 4), flag 993.
 * - 107 Gravin at Gromna's door (object 2329), encounter 67: "Team",
 *   "Code" clear 645; Gromna's hut opens (632) and Gravin goes to the
 *   great machine (646).
 * - 70 the chalkboard (area 2511): 1129. 106 the pillow (object 2589):
 *   a first use lifts it, then the key (item 7, flag 832). 105 the
 *   cabinet (object 2046) with the key opens; a remark, then the sound
 *   generator (item 8, flag 603).
 * - 18 the worm tube in the egg chamber (area 1703) and 5 the one by the
 *   queen (area 1654), with the generator: from one room of the
 *   background to the other (scene rects 0 and 1); the first ride plays
 *   movie 33 (flag 793).
 * - 108 Grundle (object 2410), encounter 69; 101 Grella (object 2418),
 *   encounter 70.
 * - 6 the door's sound lock (area 1656): puzzle 15, the hive machine
 *   (flag 834); then the lift up to the second floor. 7 the lift's
 *   controls (area 1664): down.
 * - 24 the draining machine (area 1930): the tools open it (836), then
 *   its part (item 9, flag 1092).
 * - 23 the bridge (area 1929) with the part: it goes (601, 647) and
 *   Gravin talks from the great machine. 109 Gravin there (object 2337)
 *   takes the part: 649.
 * - 21 the rope (area 1806): up (580); the first time the queen talks
 *   (713), about 1770 world frames.
 * - 85 the machine above the queen (object 2169): a look (1116), then
 *   with 649 the end: movie 48 and SCN.011.
 */

#include <stddef.h>

#include "../walkthrough_int.h"

enum {
    SCENE_HIVE = 10
};

/* Grimwall's items. */
enum {
    ITEM_LIMB = 2,
    ITEM_PINCER = 3,
    ITEM_BOTTLE = 4,
    ITEM_TOOLS = 6,
    ITEM_KEY = 7,
    ITEM_GENERATOR = 8,
    ITEM_PART = 9,
    ITEM_HAMMER = 10
};

/* SCN.010's objects and areas (their ids). */
enum {
    OBJECT_DEAD_BUG = 2601,
    OBJECT_GRAVIN_CYBER = 2324,
    OBJECT_CHIK_TOK = 2469,
    OBJECT_PINCER = 2587,
    OBJECT_HAMMER = 2047,
    OBJECT_TOOLS = 2052,
    OBJECT_FURNACE_BUG = 2504,
    OBJECT_PIPE = 2024,
    OBJECT_LIMB = 2572,
    OBJECT_CONTROLS = 2045,
    OBJECT_BELLOWS = 2502,
    OBJECT_FURNACE_FIRE = 2181,
    OBJECT_EMBER_BUG = 2527,
    OBJECT_BUGS_PUMPING = 2499,
    OBJECT_BUGS_FIXING = 2501,
    OBJECT_BROKEN_PIPE = 2508,
    OBJECT_GRAVIN_HUT = 2327,
    OBJECT_GRITZA = 2399,
    OBJECT_GRAVIN_DOOR = 2329,
    OBJECT_PILLOW = 2589,
    OBJECT_CABINET = 2046,
    OBJECT_GRUNDLE = 2410,
    OBJECT_GRELLA = 2418,
    OBJECT_GRAVIN_MACHINE = 2337,
    OBJECT_MACHINE_PART = 2169,
    AREA_EGG_LOCK = 2009,
    AREA_CYBER_BUTTON = 2008,
    AREA_GRAVIN_BUTTON = 2010,
    AREA_FURNACE_BUTTON = 2004,
    AREA_BELLOWS = 1990,
    AREA_FURNACE = 2088,
    AREA_EMBER_HOLE = 2089,
    AREA_FURNACE_TUBE = 2090,
    AREA_FURNACE_TUBE2 = 2491,
    AREA_SCANNER = 1978,
    AREA_BABIES = 2022,
    AREA_CHALKBOARD = 2511,
    AREA_TUBE_EGGS = 1703,
    AREA_TUBE_QUEEN = 1654,
    AREA_SOUND_LOCK = 1656,
    AREA_DRAINER = 1930,
    AREA_LIFT_CONTROLS = 1664,
    AREA_ROPE = 1806,
    AREA_WALK_FURNACE = 1704
};

/* Encounter keywords (text 0x80000E61 + n). */
enum {
    KW_AUTHORIZATION = 307,
    KW_PROOF = 308,
    KW_TEAM = 309,
    KW_CODE = 310,
    KW_UPGRADE = 328
};

enum {
    ENCOUNTER_FURNACE_BUG = 72,
    ENCOUNTER_GRUNDLE = 69,
    ENCOUNTER_GRELLA = 70,
    FLAG_HARNESS = 850,
    FLAG_FIELD_GONE = 849,
    FLAG_PANEL_REFUSED = 654,
    FLAG_CYBER_OPEN = 628,
    FLAG_CYBER_INSIDE = 585,
    FLAG_GRAVIN_TALKED = 639,
    FLAG_UPGRADE_ASKED = 642,
    FLAG_PINCER = 831,
    FLAG_GRAVIN_OPEN = 631,
    FLAG_GRAVIN_INSIDE = 589,
    FLAG_HAMMER = 808,
    FLAG_TOOLS = 835,
    FLAG_FURNACE_OPEN = 629,
    FLAG_FURNACE_INSIDE = 595,
    FLAG_PIPE_BROKEN = 785,
    FLAG_BLAST = 772,
    FLAG_LIMB_OUT = 811,
    FLAG_LIMB = 812,
    FLAG_LAMPS = 640,
    FLAG_AUTHORIZED = 655,
    FLAG_CHIK_TOK_AGREES = 762,
    FLAG_UPGRADED = 763,
    FLAG_EGGS_OPEN = 634,
    FLAG_EGGS_INSIDE = 587,
    FLAG_GRITZA_TALKED = 644,
    FLAG_BOTTLE = 993,
    FLAG_GRAVIN_TO_DOOR = 645,
    FLAG_GRAVIN_AT_MACHINE = 646,
    FLAG_CHALKBOARD = 1129,
    FLAG_KEY = 832,
    FLAG_GENERATOR = 603,
    FLAG_TUBE_RIDDEN = 793,
    FLAG_TUNE = 834,
    FLAG_DRAINER_OPEN = 836,
    FLAG_PART = 1092,
    FLAG_BRIDGE = 647,
    FLAG_PART_GIVEN = 649,
    FLAG_ROPE_UP = 580
};

/* Where the walks go: the doorways (scripts 37, 12, 16, 10) and the
 * bridge's talking area (script 23); where the scripts leave Grimwall:
 * at the foot of the lift (7), out of each worm tube (18, 5), at the
 * top of the lift (6). */
enum {
    FIELD_X = 323, FIELD_Y = 303,
    CYBER_DOOR_X = 393, CYBER_DOOR_Y = 787,
    GRAVIN_DOOR_X = 1467, GRAVIN_DOOR_Y = 1175,
    FURNACE_DOOR_X = 1222, FURNACE_DOOR_Y = 545,
    EGGS_DOOR_X = 524, EGGS_DOOR_Y = 351,
    BRIDGE_X = 670, BRIDGE_Y = 852,
    LIFT_FOOT_X = 1913, LIFT_FOOT_Y = 1113,
    TUBE_EGGS_OUT_X = 881, TUBE_EGGS_OUT_Y = 268,
    TUBE_QUEEN_OUT_X = 2211, TUBE_QUEEN_OUT_Y = 1153,
    LIFT_TOP_X = 1842, LIFT_TOP_Y = 749
};

/* The hive control's parts (src/puzzles/hivecontrol.c): the dial's
 * positions 0 .. 5, the counters 6 and 7, the levers 8 .. 10 (bits 1, 2,
 * 4), the lamp buttons 12 (display 0) and 13 (display 1). The 31
 * presses are a shortest way (a search over dial, levers, counters and
 * lamps) from the start (dial 3, the rest 0) to the twelve lamps. */
enum {
    DIAL_0 = 0, DIAL_1, DIAL_2, DIAL_3, DIAL_4, DIAL_5,
    COUNTER_0 = 6, COUNTER_1 = 7,
    LEVER_1 = 8, LEVER_2 = 9, LEVER_4 = 10,
    LAMP_0 = 12, LAMP_1 = 13
};

/* The hive machine's buttons (src/puzzles/hivemachine.c), by their
 * sounds: the babies' tune (sounds 24 25 25 23 27 26) is buttons 4, 1,
 * 1, 3, 0, 2. */
enum {
    BUTTON_27 = 0, BUTTON_25 = 1, BUTTON_26 = 2, BUTTON_23 = 3, BUTTON_24 = 4
};

/* A bug check's last look (the furnace tube's line, about 150 world
 * frames) must end before the check's own time starts: WAIT counts the
 * autoplay's frames, about 3.4 a world frame. */
enum { CHECK_FRAMES = 600 };

static const struct wt_step s_steps[] = {
    { "Take the ID harness from the dead bug", WT_REQUIRED,
      { FLAG(FLAG_HARNESS) },
      { USE_OBJECT(OBJECT_DEAD_BUG) } },
    { "Walk through the force field", WT_REQUIRED,
      { FLAG(FLAG_FIELD_GONE) },
      { WALK(FIELD_X, FIELD_Y) } },
    { "Try the purple panel of the egg chamber", WT_OPTIONAL,
      { FLAG(FLAG_PANEL_REFUSED), FLAG(FLAG_EGGS_OPEN) },
      { USE_AREA(AREA_EGG_LOCK) } },
    { "Press the yellow button of the cybernetics hut", WT_REQUIRED,
      { FLAG(FLAG_CYBER_OPEN) },
      { USE_AREA(AREA_CYBER_BUTTON) } },
    { "Talk to Gravin", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_TALKED) },
      { USE_OBJECT(OBJECT_GRAVIN_CYBER) } },
    { "Ask Chik-Tok about an upgrade", WT_REQUIRED,
      { FLAG(FLAG_UPGRADE_ASKED) },
      { USE_OBJECT(OBJECT_CHIK_TOK), KEYWORD(KW_UPGRADE) } },
    { "Take the bug pincer", WT_REQUIRED,
      { FLAG(FLAG_PINCER) },
      { USE_OBJECT(OBJECT_PINCER) } },
    { "Press the orange button of Gravin's hut", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_OPEN) },
      { USE_AREA(AREA_GRAVIN_BUTTON) } },
    { "Enter Gravin's hut", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_INSIDE) },
      { WALK(GRAVIN_DOOR_X, GRAVIN_DOOR_Y) } },
    { "Take the sledgehammer", WT_REQUIRED,
      { FLAG(FLAG_HAMMER) },
      { USE_OBJECT(OBJECT_HAMMER) } },
    { "Take the tools", WT_REQUIRED,
      { FLAG(FLAG_TOOLS) },
      { USE_OBJECT(OBJECT_TOOLS) } },
    { "Press the yellow button of the furnace", WT_REQUIRED,
      { FLAG(FLAG_FURNACE_OPEN) },
      { USE_AREA(AREA_FURNACE_BUTTON) } },
    { "Enter the furnace", WT_REQUIRED,
      { FLAG(FLAG_FURNACE_INSIDE) },
      { WALK(FURNACE_DOOR_X, FURNACE_DOOR_Y) } },
    { "Talk to the bug in the furnace", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_FURNACE_BUG) },
      { USE_OBJECT(OBJECT_FURNACE_BUG) } },
    { "Break the patched pipe with the sledgehammer", WT_REQUIRED,
      { FLAG(FLAG_PIPE_BROKEN), FLAG(FLAG_BLAST) },
      { ITEM_ON_OBJECT(ITEM_HAMMER, OBJECT_PIPE) } },
    { "Pump the bellows", WT_REQUIRED,
      { FLAG(FLAG_LIMB_OUT) },
      { USE_AREA(AREA_BELLOWS) } },
    { "Take the bug limb", WT_REQUIRED,
      { FLAG(FLAG_LIMB) },
      { USE_OBJECT(OBJECT_LIMB) } },
    /* ScummVM #13853 (a crash in the furnace room): everything there,
     * the talk and every look, then the room must still answer. */
    { "Use everything in the furnace room: no crash (#13853)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_IN(AREA_WALK_FURNACE), AREA_ON(AREA_FURNACE) },
      { USE_OBJECT(OBJECT_FURNACE_BUG), USE_OBJECT(OBJECT_BELLOWS), USE_OBJECT(OBJECT_FURNACE_FIRE),
        USE_OBJECT(OBJECT_EMBER_BUG), USE_OBJECT(OBJECT_BUGS_PUMPING), USE_OBJECT(OBJECT_BUGS_FIXING),
        USE_OBJECT(OBJECT_BROKEN_PIPE), USE_OBJECT(OBJECT_PIPE), USE_AREA(AREA_BELLOWS),
        USE_AREA(AREA_FURNACE), USE_AREA(AREA_EMBER_HOLE), USE_AREA(AREA_FURNACE_TUBE),
        USE_AREA(AREA_FURNACE_TUBE2), WAIT(CHECK_FRAMES) } },
    { "Light the twelve lamps of the furnace controls", WT_REQUIRED,
      { FLAG(FLAG_LAMPS) },
      { USE_OBJECT(OBJECT_CONTROLS),
        PART(DIAL_1), PART(LEVER_4), PART(LAMP_1), PART(DIAL_5), PART(LEVER_2), PART(LAMP_0),
        PART(LAMP_1), PART(DIAL_2), PART(COUNTER_1), PART(LAMP_1), PART(DIAL_0), PART(LEVER_1),
        PART(LEVER_2), PART(LAMP_0), PART(DIAL_3), PART(COUNTER_0), PART(LAMP_0), PART(LAMP_1),
        PART(DIAL_0), PART(COUNTER_1), PART(LAMP_1), PART(DIAL_1), PART(LEVER_1), PART(LAMP_0),
        PART(DIAL_4), PART(COUNTER_0), PART(LAMP_0), PART(LAMP_1), PART(DIAL_2), PART(LEVER_2),
        PART(LAMP_0) } },
    { "The furnace room once it is out: no crash (#13853)", WT_BUG_CHECK,
      { PLAYER_FREE, PLAYER_IN(AREA_WALK_FURNACE), AREA_ON(AREA_FURNACE) },
      { USE_OBJECT(OBJECT_CONTROLS), USE_OBJECT(OBJECT_BELLOWS), USE_OBJECT(OBJECT_FURNACE_BUG),
        USE_AREA(AREA_FURNACE), USE_AREA(AREA_EMBER_HOLE), USE_AREA(AREA_FURNACE_TUBE),
        WAIT(CHECK_FRAMES) } },
    { "Go back to Gravin's hut", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_INSIDE) },
      { WALK(GRAVIN_DOOR_X, GRAVIN_DOOR_Y) } },
    { "Ask Gravin for authorization", WT_REQUIRED,
      { FLAG(FLAG_AUTHORIZED) },
      { USE_OBJECT(OBJECT_GRAVIN_HUT), KEYWORD(KW_AUTHORIZATION) } },
    { "Go back to the cybernetics hut", WT_REQUIRED,
      { FLAG(FLAG_CYBER_INSIDE) },
      { WALK(CYBER_DOOR_X, CYBER_DOOR_Y) } },
    { "Ask Chik-Tok for the upgrade again", WT_REQUIRED,
      { FLAG(FLAG_CHIK_TOK_AGREES), FLAG(FLAG_UPGRADED) },
      { USE_OBJECT(OBJECT_CHIK_TOK), KEYWORD(KW_UPGRADE) } },
    { "Put the bug limb in the scanner", WT_REQUIRED,
      { FLAG(FLAG_UPGRADED) },
      { ITEM_ON_AREA(ITEM_LIMB, AREA_SCANNER) } },
    { "Open the egg chamber with the purple panel", WT_REQUIRED,
      { FLAG(FLAG_EGGS_OPEN) },
      { USE_AREA(AREA_EGG_LOCK) } },
    { "Enter the egg chamber", WT_REQUIRED,
      { FLAG(FLAG_EGGS_INSIDE) },
      { WALK(EGGS_DOOR_X, EGGS_DOOR_Y) } },
    { "Talk to Gritza", WT_REQUIRED,
      { FLAG(FLAG_GRITZA_TALKED) },
      { USE_OBJECT(OBJECT_GRITZA) } },
    { "Cut a bottle of babies loose with the pincer", WT_REQUIRED,
      { FLAG(FLAG_BOTTLE) },
      { ITEM_ON_AREA(ITEM_PINCER, AREA_BABIES) } },
    { "Go back to Gravin's hut with the bottle", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_INSIDE) },
      { WALK(GRAVIN_DOOR_X, GRAVIN_DOOR_Y) } },
    { "Give the bottle to Gravin (proof)", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_TO_DOOR) },
      { ITEM_ON_OBJECT(ITEM_BOTTLE, OBJECT_GRAVIN_HUT), KEYWORD(KW_PROOF) } },
    { "Follow Gravin into Gromna's hut (team, code)", WT_REQUIRED,
      { FLAG(FLAG_GRAVIN_AT_MACHINE) },
      { USE_OBJECT(OBJECT_GRAVIN_DOOR), KEYWORD(KW_TEAM), KEYWORD(KW_CODE) } },
    { "Read the chalkboard", WT_OPTIONAL,
      { FLAG(FLAG_CHALKBOARD) },
      { USE_AREA(AREA_CHALKBOARD) } },
    { "Find the key under the pillow", WT_REQUIRED,
      { FLAG(FLAG_KEY) },
      { USE_OBJECT(OBJECT_PILLOW) } },
    { "Open the cabinet with the key; take the sound generator", WT_REQUIRED,
      { FLAG(FLAG_GENERATOR) },
      { ITEM_ON_OBJECT(ITEM_KEY, OBJECT_CABINET), USE_OBJECT(OBJECT_CABINET),
        USE_OBJECT(OBJECT_CABINET) } },
    { "Go back to the egg chamber", WT_REQUIRED,
      { FLAG(FLAG_EGGS_INSIDE) },
      { WALK(EGGS_DOOR_X, EGGS_DOOR_Y) } },
    { "Ride the worm tube with the sound generator", WT_REQUIRED,
      { FLAG(FLAG_TUBE_RIDDEN) },
      { ITEM_ON_AREA(ITEM_GENERATOR, AREA_TUBE_EGGS) } },
    { "Talk to Grundle", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_GRUNDLE) },
      { USE_OBJECT(OBJECT_GRUNDLE), ASK_ALL } },
    { "Play the babies' tune at the door's sound lock", WT_REQUIRED,
      { FLAG(FLAG_TUNE) },
      { OPEN_PUZZLE(AREA_SOUND_LOCK), PART(BUTTON_24), PART(BUTTON_25), PART(BUTTON_25),
        PART(BUTTON_23), PART(BUTTON_27), PART(BUTTON_26) } },
    { "Talk to Grella", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_GRELLA) },
      { USE_OBJECT(OBJECT_GRELLA), ASK_ALL } },
    { "Open the draining machine with the tools", WT_REQUIRED,
      { FLAG(FLAG_DRAINER_OPEN) },
      { ITEM_ON_AREA(ITEM_TOOLS, AREA_DRAINER) } },
    { "Take the part from the draining machine", WT_REQUIRED,
      { FLAG(FLAG_PART) },
      { USE_AREA(AREA_DRAINER) } },
    { "Ride the lift down", WT_REQUIRED,
      { PLAYER_AT(LIFT_FOOT_X, LIFT_FOOT_Y), FLAG(FLAG_BRIDGE) },
      { USE_AREA(AREA_LIFT_CONTROLS) } },
    { "Ride the worm tube back", WT_REQUIRED,
      { PLAYER_AT(TUBE_EGGS_OUT_X, TUBE_EGGS_OUT_Y), FLAG(FLAG_BRIDGE) },
      { ITEM_ON_AREA(ITEM_GENERATOR, AREA_TUBE_QUEEN) } },
    { "Go to the bridge to the great machine", WT_REQUIRED,
      { FLAG(FLAG_BRIDGE) },
      { WALK(BRIDGE_X, BRIDGE_Y) } },
    { "Give the part to Gravin at the great machine", WT_REQUIRED,
      { FLAG(FLAG_PART_GIVEN) },
      { ITEM_ON_OBJECT(ITEM_PART, OBJECT_GRAVIN_MACHINE) } },
    { "Ride the worm tube again", WT_REQUIRED,
      { PLAYER_AT(TUBE_QUEEN_OUT_X, TUBE_QUEEN_OUT_Y), FLAG(FLAG_ROPE_UP) },
      { ITEM_ON_AREA(ITEM_GENERATOR, AREA_TUBE_EGGS) } },
    { "Ride the lift up", WT_REQUIRED,
      { PLAYER_AT(LIFT_TOP_X, LIFT_TOP_Y), FLAG(FLAG_ROPE_UP) },
      { USE_AREA(AREA_SOUND_LOCK) } },
    { "Climb the rope; hear the queen out", WT_REQUIRED,
      { FLAG(FLAG_ROPE_UP) },
      { USE_AREA(AREA_ROPE) } },
    { "Put the machine above the queen to work", WT_REQUIRED,
      { SCENE_PAST(SCENE_HIVE) },
      { USE_OBJECT(OBJECT_MACHINE_PART) } }
};

const struct wt_chapter g_wt_chapter6 = {
    6, "The Hive", SCENE_HIVE, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])), NULL, 0
};
