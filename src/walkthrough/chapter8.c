/*
 * walkthrough/chapter8.c - chapter 8, the lost village (SCN.012). Its
 * end, the hole under the statue, leads to the maze (SCN.016), which is
 * chapter 9's first scene.
 *
 * Checked in SCN.012's 197 scripts and the encounters' own scripts (the
 * decomp/scripts dump; its JMP_ISSET / JMP_NOTSET names are wrong:
 * "select" 0 jumps when the flag is set):
 * - 24 the oracle in the cave (area 1354): encounter 18. 15 the cave's
 *   way out (area 1344, walked into): flag 528 cleared, the village.
 * - The six dead warriors are lights that fade in and out every 10 s
 *   (chapters/chapter8.c); each one's area is there to use while he
 *   shows. Their encounters (26 .. 31) add 1 to variable 45 the first
 *   time "Name" is asked.
 * - 46 the statue over the lava (area 1425): pushed, the bridge to the
 *   water temple (flag 771).
 * - 130 the bowl by the huts (area 2201): item 2, flag 947.
 * - 26 the stonemason (area 1381, in hut 4): encounter 21. "Daughter"
 *   sets 554; with Tepictoc's "Gift" asked (variable 31) "Necklace"
 *   shows, and once asked (variable 33) Tepictoc's "Necklace" sets 553.
 * - 37 the totem by Tepictoc (area 1405, with 553): pushed over, a
 *   bridge (542). 79 onto it (area 1801), 124 off (area 2126); 38 and 39
 *   the wind temple's stairs (areas 1407, 1408).
 * - 61 the boulders (area 1417, with 554): 555. 77 walked into (area
 *   1462): the first time movie 41, the daughter comes home (139); then
 *   the temple's inside (541).
 * - 105 .. 110 the gongs (areas 2049 .. 2054): each one rings while the
 *   one before it still sounds, largest to smallest; the last breaks the
 *   crystal (859). 111 the wind totem (area 2065): item 5, flag 860.
 * - 98 the witch, Tezacatl (area 1359): encounter 20; "Pod" sets 996,
 *   "Rite" variable 30. Holding the pod, "Have Pod" (1150) gives it:
 *   movie 42, flag 136. 112 the dying witch (area 2068): "Mask" sets
 *   138.
 * - 26 the stonemason again: with 139 and variable 30 "Warrior" shows,
 *   then "Names" with variable 45 at 6; the six names from the youngest
 *   to the eldest set 842 .. 846 and 134, and the rite plays (899).
 * - 66 the Pod of Might over the lava (area 1423, with 134 and 996):
 *   object 2500 hands item 1 (flag 815).
 * - 113 the pool of blood (area 2071, with 138): the bowl (item 2)
 *   filled, item 3, flag 861. 10 the witch's hut (area 1317, walked
 *   into, 610); 128 the heart there (area 2157): item 4, flag 921.
 * - 116 the water temple's wall (area 1785): a remark, then puzzle 14
 *   (619). 78 the plate (area 1786) opens the temple (620, 622); 88
 *   inside (area 1402): 540. 115 the ruby fish (area 2073): item 8,
 *   863; 129 the water totem (area 2168): item 6, 926.
 * - 83 / 84 the jaguar temple's bowls (areas 1968, 1969): the heart in
 *   the first (756) and the blood in the second (757) set 862. 36 the
 *   temple's door (area 1400, walked into): 539. 176 the wheels' wall
 *   (area 2647): 1139; 183 .. 189 the wheels (objects 2113 .. 2119)
 *   turn a step each; all right, 866. 121 the jaguar totem (area 2115):
 *   item 7, 873; with the wall solved (678) script 126, the light beam:
 *   867.
 * - 118 .. 120 the totems in their holes (areas 2092, 2093, 2095): 868
 *   .. 870; the last one breaks the statue (871) and Olmec, on the hole
 *   (area 2673, script 181), falls: movie 43 and SCN.016.
 */

#include "../walkthrough_int.h"

