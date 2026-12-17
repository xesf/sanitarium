/*
 * hivemachine.c - puzzle 15, the hive machine (chapter 6).
 *
 * Five buttons, each with its own sound. Six presses are compared with
 * the tune the machine wants: right, flag 834 and back to the scene;
 * wrong, a buzz and the machine starts over.
 */

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

#define BUTTONS 5
#define PRESSES 6
#define SOLVED_FLAG 834

/* The scene's graphics (WS_RESOURCES) the machine uses. */
enum {
    G_BACKGROUND = 8,
    G_PALETTE = 9,
    G_RESULT = 9,           /* + 1 wrong, + 2 right */
    G_CURSOR = 12,
    G_BUTTON = 13,          /* 13 to 17: at rest, swaying */
    G_BUTTON_PRESSED = 18,  /* 18 to 22: pressed */
    G_DOT = 84,             /* a press made */
    G_WRONG_SOUND = 85,
    G_RIGHT_SOUND = 86
};

/* How a button at rest sways: its frame goes up, then down. */
enum { SWAY_UP = 512, SWAY_DOWN = 1024 };

/* sntrm.exe 0x4429C0 handleMessage16_dword_4429C0: the tune, as the
 * sounds' graphics (a button's, from sounds[] below). */
static const int tune[PRESSES] = { 24, 25, 25, 23, 27, 26 };

/* sntrm.exe 0x4429D8 handleMessage16_dword_4429D8: each button's
 * sound. */
static const int sounds[BUTTONS] = { 27, 25, 26, 23, 24 };

/* sntrm.exe 0x4429F0 handleMessage16_Points01: the buttons, then where
 * the result shows (wrong [5], right [6]). */
static const int points[BUTTONS + 2][2] = {
    { 247, 104 }, { 377, 171 }, { 318, 251 }, { 221, 249 }, { 166, 154 }, { 318, 372 },
    { 271, 369 }
};

/* sntrm.exe 0x442A28 handleMessage16_Points02: the dots, one a press. */
static const int dots[PRESSES][2] = {
    { 259, 410 }, { 279, 411 }, { 299, 411 }, { 319, 412 }, { 339, 413 }, { 359, 413 }
};

/* 0x4571F4 .. 0x457240 */
static struct {
    int done;               /* handleMessage16_dword_4571F4: the result shows */
    struct {
        int frame;          /* in half frames */
        int graphic;
        int sway;
    } button[BUTTONS];      /* handleMessage16_dword_4571F8 */
    int count;              /* handleMessage16_dword_457234 */
    int result;             /* handleMessage16_Index02: 1 wrong, 2 right */
    int wait;               /* handleMessage16_dword_45723C */
    int pressed[PRESSES];   /* handleMessage16_dword_457240 */
    int rect;               /* g_puzzleHiveMachine_rectIndex */
} s;

static struct {
    int n, frame, x, y;
} s_draws[BUTTONS + PRESSES + 1];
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

/* sntrm.exe 0x429500 Puzzle_HiveMachine_findRect: the button under (x,
 * y), by its pixels. */
