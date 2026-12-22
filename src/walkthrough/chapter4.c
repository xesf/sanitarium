/*
 * walkthrough/chapter4.c - chapter 4, the circus of fools (SCN.008), then
 * the cave below it (SCN.015) and the mansion (SCN.014). Sarah plays it.
 *
 * Checked in SCN.008's scripts (the decomp/scripts dump; the dump's
 * JMP_ISSET / JMP_NOTSET names are wrong: its "select" is the jump's
 * test, 0 when set, and its "dest" the line) and in the encounters'
 * scripts (SNTRM.DAT records, pack 0 scripts):
 * - 134 Antonio asleep (object 1250) wakes up (flag 315) into encounter
 *   44; "Name", "Where", "Dollars" set flag 375, then he gives the Squid
 *   Squash pass (item 1) and runs into the big top (flag 373).
 * - 151 the Squid Squash man (object 1344), encounter 45: "Play" takes
 *   the pass (flags 325, 406) and the throw always hits, 3 tickets
 *   (item 2, its count the actor's ACTOR_COUNT_VALUE); paid with 3
 *   tickets a throw hits 1 in 4 times... 3 in 4 (opcode 0x4E) for 7.
 * - 150, 127, 153 the booths (objects 1451, 1456, 1455), encounter 59:
 *   "Ring toss" (277), "Pig shoot" (278), "Knock down" (279) take a
 *   ticket (flag 436); a hit (80, 70, 65 in 100, opcode 0x4E on the CRT
 *   rand) gives 3. A knock down hit knocks a pin out (flag 358).
 * - A player left without tickets sets flag 326 (encounters 45 and 59,
 *   as they take the last): it shows three objects, "Ticket 1" .. "Ticket
 *   3" (1592, 1593, 1594; scripts 133, 161, 123), of which one gives 1 to
 *   3 tickets and clears it. So the games can always be paid.
 * - 128 the bowling pin (object 1499): item 4, flag 456.
 * - 26 the big top's door (area 969) shows its inside (flags 303, 307).
 * - 126 Inferno (object 1408), encounter 48: "Costume", "Husband",
 *   "Secret" set flag 328; with the alcohol (item 8), "Fuel" gives the
 *   baton (item 7).
 * - 147 Lefty (object 1424) takes the pin for a rubber ball (item 5).
 * - 140 Sean (object 1468), encounter 63: "Lonely", "Mamma" set 332.
 * - 135 the oil can (object 1537): item 3.
 * - 124 the tattoo wagon's door (object 1569): flag 468; 18 its doorway
 *   (area 961) shows its inside (flags 299, 308).
 * - 131 Wilbur (object 1391), encounter 46: a first talk sets 333;
 *   "Fuel" (after Inferno's secret) gives the alcohol (item 8).
 * - 141 Geno (object 1402), encounter 47: "Poems" (after 332), "Afraid",
 *   "Prove" (after 333) set 419; he goes for his tattoo (flag 330).
 * - 30 the needles (area 1051), with Geno in the chair: the needle
 *   (item 9, flag 412), unless Wilbur looks (the chair's frames 22 to 29).
 * - 166 the carousel's lever (object 1553): oiled (item 3) flag 457,
 *   pulled flag 461; 157 the carousel (object 1543) turns (flag 458).
 * - 163 the clown meter (object 1559) with the ball (item 5): flag 341.
 * - 165 Oliver (object 1437) with tickets: encounter 56 takes 5 (428).
 * - 41 the fun house's door (area 1140): through it, the mirror (item 6).
 * - 159 Stuart (object 1439) with tickets: encounter 57 takes 5 and
 *   opens the freak show (flag 432).
 * - 64 Timber's cage (area 1244) with the needle: he runs (flag 304),
 *   which shows the hole (object 1233).
 * - 139 the hole: a look (movie 23, flag 347); with the mirror, the baton
 *   and the alcohol (items 6, 7, 8), a second use jumps in: SCN.015.
 *
 * The games of chance use game_rand (the CRT's rand, seed 1 as the
 * original never seeds it); a run is the same each time, and the ticket
 * steps play until they have what they need (WT_REPEAT).
 */

#include "../walkthrough_int.h"

enum {
    SCENE_CIRCUS = 8
};