enum {
    ITEM_POD = 1,
    ITEM_BOWL = 2,
    ITEM_BLOOD = 3,
    ITEM_HEART = 4,
    ITEM_WIND_TOTEM = 5,
    ITEM_WATER_TOTEM = 6,
    ITEM_JAGUAR_TOTEM = 7
};

enum {
    AREA_ORACLE = 1354,
    AREA_CAVE_DOWN_LEFT = 1348,
    AREA_CAVE_UP_RIGHT = 1349,
    AREA_CAVE_DOWN_RIGHT = 1350,
    AREA_CAVE_UP_RIGHT_2 = 1351,
    AREA_CAVE_DOWN_FORWARD = 1352,
    AREA_CAVE_UP_FORWARD = 1353,
    AREA_QUETZALCOATL = 1355,
    AREA_STAIRS_Q_UP = 1326,
    AREA_STAIRS_Q_DOWN = 1327,
    AREA_JAGUAR_STAIRS_UP = 1328,
    AREA_JAGUAR_STAIRS_DOWN = 1329,
    AREA_ROCK_DOWN = 1356,      /* "102": the rock walk down to the altar */
    AREA_LAVA_STATUE = 1425,
    AREA_HUITZILOP = 2034,
    AREA_CENTEOTL = 2038,
    AREA_MIXCOATL = 2035,
    AREA_OMETOCH = 2037,
    AREA_TEPICTOC = 1409,
    AREA_XILONEN = 2036,
    AREA_OLD_WOMAN = 2013,
    AREA_BOWL = 2201,
    AREA_MASONS_WIFE = 1387,
    AREA_WIDOW = 1388,
    AREA_STONEMASON = 1381,
    AREA_PUSH_TOTEM = 1405,
    AREA_ONTO_TOTEM = 1801,
    AREA_OFF_TOTEM = 2126,
    AREA_WIND_STAIRS_UP = 1407,
    AREA_WIND_STAIRS_DOWN = 1408,
    AREA_BOULDERS = 1417,
    AREA_GONG_1 = 2050,
    AREA_GONG_2 = 2049,
    AREA_GONG_3 = 2052,
    AREA_GONG_4 = 2051,
    AREA_GONG_5 = 2053,
    AREA_GONG_6 = 2054,
    AREA_WIND_TOTEM = 2065,
    AREA_DAUGHTER = 2011,
    AREA_WITCH = 1359,
    AREA_POD = 1423,
    AREA_DYING_WITCH = 2068,
    AREA_POOL_OF_BLOOD = 2071,
    AREA_HEART = 2157,
    AREA_WATER_WALL = 1785,
    AREA_RUBY_FISH = 2073,
    AREA_WATER_TOTEM = 2168,    /* named "Wind Totem" in the data */
    AREA_BOWL_1 = 1968,
    AREA_BOWL_2 = 1969,
    AREA_WHEELS_WALL = 2647,
    AREA_JAGUAR_TOTEM = 2115,
    AREA_HOLE_JAGUAR = 2092,
    AREA_HOLE_WATER = 2093,
    AREA_HOLE_WIND = 2095,
    OBJECT_WHEEL_1 = 2113       /* .. 2119 */
};

enum {
    FLAG_IN_CAVE = 528,
    FLAG_LAVA_BRIDGE = 771,
    FLAG_BOWL = 947,
    FLAG_DAUGHTER_DEAD = 554,   /* the stonemason heard of her */
    FLAG_NECKLACE = 553,        /* Tepictoc lets Olmec by */
    FLAG_TOTEM_DOWN = 542,
    FLAG_BOULDERS = 555,
    FLAG_DAUGHTER_HOME = 139,
    FLAG_IN_WIND_TEMPLE = 541,
    FLAG_CRYSTAL_BROKEN = 859,
    FLAG_WIND_TOTEM = 860,
    FLAG_POD_TOLD = 996,
    FLAG_RITE_PASSED = 134,
    FLAG_POD = 815,
    FLAG_POD_GIVEN = 136,
    FLAG_MASK_TOLD = 138,
    FLAG_BLOOD = 861,
    FLAG_HEART = 921,
    FLAG_WALL_SOLVED = 619,
    FLAG_IN_WATER_TEMPLE = 540,
    FLAG_RUBY_FISH = 863,
    FLAG_WATER_TOTEM = 926,
    FLAG_HEART_IN_BOWL = 756,
    FLAG_JAGUAR_OPEN = 862,
    FLAG_IN_JAGUAR_TEMPLE = 539,
    FLAG_WHEELS_SEEN = 1139,
    FLAG_WHEELS_RIGHT = 866,
    FLAG_JAGUAR_TOTEM = 873,
    FLAG_LIGHT_BEAM = 867,
    FLAG_JAGUAR_PLACED = 868,
    FLAG_WATER_PLACED = 869,
    FLAG_WIND_PLACED = 870,
    SCENE_VILLAGE = 12
};