static int find_button(int x, int y)
{
    int i;

    for (i = 0; i < BUTTONS; i++) {
        if (world_hit_pixel(puzzle_graphic(s.button[i].graphic), s.button[i].frame / 2,
                            x - points[i][0], y - points[i][1], 0)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x429490 Puzzle_HiveMachine_updateCursor */
static void update_cursor(void)
{
    int r = find_button(g_puzzle_x, g_puzzle_y);
    resource_id id = puzzle_graphic(G_CURSOR);

    if (r != s.rect) {
        s.rect = r;
        cursor_set(id, 0, graphic_frame_count(id), -1, r == -1 ? CURSOR_ANIM_NONE : CURSOR_ANIM_BOUNCE);
    }
}

/* sntrm.exe 0x429340 Puzzle_HiveMachine_init */
static void start(void)
{
    int i;

    s.done = 0;
    for (i = 0; i < BUTTONS; i++) {
        s.button[i].frame = 0;
        s.button[i].graphic = G_BUTTON + i;
        s.button[i].sway = SWAY_UP;
    }
    s.count = 0;
    for (i = 0; i < PRESSES; i++) {
        s.pressed[i] = 0;
    }
    s.result = 0;
}

/* sntrm.exe 0x429780 Puzzle_HiveMachine_playSound: once the sixth
 * press has played, right or wrong. */
static void check_tune(void)
{
    int i, right = 1;

    if (s.count != PRESSES || s.done) {
        return;
    }
    s.wait = 0;
    for (i = 0; i < PRESSES; i++) {
        right &= s.pressed[i] == tune[i];
    }
    s.done = 1;
    if (right) {
        game_flag_set(SOLVED_FLAG);
        s.result = 2;
        sound_play(puzzle_graphic(G_RIGHT_SOUND), 0, g_sound_sfx_volume, 0);
    } else {
        s.result = 1;
        sound_play(puzzle_graphic(G_WRONG_SOUND), 0, g_sound_sfx_volume, 0);
    }
}

/* sntrm.exe 0x4295F0 Puzzle_HiveMachine_updateScreen */
static void update_screen(void)
{
    int i;

    for (i = 0; i < BUTTONS; i++) {
        int g = s.button[i].graphic;

        draw(g, s.button[i].frame / 2, points[i][0], points[i][1]);
        if (g >= G_BUTTON_PRESSED) {
            /* Pressed: once through, then back to swaying. */
            if (++s.button[i].frame >= 2 * frames(g)) {
                s.button[i].graphic -= G_BUTTON_PRESSED - G_BUTTON;
                s.button[i].frame = 0;
                check_tune();
            }
        } else if (s.button[i].sway == SWAY_UP) {
            if (++s.button[i].frame >= 2 * frames(g)) {
                s.button[i].frame--;
                s.button[i].sway = SWAY_DOWN;
            }
        } else if (s.button[i].sway == SWAY_DOWN) {
            if (--s.button[i].frame < 0) {
                s.button[i].frame = 0;
                s.button[i].sway = SWAY_UP;
            }
        }
    }
    for (i = 0; i < PRESSES && s.pressed[i] != 0; i++) {
        draw(G_DOT, 0, dots[i][0], dots[i][1]);
    }
    if (s.result) {
        draw(G_RESULT + s.result, 0, points[s.result + 4][0], points[s.result + 4][1]);
    }
}

/* sntrm.exe 0x429390 Puzzle_HiveMachine_mouseright */
static void hive_leave(void)
{
    puzzle_exit();
}

/* sntrm.exe 0x429580 Puzzle_HiveMachine_update: after the result, 60
 * frames, then out (right) or again (wrong). */
static void hive_frame(void)
{
    s_draw_count = 0;
    update_cursor();
    update_screen();
    if (s.done) {
        if (s.wait <= 60) {
            s.wait++;
        } else {
            cursor_show();
            if (game_flag_get(SOLVED_FLAG)) {
                hive_leave();
            } else {
                s.done = 0;
                for (s.count = 0; s.count < PRESSES; s.count++) {
                    s.pressed[s.count] = 0;
                }
                s.count = 0;
                s.result = 0;
            }
        }
    }
}

static void hive_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < s_draw_count; i++) {
        puzzle_draw_graphic(s_draws[i].n, s_draws[i].frame, s_draws[i].x, s_draws[i].y);
    }
}

/* sntrm.exe 0x429290 Puzzle_HiveMachine_handleEvent's WM_ASYLUM_INIT */
static void hive_init(void)
{
    start();
    screen_load_palette(puzzle_graphic(G_PALETTE));
    s.rect = -2;
    update_cursor();
    cursor_show();
    s_draw_count = 0;
}

/* sntrm.exe 0x4293B0 Puzzle_HiveMachine_mouseleft: the button plays its
 * sound and its press; the sixth hides the cursor until the result. */
static void hive_mouse_down(int x, int y)
{
    int i = find_button(x, y);

    if (i < 0 || s.count >= PRESSES) {
        return;
    }
    s.button[i].graphic = G_BUTTON_PRESSED + i;
    s.button[i].frame = 0;
    s.pressed[s.count] = sounds[i];
    sound_play(puzzle_graphic(sounds[i]), 0, 0, 0);
    if (++s.count == PRESSES && !s.done) {
        cursor_hide();
    }
}

static void hive_mouse_up(void)
{
}

/* The pad's focus: on each button as it is drawn now, near its middle
 * (find_button tests the frame drawn: at rest, the button sways, and a
 * point on its rest frame can miss it). */
static void hive_target(int i, int *x, int *y)
{
    int px = 0, py = 0;

    puzzle_solid_point(puzzle_graphic(s.button[i].graphic), s.button[i].frame / 2, &px, &py);
    *x = points[i][0] + px;
    *y = points[i][1] + py;
}

const struct puzzle g_puzzle_hive_machine = {
    "the hive machine", hive_init, hive_frame, hive_draw, hive_mouse_down, hive_mouse_up,
    hive_leave, hive_target, BUTTONS
};