/* The cave (SCN.015): Dry Sarah (actor 9) holds the items, the mirror
 * and the baton (scripts 24 and 25 test them as 1 and 2). Script 24 on
 * area 2338 lights the twigs (flag 988); 25 on area 2340 puts the baton
 * in the fire (990) and Sarah wades in (actor 0, flag 708). Script 4
 * (area 1587, under the monster) wakes it (572, 716); script 8 on area
 * 1670 strikes it (chapter11.c counts the strikes; flag 596 once it
 * dies); script 23 (area 2203) climbs out (1133) to SCN.014. */
enum {
    CAVE_ITEM_MIRROR = 1,
    CAVE_ITEM_BATON = 2,
    ACTOR_TENTACLE_FIRST = 10,  /* they rise near Sarah and bite */
    ACTOR_TENTACLE_LAST = 15,
    AREA_TWIGS = 2338,
    AREA_FIRE = 2340,
    AREA_MONSTER = 1670,
    FLAG_FIRE_LIT = 988,
    FLAG_IN_WATER = 708,
    FLAG_MONSTER_UP = 716,
    FLAG_MONSTER_DEAD = 596,
    FLAG_CAVE_LEFT = 1133,
    UNDER_MONSTER_X = 300, UNDER_MONSTER_Y = 330,   /* clear of its beams (areas 1589 .. 1591) */
    BY_EYE_X = 172, BY_EYE_Y = 316,     /* area 1592: a strike reaches the eye (flag 583) */
    CAVE_EXIT_X = 168, CAVE_EXIT_Y = 258    /* in area 2203 */
};

/* The mansion (SCN.014), checked in its scripts: 87 the bedroom's door
 * (area 2464) opens it (496); 88 the desk's key (area 2473) is item 2;
 * 25 the clock (area 1302) takes it into puzzle 12, whose hand at twelve
 * (flag 511) lets the study's ghost out (510); 90 and 89 there give the
 * tape (item 5, area 2475) and the attic's key (item 3, area 2474); 106
 * opens the television room (object 1697, flag 495) and 24 plays the tape
 * on the VCR (area 1301, flag 506), which lets 26 give the bear's gold
 * key (item 4, area 1310); 103 unlocks the attic (object 1707, flag 498);
 * 100 pulls the trampoline over (object 1739, flag 514), 101 jumps on it
 * (object 1740, flags 515 and 530, over the junk); 27 opens the chest
 * with the key (area 1313): the doll (item 1, flag 516); 75 climbs back
 * (area 1460, clears 530); 42, walked into with the doll (area 1338),
 * opens Sarah's room (519, then 525); 43 gives the doll to the ghost
 * (area 1339): SCN.009. */
enum {
    SCENE_CAVE = 15,
    MANSION_ITEM_DOLL = 1,
    MANSION_ITEM_BRASS_KEY = 2,
    MANSION_ITEM_SILVER_KEY = 3,
    MANSION_ITEM_GOLD_KEY = 4,
    MANSION_ITEM_TAPE = 5,
    AREA_BEDROOM_DOOR = 2464,
    AREA_BRASS_KEY = 2473,
    AREA_CLOCK = 1302,
    CLOCK_TWELVE = 11,          /* puzzle 12's part: the hours, 1 .. 12 */
    AREA_TAPE = 2475,
    AREA_SILVER_KEY = 2474,
    OBJECT_TV_ROOM_DOOR = 1697,
    AREA_VCR = 1301,
    OBJECT_ATTIC_DOOR = 1707,
    AREA_BEAR = 1310,
    OBJECT_TRAMPOLINE_WALL = 1739,
    OBJECT_TRAMPOLINE_FLOOR = 1740,
    AREA_CHEST = 1313,
    AREA_ESCAPE_JUNK = 1460,
    AREA_GHOST_SARAH = 1339,
    FLAG_BEDROOM_OPEN = 496,
    FLAG_CLOCK_OPEN = 512,
    FLAG_STUDY_OPEN = 510,
    FLAG_TV_ROOM_OPEN = 495,
    FLAG_TAPE_SEEN = 506,
    FLAG_ATTIC_OPEN = 498,
    FLAG_TRAMPOLINE_MOVED = 514,
    FLAG_OVER_JUNK = 515,
    FLAG_OVER_JUNK_NOW = 530,
    FLAG_CHEST_OPEN = 516,
    FLAG_GHOST_SARAH = 525,
    SARAH_DOOR_X = 990, SARAH_DOOR_Y = 706     /* area 1338, script 42 */
};

