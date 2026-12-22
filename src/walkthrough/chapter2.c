/*
 * walkthrough/chapter2.c - chapter 2, the innocent abandoned (SCN.006).
 * See docs/walkthrough.md.
 */

#include "../walkthrough_int.h"

/* The player's items in this chapter (the scripts' opcodes 0x22 .. 0x24). */
enum {
    ITEM_CROWBAR = 1,
    ITEM_PIG = 2,
    ITEM_ROCK = 3,
    ITEM_SHOVEL = 4,
    ITEM_GAS_CAN = 5,
    ITEM_CABLE = 6,
    ITEM_CROSS = 7,
    ITEM_WRENCH = 8,
    ITEM_HOSE = 9,
    ITEM_KEY = 10,
    ITEM_FISHING_ROD = 11
};

enum {
    ACTOR_MEG = 1,
    ACTOR_LUMPY = 2,
    AREA_BILLY = 0x146,
    AREA_JESSIE = 0x147,
    AREA_RIDE_PIG = 0x1ED,
    AREA_GET_PIG = 0x34E,
    AREA_MARTY = 0x2A9,
    AREA_DENNIS = 0x2E0,
    AREA_EILEEN = 0x2C1,
    AREA_SAILOR_BOY = 0x2E1,
    AREA_SUCKER_BOY = 0x2E2,
    AREA_FISHER_BOY = 0x2E4,
    AREA_OPEN_SHED = 0x2DD,
    AREA_CROWBAR = 0x1F0,
    AREA_FIND_BARREL = 0x2E7,
    AREA_SCHOOL_DOOR = 0x13F,
    AREA_FIND_DENNIS = 0x9A4,
    AREA_ROCK = 0xA61,
    AREA_BELL = 0x2DE,
    AREA_FIND_SUCKER = 0x2EE,
    AREA_FIND_EILEEN = 0x2E9,
    AREA_JED_DOOR = 0x2D9,
    AREA_FIND_SAILOR = 0x2ED,
    AREA_SHOVEL = 0x318,
    AREA_DIG = 0x2F6,
    AREA_DENNIS_STATUE = 0x2F5,
    AREA_STORE_DOOR = 0x355,
    AREA_GAS_CAN = 0x313,
    AREA_PIG_ON_WATER = 0x1F6,
    AREA_MARIA = 0x39E,
    AREA_PATCH_GATE = 0x1F4,
    AREA_SCYTHE = 0x373,
    AREA_PUMPKIN_1 = 0x3A6,     /* 0x3A6 .. 0x3AC: the seven pumpkins */
    AREA_BARN_DOOR = 0x2DC,
    AREA_MOTHER = 0x316,
    AREA_WRENCH = 0xA0C,
    AREA_PLANK = 0xA73,
    AREA_HOSE = 0x2FA,
    AREA_GAS_LID = 0x2FC,
    AREA_HOSE_ON_CAR = 0x2FD,
    AREA_CAN_ON_HOSE = 0x2FE,
    AREA_FISHING_ROD = 0x317,
    AREA_CROSS = 0x34A,
    AREA_PUT_GAS = 0x311,
    AREA_CROSS_IN_MOTHER = 0x30C,
    AREA_ATTACH_CORD = 0x30E,
    AREA_GET_CORD = 0x30F,
    AREA_CROSS_FOR_CORD = 0x310,
    AREA_TURN_ON_GEN = 0x1EF,
    AREA_PORTAL = 0xA22,        /* script 185: scene 7 */
    OBJECT_GATE = 0x1E5,
    OBJECT_HOOD = 0x3D7,
    OBJECT_ENGINE = 0x3BC,
    OBJECT_EASTER_EGG = 0xC01,  /* "Travis, status quo", script 196 */
    ACTOR_SCARECROW = 11,
    ACTOR_CROW_1 = 13,          /* 13 .. 21 */
    ACTOR_CROW_9 = 21
};

