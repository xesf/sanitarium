/*
 * wheel.c - puzzle 5, the wheel (chapter 5).
 *
 * A wheel of 8 positions; at each one the lever toggles three of the
 * eight locks (flags 253 to 260). With all eight open, flag 261 and back
 * to the scene. A button closes every open lock.
 */

#include "puzzle.h"
#include "puzzle_int.h"
#include "chapters/chapter5.h"
#include "cursor.h"
#include "extension.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

enum {
    FLAG_LOCK_FIRST = 253,      /* 253 .. 260: lock i is open */
    FLAG_LOCK_LAST = 260,
    FLAG_WHEEL_SOLVED = 261
};

/* sntrm.exe 0x4424E0 g_puzzleWheel_contacts: the locks (1 to 8) that
 * position p's lever reaches, [3p] to [3p + 2]. */
static const int contacts[24] = {
    1, 5, 7, 2, 6, 8, 1, 3, 7, 2, 4, 8, 1, 3, 5, 2, 4, 6, 3, 5, 7, 4, 6, 8
};

/* sntrm.exe 0x442540 g_puzzleWheel_flags: [3p] to [3p + 2] the flags
 * the lever toggles at position p (contacts' locks, 252 + lock), [24] to
 * [31] each lock's flag, [32] to [39] (0x4425C0) the spark graphic of
 * lock 1 to 8. */
static const int wheel_flags[40] = {
    253, 257, 259, 254, 258, 260, 253, 255, 259, 254, 256, 260, 253, 255, 257, 254,
    256, 258, 255, 257, 259, 256, 258, 260, 253, 254, 255, 256, 257, 258, 259, 260,
    57, 63, 62, 61, 58, 60, 64, 59
};

/* sntrm.exe 0x4425E0 g_puzzleWheel_resourceIndexes: the turn's graphic
 * from position p, to the right [p], to the left [8 + p]. */
static const int turns[16] = {
    39, 40, 42, 44, 46, 48, 50, 52, 38, 41, 43, 45, 47, 49, 51, 53
};

/* sntrm.exe 0x442620 g_puzzleWheel_points, by graphic: 3 the button, 4
 * to 11 the locks closed, 12 the light, 13 the lever, 14 to 21 the locks
 * open, 22 to 29 the wheel at rest, 30 its marks, 31 to 46 the turns
 * (read as g_puzzleWheel_resourceIndexes[2 g + 2], that is points[g -
 * 7]), 47 the lever's way back, 48 to 55 the sparks. */
static const int points[56][2] = {
    { 0, 0 }, { 0, 0 }, { 0, 0 }, { 250, 254 }, { 122, 24 }, { 208, 68 }, { 238, 160 },
    { 218, 234 }, { 162, 228 }, { 71, 222 }, { 22, 165 }, { 35, 70 }, { 278, 0 },
    { 536, 146 }, { 122, 24 }, { 208, 68 }, { 238, 160 }, { 218, 234 }, { 162, 228 },
    { 71, 222 }, { 22, 165 }, { 35, 70 }, { 342, 87 }, { 342, 87 }, { 342, 87 },
    { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 358, 268 },
    { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 },
    { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 },
    { 342, 87 }, { 342, 87 }, { 342, 87 }, { 342, 87 }, { 536, 146 }, { 406, 106 },
    { 402, 217 }, { 369, 128 }, { 368, 197 }, { 452, 184 }, { 470, 144 }, { 442, 116 },
    { 347, 166 }
};

/* sntrm.exe 0x4427E0 g_puzzleWheel_rects: turn right, turn left, the
 * lever, the button. */
static const struct rect rects[4] = {
    { 425, 268, 491, 407 }, { 358, 268, 424, 407 }, { 561, 251, 594, 324 },
    { 280, 276, 310, 400 }
};

/* g_puzzleWheel_frameIndexes (0x45697C, 12), _frameIndexes2 (0x446B10,
 * 8), and the rest from 0x456970 on and 0x45A8D4 (the position). */
static struct {
    int button;         /* [0]: graphic 3 */
    int lock[8];        /* [1] to [8] */
    int turn_frame;     /* [9] */
    int lever_frame;    /* [10] */
    int light;          /* [11]: graphic 12 */
    int spark[8];       /* frameIndexes2: -1 at rest */
    int position;       /* g_puzzleWheel_resourceIndex, 0 to 7 */
    int lever;          /* g_puzzleWheel_resourceIndexLever: 13 or 54 */
    int turn;           /* g_puzzleWheel_resourceIndexClock */
    int wheel;          /* g_puzzleWheel_frameIndexWheel */
    int right;          /* g_puzzleWheel_turnWheelRight */
    int turning;        /* g_puzzleWheel_showTurnedClock */
    int pulling;        /* g_puzzleWheel_moveLever */
    int pressing;       /* g_puzzleWheel_flag_3 */
    int rect;           /* g_puzzleWheel_currentRect */
} s = { 0, { 0 }, 0, 0, 0, { -1, -1, -1, -1, -1, -1, -1, -1 }, 0, 13, 0, 0, 0, 0, 0, 0, -2 };