/* Sarah's items. */
enum {
    ITEM_PASS = 1,
    ITEM_TICKETS = 2,
    ITEM_OIL = 3,
    ITEM_PIN = 4,
    ITEM_BALL = 5,
    ITEM_MIRROR = 6,
    ITEM_BATON = 7,
    ITEM_ALCOHOL = 8,
    ITEM_NEEDLE = 9
};

/* SCN.008's objects and areas (their ids). */
enum {
    OBJECT_BODY_1 = 2675,
    OBJECT_ANTONIO_ASLEEP = 1250,
    OBJECT_SQUID_MAN = 1344,
    OBJECT_RING_TOSS = 1451,
    OBJECT_PIG_SHOOT = 1456,
    OBJECT_KNOCK_DOWN = 1455,
    OBJECT_PIN = 1499,
    OBJECT_INFERNO = 1408,
    OBJECT_LEFTY = 1424,
    OBJECT_SEAN = 1468,
    OBJECT_OIL_CAN = 1537,
    OBJECT_TATTOO_DOOR = 1569,
    OBJECT_WILBUR = 1391,
    OBJECT_GENO = 1402,
    OBJECT_LEVER = 1553,
    OBJECT_CAROUSEL = 1543,
    OBJECT_CLOWN_METER = 1559,
    OBJECT_OLIVER = 1437,
    OBJECT_IVANNA = 1444,
    OBJECT_STUART = 1439,
    OBJECT_HOLE = 1233,
    OBJECT_LOST_TICKETS = 1592,     /* "Ticket 1", by Antonio's place */
    AREA_VIEW_FINDER = 1129,
    AREA_NEEDLES = 1051,
    AREA_FUNHOUSE_DOOR = 1140,
    AREA_CAGE_DOOR = 1244
};

/* Encounter keywords (text 0x80000E61 + n). */
enum {
    KW_NAME = 22,
    KW_WHERE = 2,
    KW_DOLLARS = 232,
    KW_PLAY = 35,
    KW_RING_TOSS = 277,
    KW_KNOCK_DOWN = 279,
    KW_COSTUME = 255,
    KW_HUSBAND = 185,
    KW_SECRET = 256,
    KW_FUEL = 247,
    KW_FORTUNE = 275,
    KW_LONELY = 210,
    KW_MAMMA = 289,
    KW_POEMS = 250,
    KW_AFRAID = 251,
    KW_PROVE = 252
};

enum {
    FLAG_VIEW_FINDER = 316,
    FLAG_ANTONIO_GONE = 373,
    FLAG_BIG_TOP_INSIDE = 307,
    FLAG_PIN_OUT = 358,
    FLAG_SECRET = 328,
    FLAG_POEMS = 332,
    FLAG_TATTOO_OPEN = 468,
    FLAG_GENO_TATTOO = 330,
    FLAG_LEVER_OILED = 457,
    FLAG_LEVER_PULLED = 461,
    FLAG_CAROUSEL_TURNED = 458,
    FLAG_CLOWN_HAPPY = 341,
    FLAG_FUNHOUSE_PAID = 428,
    FLAG_TENT_INSIDE = 309,
    FLAG_FORTUNE_TOLD = 349,
    FLAG_FREAKS_OPEN = 432,
    FLAG_TIMBER_GONE = 304
};

/* Tickets: 5 for Oliver, 5 for Stuart. */
#define TICKETS_NEEDED 10

/* Before a game: who has lost every ticket finds 1 to 3 lying about
 * (flag 326, see the top). The first use only remarks on them. */
#define FIND_TICKETS USE_SHOWN(OBJECT_LOST_TICKETS), USE_SHOWN(OBJECT_LOST_TICKETS)

/* Where the walks go: inside the big top's door (area 969, script 26;
 * north of the way out, area 970), the tattoo wagon's doorway (area
 * 961, script 18; north of its way out, area 962). */