enum {
    FLAG_MET_KIDS = 429,
    FLAG_TTT_WON = 114,
    FLAG_PIG_BROKEN = 54,
    FLAG_PIG_TAKEN = 55,
    FLAG_CEMETERY_SEEN = 431,
    FLAG_KIDS_HIDDEN = 157,
    FLAG_SHED_OPEN = 149,
    FLAG_CROWBAR_TAKEN = 33,
    FLAG_LUMPY_FOUND = 130,
    FLAG_SCHOOL_OPEN = 35,
    FLAG_DENNIS_FOUND = 160,
    FLAG_ROCK_TAKEN = 153,
    FLAG_BELL_RUNG = 177,
    FLAG_SUCKER_FOUND = 133,
    FLAG_EILEEN_FOUND = 131,
    FLAG_JED_DOOR_OPEN = 147,
    FLAG_SAILOR_FOUND = 132,
    FLAG_CAROL_MISSING = 170,   /* Dennis said so: the shovel can be taken */
    FLAG_SHOVEL_TAKEN = 194,
    FLAG_CAROL_FOUND = 128,
    FLAG_STORE_OPEN = 48,
    FLAG_SHED_SHOWN = 18,       /* the shed's walls faded (scripts 16 and 35) */
    FLAG_INTERIOR_SHOWN = 30,   /* some building's walls faded */
    FLAG_CAN_TAKEN = 191,
    FLAG_PIG_IN_WATER = 53,
    FLAG_LOCK_OPEN = 52,
    FLAG_ARMED = 236,           /* the scythe in hand: Max is actor 10 */
    FLAG_SCARECROW_UP = 462,
    FLAG_TENDRILS = 169,
    FLAG_GATE_OPEN = 50,
    FLAG_HOOD_OPEN = 150,
    FLAG_CABLE_TAKEN = 151,
    FLAG_BARN_OPEN = 148,
    FLAG_MOTHER_THREW = 162,
    FLAG_WRENCH_TAKEN = 192,
    FLAG_PLANK_DOWN = 51,
    FLAG_HOSE_TAKEN = 181,
    FLAG_LID_OPEN = 171,
    FLAG_HOSE_IN = 172,
    FLAG_CAN_FULL = 186,
    FLAG_ROD_TAKEN = 193,
    FLAG_CROSS_TAKEN = 216,
    FLAG_GAS_IN = 165,
    FLAG_CROSS_IN = 168,
    FLAG_CORD_ON_GEN = 163,
    FLAG_CORD_ON_CROSS = 164,
    FLAG_MOTHER_DEAD = 166,        /* set as it steps down, clear once it is dead */
    FLAG_PUMPKIN_DEAD = 270,    /* 270 .. 276: pumpkin k (area 0x3A6 + k) dead */    /* script 153 (area 0x488): it stepped down */
    ENC_JESSIE = 3,
    ENC_BILLY = 4,
    ENC_MARIA = 5,
    ENC_MEG = 6,
    ENC_MARTY = 7,
    ENC_LUMPY = 8,
    ENC_DENNIS = 9,
    ENC_EILEEN = 10,
    ENC_SAILOR_BOY = 11,
    ENC_SUCKER_BOY = 12,
    ENC_FISHER_BOY = 13
};

/* Where the walks go. */
enum {
    KIDS_X = 876, KIDS_Y = 770,             /* area 0x345, script 106: movie 4 */
    CEMETERY_X = 1300, CEMETERY_Y = 1100,   /* area 0xB9, script 44: movie 6 */
    SHED_X = 1555, SHED_Y = 1184,           /* area 0xEB, script 16 */
    YARD_X = 1409, YARD_Y = 1260,           /* out of the shed: flag 30 clear */
    SCHOOL_X = 249, SCHOOL_Y = 778,         /* area 0xE3, script 159 */
    CHURCH_X = 441, CHURCH_Y = 515,         /* area 0xDA, script 12 */
    JED_X = 1500, JED_Y = 202,              /* area 0xEF, script 18 */
    STORE_X = 1371, STORE_Y = 674,          /* area 0xE7, script 14 */
    /* The path's east bend (area 0xD2) by its east side: straight up its
     * west side a walk stops at the corner (2776, 765). */
    PATCH_BEND_X = 2784, PATCH_BEND_Y = 720,
    PATCH_SOUTH_X = 2336, PATCH_SOUTH_Y = 216,  /* open ground, below the pumpkins */
    SCARECROW_X = 2476, SCARECROW_Y = 110,  /* area 0x488, script 153 */
    SCENE_TOWN = 6
};

/* The lock's parts (src/puzzles/lock.c): the wheels' upper halves turn
 * them a notch down, the lower halves a notch up. */