enum {
    ENCOUNTER_ORACLE = 18,
    ENCOUNTER_QUETZALCOATL = 19,
    ENCOUNTER_MASONS_WIFE = 22,
    ENCOUNTER_DAUGHTER = 23,
    ENCOUNTER_WIDOW = 24,
    ENCOUNTER_OLD_WOMAN = 25,
    ENCOUNTER_TEPICTOC = 26,
    ENCOUNTER_CENTEOTL = 27,
    ENCOUNTER_HUITZILOP = 28,
    ENCOUNTER_MIXCOATL = 29,
    ENCOUNTER_OMETOCH = 30,
    ENCOUNTER_XILONEN = 31
};

/* Keywords: the necklace (Tepictoc), the witch's pod, and the
 * stonemason's test, its names from the youngest to the eldest. */
enum {
    KW_NECKLACE = 168,
    KW_HAVE_POD = 164,
    KW_WARRIOR = 161,
    KW_NAMES = 169,
    KW_TEPICTOC = 171,
    KW_CENTEOTL = 172,
    KW_HUITZILOP = 173,
    KW_MIXCOATL = 174,
    KW_OMETOCH = 175,
    KW_XILONEN = 176
};

/* Puzzle 14's parts (src/puzzles/fisherman.c): the six panels from the
 * left, pressed in the creed's order (sun, spear, waves, fish, basket,
 * fisherman). */
enum { PANEL_0, PANEL_1, PANEL_2, PANEL_3, PANEL_4, PANEL_5 };

/* The wheels turn a step at a time through 8 resting frames (0, 4, 8,
 * 12, 16, 19, 23, 27; chapters/chapter8.c); from 0 they are right after
 * 0, 1, 2, 3, 4, 6 and 7 steps. */
#define WHEEL(n) USE_OBJECT(OBJECT_WHEEL_1 + (n))

/* Where the walks go: the cave's way out, the huts' doorways (walked
 * into, they show the inside and make its floor walkable), the witch's
 * hut, the doors of the wind, water and jaguar temples. */
enum {
    CAVE_EXIT_X = 90, CAVE_EXIT_Y = 1150,
    HUT_1_DOOR_X = 1587, HUT_1_DOOR_Y = 960,
    HUT_2_DOOR_X = 1680, HUT_2_DOOR_Y = 771,
    HUT_3_DOOR_X = 1690, HUT_3_DOOR_Y = 765,
    HUT_4_DOOR_X = 1895, HUT_4_DOOR_Y = 778,
    WITCH_HUT_DOOR_X = 120, WITCH_HUT_DOOR_Y = 720,
    WIND_DOOR_X = 2068, WIND_DOOR_Y = 1128,
    WATER_PLATE_X = 1570, WATER_PLATE_Y = 288,
    WATER_IN_X = 1555, WATER_IN_Y = 275,
    JAGUAR_DOOR_X = 520, JAGUAR_DOOR_Y = 938,
    LIGHT_BEAM_WAIT = 100
};