enum {
    BIG_TOP_DOOR_X = 831, BIG_TOP_DOOR_Y = 544,
    TATTOO_DOOR_X = 176, TATTOO_DOOR_Y = 377,
    /* Lefty's script walks Sarah to (919, 460); a straight walk along
     * y = 460 stops at the polygon's vertex (909, 460), which the ray
     * test counts out (as Polygon_contains does), so come from above. */
    BY_LEFTY_X = 930, BY_LEFTY_Y = 448,
    /* To the shanties round by the boardwalks: Yo-yo (actor 1) stands
     * in the narrow way north of the fun booths, which is shut while he
     * is on screen, and a route around him turned back each time he went
     * off screen. */
    WEST_WAY_X = 404, WEST_WAY_Y = 540,
    SOUTH_WAY_X = 996, SOUTH_WAY_Y = 872,
    EAST_WAY_X = 1312, EAST_WAY_Y = 668,
    SHANTIES_X = 1420, SHANTIES_Y = 468,
    BY_SEAN_X = 1568, BY_SEAN_Y = 290,  /* where his script walks Sarah */
    BY_GENO_X = 1003, BY_GENO_Y = 336,  /* where his script walks Sarah */
    /* The fun house's ramp (area 397) zigzags up to the door: legs
     * along it from each turn, which the route's own legs miss. */
    RAMP_TURN1_X = 828, RAMP_TURN1_Y = 1104,
    RAMP_UP2_X = 780, RAMP_UP2_Y = 1100,
    RAMP_TURN2_X = 580, RAMP_TURN2_Y = 1196,
    RAMP_UP3_X = 584, RAMP_UP3_Y = 1168,
    /* The fortune teller's tent: its doorway (area 959, script 16) shows
     * its inside (flag 309), the only way on from the fun house's exit. */
    TENT_DOOR_X = 209, TENT_DOOR_Y = 869
};

/* The stairs (areas whose scripts move Sarah). */
enum {
    STAIRS_BEACH_DOWN = 405, STAIRS_BEACH_UP = 407,
    STAIRS_SEER_UP = 417, STAIRS_SEER_DOWN = 418
};