static struct {
    int n, frame, x, y;
} s_draws[32];
static int s_draw_count;

static void draw(int n, int frame, int x, int y)
{
    if (s_draw_count < (int)(sizeof(s_draws) / sizeof(s_draws[0]))) {
        s_draws[s_draw_count].n = n;
        s_draws[s_draw_count].frame = frame;
        s_draws[s_draw_count].x = x;
        s_draws[s_draw_count].y = y;
        s_draw_count++;
    }
}

static int frames(int n)
{
    return graphic_frame_count(puzzle_graphic(n));
}

static void play(int n)
{
    sound_play(puzzle_graphic(n), 0, g_sound_sfx_volume, 0);
}

/* sntrm.exe 0x426FE0 Puzzle_Wheel_findRect */
static int find_rect(int x, int y)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (puzzle_in_rect(&rects[i], x, y)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x427030 Puzzle_Wheel_updateCursor */
static void update_cursor(void)
{
    int r = find_rect(g_puzzle_x, g_puzzle_y);
    resource_id id = puzzle_graphic(2);

    if (r != s.rect) {
        s.rect = r;
        cursor_set(id, 0, graphic_frame_count(id), -1, r == -1 ? CURSOR_ANIM_NONE : CURSOR_ANIM_BOUNCE);
    }
}

/* sntrm.exe 0x426EA0 Puzzle_Wheel_init: the locks at their last frame,
 * open or closed. */
static void wheel_start(void)
{
    int i;

    for (i = 0; i < 8; i++) {
        s.spark[i] = -1;
        s.lock[i] = frames(game_flag_get(FLAG_LOCK_FIRST + i) ? 14 + i : 4 + i) - 1;
    }
}

/* sntrm.exe 0x426F80 Puzzle_Wheel_updateIndex: the turn's graphic, and
 * the next position. */
static void update_index(void)
{
    s.turn = s.right ? turns[s.position] : turns[s.position + 8];
    s.position = s.right ? (s.position + 7) % 8 : (s.position + 1) % 8;
}

/* sntrm.exe 0x427580 Puzzle_Wheel_closeLocks */
static void close_locks(void)
{
    int i;

    for (i = 0; i < 8; i++) {
        if (game_flag_get(wheel_flags[24 + i])) {
            play(69);
            game_flag_clear(wheel_flags[24 + i]);
            s.lock[i] = 0;
        }
    }
}

/* sntrm.exe 0x4275E0 Puzzle_Wheel_toggleLocks: the three locks of this
 * position switch, each with a spark. */
static void toggle_locks(void)
{
    int i;

    for (i = 0; i < 8; i++) {
        s.spark[i] = -1;
    }
    for (i = 0; i < 3; i++) {
        int k = 3 * s.position + i, lock = contacts[k];

        game_flag_toggle(wheel_flags[k]);
        s.lock[lock - 1] = 0;
        s.spark[wheel_flags[31 + lock] - 57] = 0;
        play(game_flag_get(wheel_flags[k]) ? 68 : 69);
    }
}

/* sntrm.exe 0x4274D0 Puzzle_Wheel_checkFlags */
static int check_flags(void)
{
    int i;

    for (i = FLAG_LOCK_FIRST; i <= FLAG_LOCK_LAST; i++) {
        if (!game_flag_get(i)) {
            return 0;
        }
    }
    game_flag_set(FLAG_WHEEL_SOLVED);
    puzzle_exit();
    return 1;
}

/* sntrm.exe 0x427090 Puzzle_Wheel_update */
static void wheel_frame(void)
{
    int i;

    s_draw_count = 0;
    update_cursor();
    draw(12, s.light, points[12][0], points[12][1]);
    s.light = (s.light + 1) % frames(12);
    if (s.turning) {
        draw(s.turn, s.turn_frame, points[s.turn - 7][0], points[s.turn - 7][1]);
    } else {
        draw(22 + s.position, 0, points[22 + s.position][0], points[22 + s.position][1]);
    }
    draw(3, s.button, points[3][0], points[3][1]);
    if (s.pressing) {
        if (s.button == 0) {
            cursor_hide();
            play(65);
        }
        s.button = (s.button + 1) % frames(3);
        if (s.button == 0) {
            close_locks();
            s.pressing = 0;
            cursor_show();
        }
    }
    for (i = 0; i < 8; i++) {
        int n = game_flag_get(FLAG_LOCK_FIRST + i) ? 14 + i : 4 + i;

        draw(n, s.lock[i], points[n][0], points[n][1]);
        if (s.lock[i] != frames(n) - 1) {
            s.lock[i]++;
        }
    }
    for (i = 0; i < 8; i++) {
        if (s.spark[i] >= 0) {
            draw(57 + i, s.spark[i], points[48 + i][0], points[48 + i][1]);
            s.spark[i] = s.spark[i] == frames(57 + i) - 1 ? -1 : s.spark[i] + 1;
        }
    }
    if (s.lever == 13) {
        draw(13, s.lever_frame, points[13][0], points[13][1]);
    } else if (s.lever == 54) {
        draw(54, s.lever_frame, points[47][0], points[47][1]);
    }
    if (s.pulling) {
        if (s.lever_frame == 0 && s.lever == 13) {
            cursor_hide();
            play(67);
        }
        s.lever_frame = (s.lever_frame + 1) % frames(s.lever);
        if (s.lever_frame == 0) {
            if (s.lever == 54) {
                s.lever = 13;
                toggle_locks();
                s.pulling = 0;
                cursor_show();
            } else {
                s.lever = 54;
            }
        }
    }
    draw(30, s.wheel, points[30][0], points[30][1]);
    if (s.turning) {
        int n = frames(30);

        if (s.turn_frame == 0) {
            cursor_hide();
            play(66);
        }
        s.wheel = (s.right == 1 ? s.wheel + 1 : n + s.wheel - 1) % n;
        s.turn_frame = (s.turn_frame + 1) % frames(s.turn);
        if (s.turn_frame == 0) {
            s.turning = 0;
            cursor_show();
        }
    }
    check_flags();
}

static void wheel_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(0), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < s_draw_count; i++) {
        puzzle_draw_graphic(s_draws[i].n, s_draws[i].frame, s_draws[i].x, s_draws[i].y);
    }
    /* In the wide view with extension art, the rain falls on it too. */
    if (extension_has(puzzle_graphic(0), 0)) {
        world_draw_rain(0, 0, g_screen.width, g_screen.height);
    } else {
        world_draw_rain(g_screen.origin_x, 0, 640, 480);
    }
}

