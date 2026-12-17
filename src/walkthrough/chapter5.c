/*
 * walkthrough/chapter5.c - chapter 5, the laboratory (SCN.009).
 *
 * Checked in SCN.009's scripts (the decomp/scripts dump; its JMP_ISSET /
 * JMP_NOTSET names are wrong: "select" is the jump's test, 0 when set):
 * - 14 the office doors (area 0x37B): flag 226.
 * - 10 / 11 the office's doorway (areas 0x377, 0x378) shows its inside
 *   (flags 228, 232); 8 / 9 the tower's, 12 / 13 the lab's (13 plays
 *   movie 27 the first time, flag 241).
 * - 51 the painting (object 0x49F): movie 26, flag 231; behind it the
 *   hole (area 0x37F, script 16): the pipe key (item 1), flag 237.
 * - 25 the radio (area 0x38A): the news, flag 252 toggles.
 * - 17 the valve junction (area 0x380) with the pipe key: flag 242.
 * - 48 the valve's wheel (area 0xA0E): flag 244 starts the machine's
 *   chain of objects (chapter5.c), whose end sets 243.
 * - 45 the machine's controls (area 0x39F): with 243, the wheel (puzzle
 *   5); solved (261) the ball drops and the portcullis rises (234).
 * - 18 the tape recorder (area 0x383): flag 280, which opens the
 *   boards (areas 0x387 .. 0x389, scripts 22 .. 24: puzzles 6 .. 8,
 *   flags 281 .. 283).
 * - 15 the intercom (area 0x37E): a remark the first time, then
 *   encounter 79; the words said in order set 289.
 * - 46 the metal door (area 0x3B0): with 289, movie 28 and SCN.010.
 */

#include "../walkthrough_int.h"

enum {
    ITEM_PIPE_KEY = 1,
    AREA_OFFICE_DOORS = 0x37B,
    AREA_INTERCOM = 0x37E,
    AREA_HOLE = 0x37F,
    AREA_JUNCTION = 0x380,
    AREA_RECORDER = 0x383,
    AREA_BOARD_SALVATION = 0x387,
    AREA_BOARD_YOUTH = 0x388,
    AREA_BOARD_KEY = 0x389,
    AREA_RADIO = 0x38A,
    AREA_CONTROLS = 0x39F,
    AREA_METAL_DOOR = 0x3B0,
    AREA_VALVE_WHEEL = 0xA0E,
    OBJECT_PAINTING = 0x49F,
    FLAG_OFFICE_OPEN = 226,
    FLAG_BEHIND_PAINTING = 231,
    FLAG_KEY_TAKEN = 237,
    FLAG_KEY_IN_PIPE = 242,
    FLAG_MACHINE_ON = 243,
    FLAG_PORTCULLIS_UP = 234,
    FLAG_RADIO = 252,
    FLAG_TAPE_HEARD = 280,
    FLAG_SALVATION = 281,
    FLAG_YOUTH = 282,
    FLAG_KEY_HIDES_TO = 283,
    FLAG_WORDS_SAID = 289,
    ENCOUNTER_INTERCOM = 79,
    SCENE_LAB = 9
};

/* Where the walks go: the office's and the lab's doorways (areas 0x377
 * and 0x37A), which make the floors inside walkable. */
enum {
    OFFICE_IN_X = 895, OFFICE_IN_Y = 640,
    LAB_IN_X = 618, LAB_IN_Y = 442
};

/* Encounter 79's keywords, the intercom's words: they show once the
 * boards are solved. Each word said in its place sets the next of flags
 * 284 .. 289 (a talk starts them over); "Enter code" with the words
 * wrong only remarks. */
enum {
    KW_SALVATION = 122, KW_KEY = 334, KW_THE = 344, KW_YOUTH = 345, KW_HIDES = 346,
    KW_TO = 347, KW_ENTER = 348
};

/* The wheel's parts (src/puzzles/wheel.c): turn right, turn left, the
 * lever, the button. A pull at each of the 8 positions opens every lock
 * (each lock is on three positions). */
enum { WHEEL_LEFT = 1, WHEEL_LEVER = 2 };

/* The boards' parts (src/puzzles/boards.c): the letters in their map's
 * order, then the slots. */
enum {
    SALVATION_SLOT = 9,         /* the first slot's part */
    /* salvation's letters: 0 I, 1 S, 2 A, 3 L, 4 V, 5 A, 6 T, 7 O, 8 N;
     * the youth's: 0 E, 1 U, 2 T, 3 O, 4 H, 5 T, 6 H, 7 Y; key hides
     * to's: 0 I, 1 E, 2 D, 3 H, 4 S, 5 E, 6 O, 7 K, 8 Y, 9 T */
    BOARD_FRAMES = 300          /* Max's line once a word is right */
};