static const struct wt_step s_steps[] = {
    { "Look through the view finder", WT_OPTIONAL,
      { FLAG(FLAG_VIEW_FINDER) },
      { USE_AREA(AREA_VIEW_FINDER) } },
    { "Wake Antonio; ask his name, where this is, about dollars", WT_REQUIRED,
      { FLAG(FLAG_ANTONIO_GONE) },
      { USE_OBJECT(OBJECT_ANTONIO_ASLEEP), KEYWORD(KW_NAME), KEYWORD(KW_WHERE), KEYWORD(KW_DOLLARS) } },
    { "Play Squid Squash with the pass (3 tickets)", WT_REQUIRED,
      { HAS_ITEM(ITEM_TICKETS) },
      { USE_OBJECT(OBJECT_SQUID_MAN), KEYWORD(KW_PLAY) } },
    { "Knock down the pins (one flies out)", WT_REPEAT,
      { FLAG(FLAG_PIN_OUT) },
      { FIND_TICKETS, USE_OBJECT(OBJECT_KNOCK_DOWN), KEYWORD(KW_KNOCK_DOWN) } },
    { "Pick up the bowling pin", WT_REQUIRED,
      { HAS_ITEM(ITEM_PIN), HAS_ITEM(ITEM_BALL) },
      { USE_OBJECT(OBJECT_PIN) } },
    { "Win tickets at the ring toss (10 in all)", WT_REPEAT,
      { ITEM_COUNT(ITEM_TICKETS, TICKETS_NEEDED) },
      { FIND_TICKETS, USE_OBJECT(OBJECT_RING_TOSS), KEYWORD(KW_RING_TOSS) } },
    { "Enter the big top", WT_REQUIRED,
      { FLAG(FLAG_BIG_TOP_INSIDE) },
      { WALK(BIG_TOP_DOOR_X, BIG_TOP_DOOR_Y) } },
    { "Give Lefty the pin for a rubber ball", WT_REQUIRED,
      { HAS_ITEM(ITEM_BALL) },
      { WALK(BY_LEFTY_X, BY_LEFTY_Y), ITEM_ON_OBJECT(ITEM_PIN, OBJECT_LEFTY) } },
    { "Ask Inferno about her costume, husband, secret", WT_REQUIRED,
      { FLAG(FLAG_SECRET) },
      { USE_OBJECT(OBJECT_INFERNO), KEYWORD(KW_COSTUME), KEYWORD(KW_HUSBAND), KEYWORD(KW_SECRET) } },
    { "Go round by the boardwalks to Sean's gate", WT_REQUIRED,
      { PLAYER_AT(BY_SEAN_X, BY_SEAN_Y), FLAG(FLAG_POEMS) },
      { WALK(WEST_WAY_X, WEST_WAY_Y), WALK(SOUTH_WAY_X, SOUTH_WAY_Y), WALK(EAST_WAY_X, EAST_WAY_Y),
        WALK(SHANTIES_X, SHANTIES_Y), WALK(BY_SEAN_X, BY_SEAN_Y) } },
    { "Ask Sean if he is lonely, about his mamma", WT_REQUIRED,
      { FLAG(FLAG_POEMS) },
      { USE_OBJECT(OBJECT_SEAN), KEYWORD(KW_LONELY), KEYWORD(KW_MAMMA) } },
    { "Take the oil can between the shanties", WT_REQUIRED,
      { HAS_ITEM(ITEM_OIL), FLAG(FLAG_LEVER_OILED) },
      { USE_OBJECT(OBJECT_OIL_CAN) } },
    { "Open the tattoo wagon's door", WT_REQUIRED,
      { FLAG(FLAG_TATTOO_OPEN) },
      { USE_OBJECT(OBJECT_TATTOO_DOOR) } },
    { "Ask Wilbur for fuel (the alcohol)", WT_REQUIRED,
      { HAS_ITEM(ITEM_ALCOHOL) },
      { WALK(TATTOO_DOOR_X, TATTOO_DOOR_Y), USE_OBJECT(OBJECT_WILBUR), KEYWORD(KW_FUEL) } },
    { "Go back to Geno in the big top", WT_REQUIRED,
      { PLAYER_AT(BY_GENO_X, BY_GENO_Y), FLAG(FLAG_GENO_TATTOO) },
      { WALK(BIG_TOP_DOOR_X, BIG_TOP_DOOR_Y), WALK(BY_GENO_X, BY_GENO_Y) } },
    { "Tell Geno about the poems; he goes for a tattoo", WT_REQUIRED,
      { FLAG(FLAG_GENO_TATTOO) },
      { USE_OBJECT(OBJECT_GENO), KEYWORD(KW_POEMS),
        KEYWORD(KW_AFRAID), KEYWORD(KW_PROVE) } },
    { "Take a needle while Wilbur works", WT_REPEAT,
      { HAS_ITEM(ITEM_NEEDLE), FLAG(FLAG_TIMBER_GONE) },
      { WALK(TATTOO_DOOR_X, TATTOO_DOOR_Y), USE_AREA(AREA_NEEDLES) } },
    { "Ask Inferno for fuel: the baton", WT_REQUIRED,
      { HAS_ITEM(ITEM_BATON) },
      { WALK(BIG_TOP_DOOR_X, BIG_TOP_DOOR_Y), USE_OBJECT(OBJECT_INFERNO), KEYWORD(KW_FUEL) } },
    { "Oil the carousel's lever", WT_REQUIRED,
      { FLAG(FLAG_LEVER_OILED) },
      { WALK(WEST_WAY_X, WEST_WAY_Y), WALK(SOUTH_WAY_X, SOUTH_WAY_Y),
        ITEM_ON_OBJECT(ITEM_OIL, OBJECT_LEVER) } },
    { "Pull the lever", WT_REQUIRED,
      { FLAG(FLAG_LEVER_PULLED) },
      { USE_OBJECT(OBJECT_LEVER) } },
    { "Ride the carousel", WT_REQUIRED,
      { FLAG(FLAG_CAROUSEL_TURNED) },
      { USE_OBJECT(OBJECT_CAROUSEL) } },
    { "Throw the ball at the clown meter", WT_REQUIRED,
      { FLAG(FLAG_CLOWN_HAPPY) },
      { ITEM_ON_OBJECT(ITEM_BALL, OBJECT_CLOWN_METER) } },
    { "Pay Oliver 5 tickets", WT_REQUIRED,
      { FLAG(FLAG_FUNHOUSE_PAID) },
      { ITEM_ON_OBJECT(ITEM_TICKETS, OBJECT_OLIVER) } },
    { "Go through the fun house (the mirror)", WT_REQUIRED,
      { HAS_ITEM(ITEM_MIRROR) },
      { WALK(RAMP_TURN1_X, RAMP_TURN1_Y), WALK(RAMP_UP2_X, RAMP_UP2_Y),
        WALK(RAMP_TURN2_X, RAMP_TURN2_Y), WALK(RAMP_UP3_X, RAMP_UP3_Y),
        USE_AREA(AREA_FUNHOUSE_DOOR) } },
    { "Climb to the fortune teller's tent", WT_REQUIRED,
      { FLAG(FLAG_TENT_INSIDE), FLAG(FLAG_FORTUNE_TOLD) },
      { WALK(TENT_DOOR_X, TENT_DOOR_Y) } },
    { "Ask Lady Ivanna for your fortune (she sends you back)", WT_REQUIRED,
      { FLAG(FLAG_FORTUNE_TOLD) },
      { USE_OBJECT(OBJECT_IVANNA), KEYWORD(KW_FORTUNE) } },
    { "Pay Stuart 5 tickets for the freak show", WT_REQUIRED,
      { FLAG(FLAG_FREAKS_OPEN), FLAG(FLAG_TIMBER_GONE) },
      { WALK(WEST_WAY_X, WEST_WAY_Y), WALK(SOUTH_WAY_X, SOUTH_WAY_Y),
        ITEM_ON_OBJECT(ITEM_TICKETS, OBJECT_STUART) } },
    { "Pick Timber's lock with the needle", WT_REQUIRED,
      { FLAG(FLAG_TIMBER_GONE) },
      { ITEM_ON_AREA(ITEM_NEEDLE, AREA_CAGE_DOOR) } },
    { "Look in the hole, then jump in", WT_REQUIRED,
      { SCENE_PAST(SCENE_CIRCUS) },
      { USE_OBJECT(OBJECT_HOLE) } },

    /* The cave (SCN.015). */
    { "Light the dry twigs with the mirror", WT_REQUIRED,
      { FLAG(FLAG_FIRE_LIT) },
      { ITEM_ON_AREA(CAVE_ITEM_MIRROR, AREA_TWIGS) } },
    { "Put the baton in the fire, and wade in", WT_REQUIRED,
      { FLAG(FLAG_IN_WATER) },
      { ITEM_ON_AREA(CAVE_ITEM_BATON, AREA_FIRE) } },
    { "Wade left by the top path, striking the tentacles", WT_REPEAT,
      { FLAG(FLAG_MONSTER_UP) },
      { STRIKE(ACTOR_TENTACLE_FIRST, ACTOR_TENTACLE_LAST), WALK(UNDER_MONSTER_X, UNDER_MONSTER_Y) } },
    { "Strike the monster's eye with the baton", WT_REPEAT,
      { FLAG(FLAG_MONSTER_DEAD) },
      { STRIKE(ACTOR_TENTACLE_FIRST, ACTOR_TENTACLE_LAST), WALK(UNDER_MONSTER_X, UNDER_MONSTER_Y),
        AREA_WAIT(AREA_MONSTER), WALK(BY_EYE_X, BY_EYE_Y), USE_AREA(AREA_MONSTER) } },
    { "Climb out of the water", WT_REQUIRED,
      { FLAG(FLAG_CAVE_LEFT) },
      { WALK(CAVE_EXIT_X, CAVE_EXIT_Y) } },

    /* The mansion (SCN.014). */
    { "Open the television room", WT_REQUIRED,
      { FLAG(FLAG_TV_ROOM_OPEN) },
      { USE_OBJECT(OBJECT_TV_ROOM_DOOR) } },
    { "Open the master bedroom, past the television room", WT_REQUIRED,
      { FLAG(FLAG_BEDROOM_OPEN) },
      { USE_AREA(AREA_BEDROOM_DOOR) } },
    { "Take the brass key from the desk", WT_REQUIRED,
      { HAS_ITEM(MANSION_ITEM_BRASS_KEY), FLAG(FLAG_CLOCK_OPEN) },
      { USE_AREA(AREA_BRASS_KEY) } },
    { "Unlock the grandfather clock; set its hand to twelve", WT_REQUIRED,
      { FLAG(FLAG_STUDY_OPEN) },
      { ITEM_ON_AREA(MANSION_ITEM_BRASS_KEY, AREA_CLOCK), PART(CLOCK_TWELVE) } },
    { "Take the video tape in the study", WT_REQUIRED,
      { HAS_ITEM(MANSION_ITEM_TAPE), FLAG(FLAG_TAPE_SEEN) },
      { USE_AREA(AREA_TAPE) } },
    { "Take the attic key in the study", WT_REQUIRED,
      { HAS_ITEM(MANSION_ITEM_SILVER_KEY), FLAG(FLAG_ATTIC_OPEN) },
      { USE_AREA(AREA_SILVER_KEY) } },
    { "Watch the tape on the VCR", WT_REQUIRED,
      { FLAG(FLAG_TAPE_SEEN) },
      { ITEM_ON_AREA(MANSION_ITEM_TAPE, AREA_VCR) } },
    { "Unlock the attic door with the silver key", WT_REQUIRED,
      { FLAG(FLAG_ATTIC_OPEN) },
      { ITEM_ON_OBJECT(MANSION_ITEM_SILVER_KEY, OBJECT_ATTIC_DOOR) } },
    { "Take the gold key by the teddy bear", WT_REQUIRED,
      { HAS_ITEM(MANSION_ITEM_GOLD_KEY), FLAG(FLAG_CHEST_OPEN) },
      { USE_AREA(AREA_BEAR) } },
    { "Pull the trampoline to the junk", WT_REQUIRED,
      { FLAG(FLAG_TRAMPOLINE_MOVED) },
      { USE_OBJECT(OBJECT_TRAMPOLINE_WALL) } },
    { "Jump over the junk", WT_REQUIRED,
      { FLAG(FLAG_OVER_JUNK) },
      { USE_OBJECT(OBJECT_TRAMPOLINE_FLOOR) } },
    { "Open the chest with the gold key (the doll)", WT_REQUIRED,
      { FLAG(FLAG_CHEST_OPEN) },
      { ITEM_ON_AREA(MANSION_ITEM_GOLD_KEY, AREA_CHEST) } },
    { "Climb back over the junk", WT_REQUIRED,
      { FLAG_CLEAR(FLAG_OVER_JUNK_NOW) },
      { USE_AREA(AREA_ESCAPE_JUNK) } },
    { "The ghosts open Sarah's room once she has the doll", WT_REQUIRED,
      { FLAG(FLAG_GHOST_SARAH) },
      { WALK(SARAH_DOOR_X, SARAH_DOOR_Y) } },
    { "Give the doll to the ghost in the bed", WT_REQUIRED,
      { SCENE_PAST(SCENE_CAVE) },
      { ITEM_ON_AREA(MANSION_ITEM_DOLL, AREA_GHOST_SARAH) } }
};