static const struct wt_step s_steps[] = {
    { "Talk to Teteo, the oracle in the cave", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_ORACLE) },
      { ASK_ALL, USE_AREA(AREA_ORACLE) } },
    { "Climb the stairs out of the cave", WT_REQUIRED,
      { FLAG_CLEAR(FLAG_IN_CAVE) },
      { WALK(CAVE_EXIT_X, CAVE_EXIT_Y) } },
    { "Ask the dead warrior by the waterfall his name: Huitzilop", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_HUITZILOP) },
      { ASK_ALL, USE_AREA(AREA_HUITZILOP) } },
    { "Talk to Quetzalcoatl", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_QUETZALCOATL) },
      { ASK_ALL, USE_AREA(AREA_QUETZALCOATL) } },
    { "Push the statue over the lava: a bridge", WT_REQUIRED,
      { FLAG(FLAG_LAVA_BRIDGE) },
      { USE_AREA(AREA_LAVA_STATUE) } },
    { "Ask the dead warrior by the water temple: Centeotl", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_CENTEOTL) },
      { ASK_ALL, USE_AREA(AREA_CENTEOTL) } },
    { "Ask the dead warrior by the altar: Mixcoatl", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_MIXCOATL) },
      { ASK_ALL, USE_AREA(AREA_MIXCOATL) } },
    { "Ask the dead warrior further down: Ometoch", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_OMETOCH) },
      { ASK_ALL, USE_AREA(AREA_OMETOCH) } },
    { "Ask the dead warrior by the totem: Tepictoc, and his test", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_TEPICTOC) },
      { ASK_ALL, USE_AREA(AREA_TEPICTOC) } },
    { "Ask the dead warrior by the jaguar temple: Xilonen", WT_REQUIRED,
      { ENCOUNTER_RAN(ENCOUNTER_XILONEN) },
      { ASK_ALL, USE_AREA(AREA_XILONEN) } },
    { "Talk to the old woman by the huts", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_OLD_WOMAN) },
      { ASK_ALL, USE_AREA(AREA_OLD_WOMAN) } },
    { "Take the bowl", WT_REQUIRED,
      { FLAG(FLAG_BOWL) },
      { USE_AREA(AREA_BOWL) } },
    { "Talk to the stonemason's wife", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_MASONS_WIFE) },
      { WALK(HUT_3_DOOR_X, HUT_3_DOOR_Y), ASK_ALL, USE_AREA(AREA_MASONS_WIFE) } },
    { "Talk to Tepictoc's widow", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_WIDOW) },
      { WALK(HUT_2_DOOR_X, HUT_2_DOOR_Y), ASK_ALL, USE_AREA(AREA_WIDOW) } },
    { "Talk to the stonemason: his daughter, the necklace", WT_REQUIRED,
      { FLAG(FLAG_DAUGHTER_DEAD) },
      { WALK(HUT_4_DOOR_X, HUT_4_DOOR_Y), ASK_ALL, USE_AREA(AREA_STONEMASON) } },
    { "Tell Tepictoc of the necklace", WT_REQUIRED,
      { FLAG(FLAG_NECKLACE) },
      { USE_AREA(AREA_TEPICTOC), KEYWORD(KW_NECKLACE) } },
    { "Push the totem over: a bridge", WT_REQUIRED,
      { FLAG(FLAG_TOTEM_DOWN) },
      { USE_AREA(AREA_PUSH_TOTEM) } },
    { "Push the boulders from the wind temple", WT_REQUIRED,
      { FLAG(FLAG_BOULDERS) },
      { USE_AREA(AREA_BOULDERS) } },
    { "Enter the wind temple: the daughter comes home", WT_REQUIRED,
      { FLAG(FLAG_DAUGHTER_HOME) },
      { WALK(WIND_DOOR_X, WIND_DOOR_Y) } },
    { "Enter the wind temple again", WT_REQUIRED,
      { FLAG(FLAG_IN_WIND_TEMPLE), FLAG(FLAG_WIND_TOTEM) },
      { WALK(WIND_DOOR_X, WIND_DOOR_Y) } },
    { "Strike the gongs from the largest to the smallest", WT_REQUIRED,
      { FLAG(FLAG_CRYSTAL_BROKEN) },
      { USE_AREA(AREA_GONG_1), USE_AREA(AREA_GONG_2), USE_AREA(AREA_GONG_3),
        USE_AREA(AREA_GONG_4), USE_AREA(AREA_GONG_5), USE_AREA(AREA_GONG_6) } },
    { "Take the wind totem", WT_REQUIRED,
      { FLAG(FLAG_WIND_TOTEM) },
      { USE_AREA(AREA_WIND_TOTEM) } },
    { "Talk to the daughter in the first hut", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENCOUNTER_DAUGHTER) },
      { WALK(HUT_1_DOOR_X, HUT_1_DOOR_Y), ASK_ALL, USE_AREA(AREA_DAUGHTER) } },
    { "Talk to Tezacatl the witch: the pod, the rite", WT_REQUIRED,
      { FLAG(FLAG_POD_TOLD) },
      { ASK_ALL, USE_AREA(AREA_WITCH) } },
    { "Undergo the stonemason's test: the warriors from youngest to eldest", WT_REQUIRED,
      { FLAG(FLAG_RITE_PASSED) },
      { WALK(HUT_4_DOOR_X, HUT_4_DOOR_Y), USE_AREA(AREA_STONEMASON), KEYWORD(KW_WARRIOR),
        KEYWORD(KW_NAMES), KEYWORD(KW_XILONEN), KEYWORD(KW_OMETOCH), KEYWORD(KW_TEPICTOC),
        KEYWORD(KW_CENTEOTL), KEYWORD(KW_HUITZILOP), KEYWORD(KW_MIXCOATL) } },
    { "Walk over the lava to the Pod of Might", WT_REQUIRED,
      { FLAG(FLAG_POD) },
      { USE_AREA(AREA_POD) } },
    { "Give the pod to Tezacatl", WT_REQUIRED,
      { FLAG(FLAG_POD_GIVEN) },
      { USE_AREA(AREA_WITCH), KEYWORD(KW_HAVE_POD) } },
    { "Talk to the dying witch: the mask", WT_REQUIRED,
      { FLAG(FLAG_MASK_TOLD) },
      { ASK_ALL, USE_AREA(AREA_DYING_WITCH) } },
    { "Fill the bowl with his blood", WT_REQUIRED,
      { FLAG(FLAG_BLOOD) },
      { ITEM_ON_AREA(ITEM_BOWL, AREA_POOL_OF_BLOOD) } },
    { "Take the crystal heart from his hut", WT_REQUIRED,
      { FLAG(FLAG_HEART) },
      { WALK(WITCH_HUT_DOOR_X, WITCH_HUT_DOOR_Y), USE_AREA(AREA_HEART) } },
    { "Press the water temple's carvings in the fisherman's creed", WT_REQUIRED,
      { FLAG(FLAG_WALL_SOLVED) },
      { OPEN_PUZZLE(AREA_WATER_WALL), PRESS(PANEL_4, 1), PRESS(PANEL_2, 1), PRESS(PANEL_0, 1),
        PRESS(PANEL_1, 1), PRESS(PANEL_5, 1), PRESS(PANEL_3, 1) } },
    { "Enter the water temple", WT_REQUIRED,
      { FLAG(FLAG_IN_WATER_TEMPLE), FLAG(FLAG_WATER_TOTEM) },
      { WALK(WATER_PLATE_X, WATER_PLATE_Y), WALK(WATER_IN_X, WATER_IN_Y) } },
    { "Take the ruby fish", WT_OPTIONAL,
      { FLAG(FLAG_RUBY_FISH) },
      { USE_AREA(AREA_RUBY_FISH) } },
    { "Take the water totem", WT_REQUIRED,
      { FLAG(FLAG_WATER_TOTEM) },
      { USE_AREA(AREA_WATER_TOTEM) } },
    { "Put the heart in the jaguar temple's first bowl", WT_REQUIRED,
      { FLAG(FLAG_HEART_IN_BOWL) },
      { ITEM_ON_AREA(ITEM_HEART, AREA_BOWL_1) } },
    { "Put the blood in the second bowl: the temple opens", WT_REQUIRED,
      { FLAG(FLAG_JAGUAR_OPEN) },
      { ITEM_ON_AREA(ITEM_BLOOD, AREA_BOWL_2) } },
    { "Enter the jaguar temple", WT_REQUIRED,
      { FLAG(FLAG_IN_JAGUAR_TEMPLE), FLAG(FLAG_JAGUAR_TOTEM) },
      { WALK(JAGUAR_DOOR_X, JAGUAR_DOOR_Y) } },
    { "Look at the wheels on the wall", WT_REQUIRED,
      { FLAG(FLAG_WHEELS_SEEN) },
      { USE_AREA(AREA_WHEELS_WALL) } },
    { "Turn the wheels to the symbols of the stairs", WT_REQUIRED,
      { FLAG(FLAG_WHEELS_RIGHT) },
      { WHEEL(1),
        WHEEL(2), WHEEL(2),
        WHEEL(3), WHEEL(3), WHEEL(3),
        WHEEL(4), WHEEL(4), WHEEL(4), WHEEL(4),
        WHEEL(5), WHEEL(5), WHEEL(5), WHEEL(5), WHEEL(5), WHEEL(5),
        WHEEL(6), WHEEL(6), WHEEL(6), WHEEL(6), WHEEL(6), WHEEL(6), WHEEL(6) } },
    { "Take the jaguar totem", WT_REQUIRED,
      { FLAG(FLAG_JAGUAR_TOTEM) },
      { USE_AREA(AREA_JAGUAR_TOTEM) } },
    { "The light beam points out the statue's holes", WT_REQUIRED,
      { FLAG(FLAG_LIGHT_BEAM) },
      { WAIT(LIGHT_BEAM_WAIT) } },
    { "Put the jaguar totem in its hole", WT_REQUIRED,
      { FLAG(FLAG_JAGUAR_PLACED), SCENE_PAST(SCENE_VILLAGE) },
      { ITEM_ON_AREA(ITEM_JAGUAR_TOTEM, AREA_HOLE_JAGUAR) } },
    { "Put the water totem in its hole", WT_REQUIRED,
      { FLAG(FLAG_WATER_PLACED), SCENE_PAST(SCENE_VILLAGE) },
      { ITEM_ON_AREA(ITEM_WATER_TOTEM, AREA_HOLE_WATER) } },
    { "Put the wind totem in its hole: Olmec falls into the maze", WT_REQUIRED,
      { SCENE_PAST(SCENE_VILLAGE) },
      { ITEM_ON_AREA(ITEM_WIND_TOTEM, AREA_HOLE_WIND) } }
};