static const struct wt_step s_steps[] = {
    { "Open the office's doors", WT_REQUIRED,
      { FLAG(FLAG_OFFICE_OPEN) },
      { USE_AREA(AREA_OFFICE_DOORS) } },
    { "Look behind the painting", WT_REQUIRED,
      { FLAG(FLAG_BEHIND_PAINTING) },
      { WALK(OFFICE_IN_X, OFFICE_IN_Y), USE_OBJECT(OBJECT_PAINTING) } },
    { "Take the pipe key from the hole", WT_REQUIRED,
      { FLAG(FLAG_KEY_TAKEN) },
      { USE_AREA(AREA_HOLE) } },
    { "Listen to the radio", WT_OPTIONAL,
      { FLAG(FLAG_RADIO) },
      { USE_AREA(AREA_RADIO) } },
    { "Put the pipe key on the pipes by the machine", WT_REQUIRED,
      { FLAG(FLAG_KEY_IN_PIPE) },
      { ITEM_ON_AREA(ITEM_PIPE_KEY, AREA_JUNCTION) } },
    { "Turn the valve: the machine starts", WT_REQUIRED,
      { FLAG(FLAG_MACHINE_ON) },
      { USE_AREA(AREA_VALVE_WHEEL) } },
    { "Machine: open all eight clasps", WT_REQUIRED,
      { FLAG(FLAG_PORTCULLIS_UP) },
      { OPEN_PUZZLE(AREA_CONTROLS),
        PART(WHEEL_LEVER),
        PART(WHEEL_LEFT), PART(WHEEL_LEVER), PART(WHEEL_LEFT), PART(WHEEL_LEVER),
        PART(WHEEL_LEFT), PART(WHEEL_LEVER), PART(WHEEL_LEFT), PART(WHEEL_LEVER),
        PART(WHEEL_LEFT), PART(WHEEL_LEVER), PART(WHEEL_LEFT), PART(WHEEL_LEVER),
        PART(WHEEL_LEFT), PART(WHEEL_LEVER) } },
    { "Play the tape recorder in the lab", WT_REQUIRED,
      { FLAG(FLAG_TAPE_HEARD) },
      { WALK(LAB_IN_X, LAB_IN_Y), USE_AREA(AREA_RECORDER) } },
    { "Talk to the intercom before the boards", WT_BUG_CHECK,
      { ENCOUNTER_RAN(ENCOUNTER_INTERCOM), PLAYER_FREE, AREA_ON(AREA_INTERCOM) },
      { USE_AREA(AREA_INTERCOM), USE_AREA(AREA_INTERCOM) } },
    /* docs/bugs.md: A and S come down reversed and are swapped at once,
     * then the other letters: SALVATION only if the swap worked and
     * every letter kept its hotspot. */
    { "Letters moved before all came down: none lost", WT_BUG_CHECK,
      { FLAG(FLAG_SALVATION), PLAYER_FREE, AREA_ON(AREA_BOARD_SALVATION) },
      { OPEN_PUZZLE(AREA_BOARD_SALVATION), PART(2), PART(1),
        PART(SALVATION_SLOT + 0), PART(SALVATION_SLOT + 1),
        PART(3), PART(4), PART(5), PART(6), PART(0), PART(7), PART(8), WAIT(BOARD_FRAMES) } },
    { "First board: SALVATION", WT_REQUIRED,
      { FLAG(FLAG_SALVATION) },
      { OPEN_PUZZLE(AREA_BOARD_SALVATION), PART(1), PART(2), PART(3), PART(4), PART(5),
        PART(6), PART(0), PART(7), PART(8) } },
    { "Second board: THE YOUTH", WT_REQUIRED,
      { FLAG(FLAG_YOUTH) },
      { OPEN_PUZZLE(AREA_BOARD_YOUTH), PART(2), PART(4), PART(0), PART(7), PART(3),
        PART(1), PART(5), PART(6) } },
    { "Third board: KEY HIDES TO", WT_REQUIRED,
      { FLAG(FLAG_KEY_HIDES_TO) },
      { OPEN_PUZZLE(AREA_BOARD_KEY), PART(7), PART(1), PART(8), PART(3), PART(0),
        PART(2), PART(5), PART(4), PART(9), PART(6) } },
    /* docs/bugs.md, the microphone forgets the words: a talk before the
     * boards, a wrong code, half the words; then the next step's words
     * must all still show (a keyword not shown fails it). */
    { "Wrong words, a wrong code: the words stay", WT_BUG_CHECK,
      { PLAYER_FREE, AREA_ON(AREA_INTERCOM), FLAG_CLEAR(FLAG_WORDS_SAID) },
      { USE_AREA(AREA_INTERCOM), KEYWORD(KW_SALVATION), KEYWORD(KW_THE), KEYWORD(KW_KEY),
        KEYWORD(KW_ENTER) } },
    { "Half the words, then away: the words stay", WT_BUG_CHECK,
      { PLAYER_FREE, AREA_ON(AREA_INTERCOM), FLAG_CLEAR(FLAG_WORDS_SAID) },
      { USE_AREA(AREA_INTERCOM), KEYWORD(KW_YOUTH), KEYWORD(KW_HIDES) } },
    { "Tell the intercom the words", WT_REQUIRED,
      { FLAG(FLAG_WORDS_SAID) },
      { USE_AREA(AREA_INTERCOM), KEYWORD(KW_YOUTH), KEYWORD(KW_HIDES), KEYWORD(KW_THE),
        KEYWORD(KW_KEY), KEYWORD(KW_TO), KEYWORD(KW_SALVATION) } },
    { "Through the metal door", WT_REQUIRED,
      { SCENE_PAST(SCENE_LAB) },
      { USE_AREA(AREA_METAL_DOOR) } }
};

/* The stairs (SCN.009 scripts 2 .. 7): where each step area is walked
 * into, and where its script leaves the player. */
static const struct wt_link s_links[] = {
    { 0x228, 478, 543, 350, 731 },     /* script 2, down to the parapet */
    { 0x229, 370, 722, 495, 535 },     /* script 3, up from the parapet */
    { 0x22A, 275, 242, 285, 389 },     /* script 4, down from the machine */
    { 0x22B, 276, 378, 288, 236 },     /* script 5, up to the machine */
    { 0x22C, 550, 538, 615, 621 },     /* script 6, down to the office's way */
    { 0x22D, 602, 610, 541, 530 }      /* script 7, up from it */
};

const struct wt_chapter g_wt_chapter5 = {
    5, "The Laboratory", SCENE_LAB, s_steps, (int)(sizeof(s_steps) / sizeof(s_steps[0])),
    s_links, (int)(sizeof(s_links) / sizeof(s_links[0]))
};
