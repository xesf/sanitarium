/*
 * fisherman.c - puzzle 14, the fisherman (chapter 8).
 *
 * Six panels side by side, each lit once pressed (flags 801 to 806),
 * and a button below that puts them all out. Pressed in the order 4, 2,
 * 0, 1, 5, 3 they set flag 619 and the puzzle ends; any other press on
 * the way starts the count over.
 */

#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

#define PANELS 6
#define SOLVED_FLAG 619
#define PANEL_FLAG 801          /* 801 .. 806: panel n lit */

/* The scene's graphics (WS_RESOURCES) and sounds (WS_SOUNDS). */
enum {
    G_BACKGROUND = 38,
    G_PALETTE = 39,
    G_PANEL_LIT = 40,           /* 40 .. 45 */
    G_CURSOR = 47,
    S_PANEL = 9,
    S_CLEAR = 10
};

/* The clear button: from POINTS_CLEAR, this wide and high. */
enum { CLEAR_W = 70, CLEAR_H = 30 };

/* The count of right presses (g_puzzle_fisherman_counter) once the
 * sequence is through. */
#define COUNT_SOLVED 6

/* Frames before the panels go out after the button, and before the end
 * once solved (g_puzzle_fisherman_dword_45A12C). */
#define CLEAR_WAIT 5
#define SOLVED_WAIT 10

/* sntrm.exe 0x4572E0 g_puzzle_fisherman_polygons, set by
 * Puzzle_Fisherman_reset (0x42F770, immediates, checked: [6] at
 * 0x457310 is 277, 398): where each lit panel is drawn [0 .. 5], the
 * clear button [6], then each panel's 4 corners [7 + 4n]. */
enum { POINTS_CLEAR = 6, POINTS_PANELS = 7 };

static const int points[POINTS_PANELS + 4 * PANELS][2] = {
    { 10, 53 },   { 113, 52 },  { 222, 46 },  { 328, 51 },  { 426, 51 },  { 523, 49 },
    { 277, 398 },
    { 30, 44 },   { 112, 44 },  { 93, 400 },  { 0, 400 },
    { 130, 44 },  { 210, 44 },  { 201, 400 }, { 112, 400 },
    { 224, 44 },  { 315, 44 },  { 309, 400 }, { 219, 400 },
    { 326, 44 },  { 411, 44 },  { 415, 400 }, { 326, 400 },
    { 422, 44 },  { 506, 44 },  { 526, 400 }, { 434, 400 },
    { 523, 44 },  { 607, 44 },  { 640, 400 }, { 545, 400 }
};

/* 0x45AABC .. 0x45AAD8, and 0x45A12C, 0x45A130 */
static struct {
    int lit[PANELS];        /* g_puzzle_fisherman_state */
    int clearing;           /* g_puzzle_fisherman_dword_45AAD4: the button */
    int count;              /* g_puzzle_fisherman_counter: right presses */
    int wait;               /* g_puzzle_fisherman_dword_45A12C */
    int ready;              /* g_puzzle_fisherman_dword_45A130: drawn once */
} s;

static int s_cursor_anim = -1;

static int in_clear(int x, int y)
{
    return points[POINTS_CLEAR][0] < x && points[POINTS_CLEAR][1] < y
           && points[POINTS_CLEAR][0] + CLEAR_W > x && points[POINTS_CLEAR][1] + CLEAR_H > y;
}

static int in_panel(int i, int x, int y)
{
    return puzzle_hit_test2(points, x, y, POINTS_PANELS + 4 * i) == 1;
}

static void set_cursor(int anim)
{
    if (anim != s_cursor_anim) {
        s_cursor_anim = anim;
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, (enum cursor_anim)anim);
    }
}

/* sntrm.exe 0x42FA30 Puzzle_Fisherman_setFlags: panel n lit, and the
 * count goes on when n is the next of 4, 2, 0, 1, 5, 3. */
static void press(int n)
{
    /* The panel that is right after `count` right presses. */
    static const int order[COUNT_SOLVED] = { 4, 2, 0, 1, 5, 3 };

    game_flag_set(PANEL_FLAG + n);
    if (n == 4) {
        s.count = s.count == 0;     /* the first, only from the start */
    } else if (s.count < COUNT_SOLVED && order[s.count] == n) {
        s.count++;
        if (s.count == COUNT_SOLVED) {
            s.ready = 0;
        }
    } else {
        s.count = 0;
    }
}

/* sntrm.exe 0x42F770 Puzzle_Fisherman_reset. It also clears chapter 8's
 * lights (g_scene.field_E8610 / _E8628), which Scene_load reads again
 * from the scene; see chapters/chapter8.c. */
void puzzle_fisherman_reset(void)
{
    memset(&s, 0, sizeof(s));
}