/* The stairs: the cave's (scripts 18 .. 23), the way up to Quetzalcoatl
 * and down (11, 12), the jaguar temple's (13, 14), the rock walk down to
 * the altar (25), onto the fallen totem and off (79, 124), the wind
 * temple's (38, 39). Where each area is walked into, and where its
 * script leaves Olmec (after its own walk, which it makes with the
 * area's flag held). */
static const struct wt_link s_links[] = {
    { AREA_CAVE_DOWN_LEFT, 534, 1052, 417, 1141 },
    { AREA_CAVE_UP_RIGHT, 443, 1138, 544, 1040 },
    { AREA_CAVE_DOWN_RIGHT, 269, 947, 232, 1068 },
    { AREA_CAVE_UP_RIGHT_2, 238, 1057, 275, 943 },
    { AREA_CAVE_DOWN_FORWARD, 310, 1138, 262, 1211 },
    { AREA_CAVE_UP_FORWARD, 265, 1201, 313, 1129 },
    { AREA_STAIRS_Q_UP, 666, 541, 490, 333 },
    { AREA_STAIRS_Q_DOWN, 508, 338, 678, 578 },
    { AREA_JAGUAR_STAIRS_UP, 794, 1285, 552, 961 },
    { AREA_JAGUAR_STAIRS_DOWN, 559, 963, 826, 1272 },
    { AREA_ROCK_DOWN, 447, 318, 768, 543 },
    { AREA_ONTO_TOTEM, 1305, 1170, 1444, 1154 },
    { AREA_OFF_TOTEM, 1415, 1150, 1295, 1126 },
    { AREA_WIND_STAIRS_UP, 1636, 1198, 2041, 1141 },
    { AREA_WIND_STAIRS_DOWN, 2028, 1144, 1612, 1186 }
};

const struct wt_chapter g_wt_chapter8 = {
    8, "The Lost Village and the Maze", SCENE_VILLAGE, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