enum { LOCK_UP_1 = 0, LOCK_UP_2 = 1, LOCK_UP_3 = 2 };
#define FIGHT_WAIT 600  /* frames the scarecrow has to come and swing */
#define NOTCH WAIT(80)  /* a wheel settles on its notch (a press meanwhile is lost) */

static const struct wt_step s_steps[] = {
    { "Meet the children by the statue", WT_REQUIRED,
      { FLAG(FLAG_MET_KIDS) },
      { WALK(KIDS_X, KIDS_Y) } },
    { "Talk to Meg, skipping rope", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_MEG) },
      { ASK_ALL, USE_ACTOR(ACTOR_MEG), USE_ACTOR(ACTOR_MEG) } },
    { "Talk to Billy", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_BILLY) },
      { ASK_ALL, USE_AREA(AREA_BILLY), USE_AREA(AREA_BILLY) } },
    /* Jessie (O) wins or blocks when she can, else goes at random: X
     * takes the first free field of this order, which wins two games in
     * five (a model of her moves); drawn games are left with B. */
    { "Beat Jessie at tic tac toe", WT_REPEAT,
      { FLAG(FLAG_TTT_WON) },
      { ASK_ALL, OPEN_PUZZLE(AREA_JESSIE),
        PART(0), PART(2), PART(1), PART(4), PART(6), PART(8), PART(7), PART(5), PART(3) } },
    { "Ride the pig until it breaks", WT_REQUIRED,
      { FLAG(FLAG_PIG_BROKEN) },
      { USE_AREA(AREA_RIDE_PIG) } },
    { "Take the spring pig", WT_REQUIRED,
      { FLAG(FLAG_PIG_TAKEN) },
      { USE_AREA(AREA_GET_PIG) } },
    { "Talk to Marty on the porch", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_MARTY) },
      { ASK_ALL, USE_AREA(AREA_MARTY), USE_AREA(AREA_MARTY) } },
    /* ScummVM #13577: the general store's door open too early. Without
     * the key the door's script only remarks (speech 370): flag 48 stays
     * clear, so the doorway's area (0xE7, script 14) fades no walls. */
    { "Bug check: the store's door stays shut without its key", WT_BUG_CHECK,
      { FLAG_CLEAR(FLAG_STORE_OPEN), AREA_ON(AREA_STORE_DOOR), PLAYER_FREE },
      { USE_AREA(AREA_STORE_DOOR), USE_AREA(AREA_STORE_DOOR) } },
    /* ScummVM #13147: the town's Easter egg, object 0xC01 (script 196:
     * the publisher's head). */
    { "Bug check: the Easter egg can be triggered", WT_BUG_CHECK,
      { PLAYER_FREE },
      { USE_OBJECT(OBJECT_EASTER_EGG) } },
    { "Walk into the cemetery", WT_REQUIRED,
      { FLAG(FLAG_CEMETERY_SEEN) },
      { WALK(CEMETERY_X, CEMETERY_Y) } },
    { "Talk to Eileen", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_EILEEN) },
      { ASK_ALL, USE_AREA(AREA_EILEEN), USE_AREA(AREA_EILEEN) } },
    { "Talk to the sailor boy", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_SAILOR_BOY) },
      { ASK_ALL, USE_AREA(AREA_SAILOR_BOY), USE_AREA(AREA_SAILOR_BOY) } },
    { "Talk to the boy with the sucker", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_SUCKER_BOY) },
      { ASK_ALL, USE_AREA(AREA_SUCKER_BOY), USE_AREA(AREA_SUCKER_BOY) } },
    { "Talk to Lumpy", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_LUMPY) },
      { ASK_ALL, USE_ACTOR(ACTOR_LUMPY), USE_ACTOR(ACTOR_LUMPY) } },
    { "Dennis starts a game of hide and seek", WT_REQUIRED,
      { FLAG(FLAG_KIDS_HIDDEN) },
      { ASK_ALL, USE_AREA(AREA_DENNIS), USE_AREA(AREA_DENNIS) } },
    { "Open the shed", WT_REQUIRED,
      { FLAG(FLAG_SHED_OPEN) },
      { USE_AREA(AREA_OPEN_SHED) } },
    { "Take the crowbar in the shed", WT_REQUIRED,
      { FLAG(FLAG_CROWBAR_TAKEN) },
      { WALK(SHED_X, SHED_Y), USE_AREA(AREA_CROWBAR) } },
    /* docs/bugs.md, "buildings no longer open": in and out of the shed
     * many times. Its walls must still fade (flags 18 and 30, script 16)
     * and the yard's script (35) bring them back. */
    { "Bug check: the shed's walls still fade after many visits", WT_BUG_CHECK,
      { FLAG(FLAG_SHED_SHOWN), FLAG(FLAG_INTERIOR_SHOWN), PLAYER_FREE },
      { WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y), WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y),
        WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y), WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y),
        WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y), WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y),
        WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y), WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y),
        WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y), WALK(YARD_X, YARD_Y), WALK(SHED_X, SHED_Y) } },
    { "Find Lumpy in the barrel", WT_REQUIRED,
      { FLAG(FLAG_LUMPY_FOUND) },
      { WALK(YARD_X, YARD_Y), USE_AREA(AREA_FIND_BARREL) } },
    { "Talk to the boy fishing on the beach", WT_OPTIONAL,
      { ENCOUNTER_RAN(ENC_FISHER_BOY) },
      { ASK_ALL, USE_AREA(AREA_FISHER_BOY), USE_AREA(AREA_FISHER_BOY) } },
    { "Open the school's door with the crowbar", WT_REQUIRED,
      { FLAG(FLAG_SCHOOL_OPEN) },
      { ITEM_ON_AREA(ITEM_CROWBAR, AREA_SCHOOL_DOOR) } },
    { "Find Dennis in the school", WT_REQUIRED,
      { FLAG(FLAG_DENNIS_FOUND) },
      { WALK(SCHOOL_X, SCHOOL_Y), USE_AREA(AREA_FIND_DENNIS) } },
    { "Take a rock by the church", WT_REQUIRED,
      { FLAG(FLAG_ROCK_TAKEN) },
      { USE_AREA(AREA_ROCK) } },
    { "Ring the church bell with the rock", WT_REQUIRED,
      { FLAG(FLAG_BELL_RUNG) },
      { ITEM_ON_AREA(ITEM_ROCK, AREA_BELL) } },
    { "Find the sucker boy in the church", WT_REQUIRED,
      { FLAG(FLAG_SUCKER_FOUND) },
      { WALK(CHURCH_X, CHURCH_Y), USE_AREA(AREA_FIND_SUCKER) } },
    { "Find Eileen in the tree", WT_REQUIRED,
      { FLAG(FLAG_EILEEN_FOUND) },
      { USE_AREA(AREA_FIND_EILEEN) } },
    { "Open the door of the wooden house", WT_REQUIRED,
      { FLAG(FLAG_JED_DOOR_OPEN) },
      { USE_AREA(AREA_JED_DOOR) } },
    { "Find the sailor boy under the bed", WT_REQUIRED,
      { FLAG(FLAG_SAILOR_FOUND) },
      { WALK(JED_X, JED_Y), USE_AREA(AREA_FIND_SAILOR) } },
    { "Ask Dennis for the key: Carol is still hidden", WT_REQUIRED,
      { FLAG(FLAG_CAROL_MISSING) },
      { ASK_ALL, USE_AREA(AREA_DENNIS_STATUE), USE_AREA(AREA_DENNIS_STATUE) } },
    { "Take the shovel", WT_REQUIRED,
      { FLAG(FLAG_SHOVEL_TAKEN) },
      { USE_AREA(AREA_SHOVEL), USE_AREA(AREA_SHOVEL) } },
    { "Dig up Carol's grave", WT_REQUIRED,
      { FLAG(FLAG_CAROL_FOUND) },
      { ITEM_ON_AREA(ITEM_SHOVEL, AREA_DIG) } },
    { "Dennis gives the store's key", WT_REQUIRED,
      { HAS_ITEM(ITEM_KEY), FLAG(FLAG_STORE_OPEN) },
      { ASK_ALL, USE_AREA(AREA_DENNIS_STATUE), USE_AREA(AREA_DENNIS_STATUE) } },
    { "Open the general store with the key", WT_REQUIRED,
      { FLAG(FLAG_STORE_OPEN) },
      { ITEM_ON_AREA(ITEM_KEY, AREA_STORE_DOOR) } },
    { "Take the gas can in the store", WT_REQUIRED,
      { FLAG(FLAG_CAN_TAKEN) },
      { WALK(STORE_X, STORE_Y), USE_AREA(AREA_GAS_CAN), USE_AREA(AREA_GAS_CAN) } },
    { "Throw the pig in the water by the broken bridge", WT_REQUIRED,
      { FLAG(FLAG_PIG_IN_WATER) },
      { ITEM_ON_AREA(ITEM_PIG, AREA_PIG_ON_WATER) } },
    { "Open the lock on the gate: 4 5 1", WT_REQUIRED,
      { FLAG(FLAG_LOCK_OPEN) },
      { OPEN_PUZZLE(AREA_PATCH_GATE),
        PART(LOCK_UP_1), NOTCH, PART(LOCK_UP_1), NOTCH, PART(LOCK_UP_1), NOTCH, PART(LOCK_UP_1), NOTCH,
        PART(LOCK_UP_2), NOTCH, PART(LOCK_UP_2), NOTCH, PART(LOCK_UP_2), NOTCH, PART(LOCK_UP_2), NOTCH,
        PART(LOCK_UP_2), NOTCH, PART(LOCK_UP_3), NOTCH } },
    { "Take the scythe", WT_REQUIRED,
      { FLAG(FLAG_ARMED) },
      { USE_AREA(AREA_SCYTHE) } },
    /* Three bites and Max falls: he starts again by the gate, the crows
     * he killed stay dead. */
    { "Cross the pumpkin patch, striking the crows", WT_REPEAT,
      { FLAG(FLAG_SCARECROW_UP) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), WALK(PATCH_BEND_X, PATCH_BEND_Y), WALK(SCARECROW_X, SCARECROW_Y) } },
    /* It cannot be hurt while a pumpkin lives: Max goes for them, a
     * step each (three blows from it and he starts again by the gate,
     * the pumpkins struck stay dead), and only strikes the crows. The
     * fourth on lie along the north side, where it waits for him at the
     * way in: he goes south first, it comes after him, and he gets by. */
    { "Strike pumpkin 1", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 0) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), USE_AREA(AREA_PUMPKIN_1 + 0) } },
    { "Strike pumpkin 2", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 1) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), USE_AREA(AREA_PUMPKIN_1 + 1) } },
    { "Strike pumpkin 3", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 2) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), USE_AREA(AREA_PUMPKIN_1 + 2) } },
    { "Strike pumpkin 4", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 3) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), WALK(PATCH_SOUTH_X, PATCH_SOUTH_Y),
        USE_AREA(AREA_PUMPKIN_1 + 3) } },
    { "Strike pumpkin 5", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 4) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), WALK(PATCH_SOUTH_X, PATCH_SOUTH_Y),
        USE_AREA(AREA_PUMPKIN_1 + 4) } },
    { "Strike pumpkin 6", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 5) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), WALK(PATCH_SOUTH_X, PATCH_SOUTH_Y),
        USE_AREA(AREA_PUMPKIN_1 + 5) } },
    { "Strike pumpkin 7", WT_REPEAT,
      { FLAG(FLAG_PUMPKIN_DEAD + 6) },
      { STRIKE(ACTOR_CROW_1, ACTOR_CROW_9), WALK(PATCH_SOUTH_X, PATCH_SOUTH_Y),
        USE_AREA(AREA_PUMPKIN_1 + 6) } },
    /* It falls twice, and the tendrils draw back (script 191). It may
     * stand where it cannot come at him: he goes to it. */
    { "Strike the scarecrow as it swings", WT_REPEAT,
      { FLAG_CLEAR(FLAG_TENDRILS) },
      { STRIKE(ACTOR_SCARECROW, ACTOR_CROW_9), USE_ACTOR(ACTOR_SCARECROW), WAIT(FIGHT_WAIT) } },
    { "Open the gate past the patch", WT_REQUIRED,
      { FLAG(FLAG_GATE_OPEN) },
      { USE_OBJECT(OBJECT_GATE) } },
    { "Open the tractor's hood", WT_REQUIRED,
      { FLAG(FLAG_HOOD_OPEN) },
      { USE_OBJECT(OBJECT_HOOD) } },
    { "Take the jumper cable from the engine", WT_REQUIRED,
      { FLAG(FLAG_CABLE_TAKEN) },
      { USE_OBJECT(OBJECT_ENGINE), USE_OBJECT(OBJECT_ENGINE) } },
    { "Open the barn", WT_REQUIRED,
      { FLAG(FLAG_BARN_OPEN) },
      { USE_AREA(AREA_BARN_DOOR) } },
    { "Talk to Mother until she throws Max out", WT_REQUIRED,
      { FLAG(FLAG_MOTHER_THREW) },
      { ASK_ALL, USE_AREA(AREA_MOTHER), USE_AREA(AREA_MOTHER) } },
    { "Take the wrench", WT_REQUIRED,
      { FLAG(FLAG_WRENCH_TAKEN) },
      { USE_AREA(AREA_WRENCH), USE_AREA(AREA_WRENCH) } },
    { "Push the plank over the water", WT_REQUIRED,
      { FLAG(FLAG_PLANK_DOWN) },
      { USE_AREA(AREA_PLANK), USE_AREA(AREA_PLANK) } },
    { "Take the hose by City Hall with the wrench", WT_REQUIRED,
      { FLAG(FLAG_HOSE_TAKEN) },
      { ITEM_ON_AREA(ITEM_WRENCH, AREA_HOSE) } },
    { "Open the wrecked car's gas lid", WT_REQUIRED,
      { FLAG(FLAG_LID_OPEN) },
      { USE_AREA(AREA_GAS_LID) } },
    { "Put the hose in the tank", WT_REQUIRED,
      { FLAG(FLAG_HOSE_IN) },
      { ITEM_ON_AREA(ITEM_HOSE, AREA_HOSE_ON_CAR) } },
    { "Fill the gas can from the hose", WT_REQUIRED,
      { FLAG(FLAG_CAN_FULL) },
      { ITEM_ON_AREA(ITEM_GAS_CAN, AREA_CAN_ON_HOSE) } },
    { "Take the fishing rod", WT_REQUIRED,
      { FLAG(FLAG_ROD_TAKEN) },
      { USE_AREA(AREA_FISHING_ROD), USE_AREA(AREA_FISHING_ROD) } },
    { "Fish the cross out of the water", WT_REQUIRED,
      { FLAG(FLAG_CROSS_TAKEN) },
      { ITEM_ON_AREA(ITEM_FISHING_ROD, AREA_CROSS) } },
    { "Pour the gas into the generator", WT_REQUIRED,
      { FLAG(FLAG_GAS_IN) },
      { ITEM_ON_AREA(ITEM_GAS_CAN, AREA_PUT_GAS) } },
    { "Put the cross into the comet", WT_REQUIRED,
      { FLAG(FLAG_CROSS_IN) },
      { ITEM_ON_AREA(ITEM_CROSS, AREA_CROSS_IN_MOTHER) } },
    { "Attach the jumper cable to the generator", WT_REQUIRED,
      { FLAG(FLAG_CORD_ON_GEN) },
      { ITEM_ON_AREA(ITEM_CABLE, AREA_ATTACH_CORD) } },
    /* The cable's free end: picking it sets the held item to the cable
     * (Scene_hitAreaChapter2, area 783). */
    { "Clip the cable's other end to the cross", WT_REQUIRED,
      { FLAG(FLAG_CORD_ON_CROSS) },
      { USE_AREA(AREA_GET_CORD), USE_AREA(AREA_CROSS_FOR_CORD) } },
    { "Turn on the generator", WT_REQUIRED,
      { FLAG(FLAG_MOTHER_DEAD) },
      { USE_AREA(AREA_TURN_ON_GEN), USE_AREA(AREA_TURN_ON_GEN) } },
    { "Walk into the new portal", WT_REQUIRED,
      { SCENE_PAST(SCENE_TOWN) },
      { TAKE_STAIRS(AREA_PORTAL) } }
};

/* The portal is walked into as stairs are: its script walks the player
 * on (opcode 0x13), which does nothing while a path's walk goes on. */
static const struct wt_link s_links[] = {
    { AREA_PORTAL, 1376, 170, 1377, 180 }   /* area 0xA22, script 185 */
};

const struct wt_chapter g_wt_chapter2 = {
    2, "The Innocent Abandoned", SCENE_TOWN, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