/* sntrm.exe 0x42F510 Puzzle_Fisherman_mouseDown */
static void fisherman_down(int x, int y)
{
    int i;

    if (!s.ready) {
        return;
    }
    for (i = 0; i < PANELS; i++) {
        if (in_panel(i, x, y) && !s.lit[i]) {
            sound_play(puzzle_sound(S_PANEL), 0, g_sound_sfx_volume - 10, 0);
            s.lit[i] = 1;
            press(i);
        }
    }
    if (in_clear(x, y)) {
        sound_play(puzzle_sound(S_CLEAR), 0, g_sound_sfx_volume - 10, 0);
        for (i = 0; i < PANELS; i++) {
            game_flag_clear(PANEL_FLAG + i);
        }
        s.clearing = 1;
    }
    if (s.clearing) {
        s.ready = 0;
    }
}

static void fisherman_up(void)
{
}

/* sntrm.exe 0x42F630 Puzzle_Fisherman_handleEvent, message 5122 (the
 * puzzle starts): the panels whose flags went out are out; after a solve
 * it starts afresh. */
static void fisherman_init(void)
{
    int i;

    s_cursor_anim = -1;
    set_cursor(CURSOR_ANIM_BOUNCE);
    for (i = 0; i < PANELS; i++) {
        if (!game_flag_get(PANEL_FLAG + i)) {
            s.lit[i] = 0;
        }
    }
    if (s.count == COUNT_SOLVED) {
        game_flag_clear(SOLVED_FLAG);
        s.count = 0;
    }
    s.ready = 0;
    screen_load_palette(puzzle_graphic(G_PALETTE));
}

/* sntrm.exe 0x42F310 Puzzle_Fisherman_update */
static void fisherman_frame(void)
{
    int i, over = 0;

    for (i = 0; i < PANELS; i++) {
        over |= in_panel(i, g_puzzle_x, g_puzzle_y) && !s.lit[i];
    }
    set_cursor(over || in_clear(g_puzzle_x, g_puzzle_y) ? CURSOR_ANIM_BOUNCE : CURSOR_ANIM_NONE);
    s.ready = 1;
    if (s.clearing == 1 && s.wait++ >= CLEAR_WAIT) {
        memset(s.lit, 0, sizeof(s.lit));
        s.clearing = 0;
        for (i = 0; i < PANELS; i++) {
            game_flag_clear(PANEL_FLAG + i);
        }
        s.ready = 1;
        s.wait = 0;
    }
    if (s.count == COUNT_SOLVED && s.wait++ >= SOLVED_WAIT) {
        s.wait = 0;
        game_flag_set(SOLVED_FLAG);
        screen_load_palette(world_scene_palette());
        puzzle_exit();
    }
}

static void fisherman_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < PANELS; i++) {
        if (s.lit[i] == 1) {
            puzzle_draw_graphic(G_PANEL_LIT + i, 0, points[i][0], points[i][1]);
        }
    }
}

/* Puzzle_Fisherman_handleEvent, WM_RBUTTONDOWN */
static void fisherman_leave(void)
{
    static const u8 black[768];

    cursor_hide();
    game_global_flag1_set(1);
    screen_set_palette(black);
    puzzle_exit();
}

/* The pad: the six panels (the middle of their corners, absent once
 * lit), then the button. */
static void fisherman_target(int i, int *x, int *y)
{
    if (i < PANELS) {
        int k, sx = 0, sy = 0;

        if (s.lit[i]) {
            *x = *y = PUZZLE_NO_TARGET;
            return;
        }
        for (k = 0; k < 4; k++) {
            sx += points[POINTS_PANELS + 4 * i + k][0];
            sy += points[POINTS_PANELS + 4 * i + k][1];
        }
        *x = sx / 4;
        *y = sy / 4;
    } else {
        *x = points[POINTS_CLEAR][0] + CLEAR_W / 2;
        *y = points[POINTS_CLEAR][1] + CLEAR_H / 2;
    }
}

const struct puzzle g_puzzle_fisherman = {
    "the fisherman", fisherman_init, fisherman_frame, fisherman_draw, fisherman_down, fisherman_up,
    fisherman_leave, fisherman_target, PANELS + 1
};

/* The panels, the clear button and the count in the save files' puzzle
 * block (0x45AABC .. 0x45AAD8). */
void puzzle_fisherman_save(u8 *b)
{
    int i;

    for (i = 0; i < PANELS; i++) {
        wr_s32(b + PUZZLE_AT(0x45AABC) + 4 * i, s.lit[i]);
    }
    wr_s32(b + PUZZLE_AT(0x45AAD4), s.clearing);
    wr_s32(b + PUZZLE_AT(0x45AAD8), s.count);
}

void puzzle_fisherman_load(const u8 *b)
{
    int i;

    for (i = 0; i < PANELS; i++) {
        s.lit[i] = rd_s32(b + PUZZLE_AT(0x45AABC) + 4 * i);
    }
    s.clearing = rd_s32(b + PUZZLE_AT(0x45AAD4));
    s.count = rd_s32(b + PUZZLE_AT(0x45AAD8));
}