/* The stairs (SCN.008 scripts 5, 31, 6 and 7): where each area is walked
 * into, and where its script leaves Sarah. */
static const struct wt_link s_links[] = {
    { STAIRS_BEACH_DOWN, 1323, 827, 1530, 1145 },
    { STAIRS_BEACH_UP, 1506, 1109, 1308, 816 },
    { STAIRS_SEER_UP, 73, 1153, 217, 919 },
    { STAIRS_SEER_DOWN, 207, 932, 89, 1180 },
    /* The mansion's: each script's walk, and where it puts Sarah (just
     * off the other way's area, where she lands in it). To
     * the first floor (1189) and to the cellar (1215) have no walk: their
     * areas' middles. */
    { 1187, 1685, 824, 1484, 612 },     /* the cellar's stairs up */
    { 1188, 1522, 615, 1676, 831 },     /* and down */
    { 1189, 1349, 588, 70, 853 },       /* the top of them to the kitchen */
    { 1215, 73, 870, 1347, 599 },       /* the kitchen to the cellar */
    { 1216, 245, 610, 728, 612 },       /* the stairs to the second floor */
    { 1232, 743, 622, 262, 611 },       /* and down (off the stairs up) */
    { 1233, 722, 194, 1541, 145 },      /* the attic's stairs up */
    { 1236, 1540, 156, 719, 210 }       /* and down: in from the east */
};

const struct wt_chapter g_wt_chapter4 = {
    4, "The Circus of Fools", SCENE_CIRCUS, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