/* sntrm.exe 0x426DC0 Puzzle_Wheel_handleEvent's WM_ASYLUM_INIT: no
 * lightning here, the puzzle's palette. */
static void wheel_init(void)
{
    chapter5_lightning_reset();
    screen_load_palette(puzzle_graphic(1));
    s.rect = -2;
    update_cursor();
    cursor_show();
    wheel_start();
    s_draw_count = 0;
}

/* sntrm.exe 0x426F00 Puzzle_Wheel_mouseLeftDown */
static void wheel_mouse_down(int x, int y)
{
    switch (find_rect(x, y)) {
    case 0:
    case 1:
        s.turning = 1;
        s.turn_frame = 0;
        s.right = find_rect(x, y) == 0;
        update_index();
        break;
    case 2:
        s.pulling = 1;
        break;
    case 3:
        s.pressing = 1;
        break;
    default:
        break;
    }
}

static void wheel_mouse_up(void)
{
}

static void wheel_leave(void)
{
    puzzle_exit();
}

/* The pad's focus: the four rectangles' centres. */
static void wheel_target(int i, int *x, int *y)
{
    *x = (rects[i].left + rects[i].right) / 2;
    *y = (rects[i].top + rects[i].bottom) / 2;
}

const struct puzzle g_puzzle_wheel = {
    "the wheel", wheel_init, wheel_frame, wheel_draw, wheel_mouse_down, wheel_mouse_up,
    wheel_leave, wheel_target, 4
};

/* sntrm.exe 0x428D50 Puzzle_Wheel_reset: the wheel, the boards and the
 * lightning. */
void puzzle_wheel_reset(void)
{
    s.position = 0;
    s.button = 0;
    s.turn_frame = 0;
    s.lever = 13;
    s.lever_frame = 0;
    s.light = 0;
    s.turn = 0;
    s.wheel = 0;
    s.right = 0;
    puzzle_boards_reset();
    chapter5_lightning_reset();
}

/* g_puzzleWheel_resourceIndex in the save files' puzzle block. */
void puzzle_wheel_save(u8 *b)
{
    wr_s32(b + PUZZLE_AT(0x45A8D4), s.position);
}

void puzzle_wheel_load(const u8 *b)
{
    s.position = rd_s32(b + PUZZLE_AT(0x45A8D4));
}
