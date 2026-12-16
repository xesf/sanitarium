/*
 * lock.c - puzzle 3, the lock (chapter 2, script 148).
 *
 * Three wheels of 44 frames, a notch every 4; a click turns one a notch
 * up (the lower half) or down (the upper half). At 32, 28, 0 the lock
 * opens: flag 52. Lights blink at random beside it.
 */

#include "puzzle.h"
#include "puzzle_int.h"
#include "chapters/chapter2.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

enum {
    FLAG_LOCK_OPEN = 52,
    FLAG_LOCK_STARTED = 115     /* set as the puzzle starts */
};

/* g_puzzleLock_frameIndex_0 .. 2 (0x45A854 ..), _3 (0x45657C), _4 and
 * _5 (0x446AF8, -1 in the exe's data), _6 (0x456584), the counter
 * (0x456580), incrementLock (0x456588) and the ticks (0x45A35C,
 * 0x45A26C, 0x45A270). Only the wheels are reset. */
static struct {
    int wheel[3];
    int light;                  /* _3: graphic 40, 0 at rest */
    int blink[2];               /* _4, _5: graphics 42 and 43, -1 at rest */
    int open;                   /* _6: the opening's frame */
    int counter;
    int increment;
    u32 ticks[3];
} s = { { 4, 4, 4 }, 0, { -1, -1 }, 0, 0, 0, { 0, 0, 0 } };

/* What this frame draws over the background, in order. */
static struct {
    int n, frame, x, y;
} s_draws[8];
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

static void play(int n)
{
    sound_play(puzzle_sound(n), 0, g_sound_sfx_volume - 10, 0);
}

/* sntrm.exe 0x4564E0 g_puzzle_lock_polygons, set by WM_ASYLUM_INIT.
 * Puzzle_hitTest takes four points from 0, 2, 4 (the wheels' upper
 * halves) and 8, 10, 12 (their lower halves). */
static const int lock_points[16][2] = {
    { 159, 293 }, { 151, 318 }, { 179, 322 }, { 185, 298 },
    { 212, 303 }, { 207, 327 }, { 234, 332 }, { 239, 308 },
    { 149, 333 }, { 146, 365 }, { 172, 369 }, { 176, 338 },
    { 202, 345 }, { 200, 375 }, { 226, 379 }, { 231, 347 }
};
static const int halves[6] = { 0, 2, 4, 8, 10, 12 };

static int over(int x, int y)
{
    int i;

    for (i = 0; i < 6; i++) {
        if (puzzle_hit_test(lock_points, x, y, halves[i]) == 1) {
            return 1;
        }
    }
    return 0;
}

/* A wheel off its notch turns on, a frame every 4 (the counter is shared
 * by the three). */
static void settle(int w)
{
    if (s.wheel[w] % 4 == 0 || s.wheel[w] == 0) {
        return;
    }
    if (++s.counter > 3) {
        s.wheel[w] += s.increment ? 1 : -1;
        if (s.wheel[w] < 0) s.wheel[w] = 43;
        if (s.wheel[w] > 43) s.wheel[w] = 0;
        s.counter = 0;
    }
}

/* A blinking light: -1 at rest, 1 % of the frames it starts, then a
 * frame every 200 ms up to 23. */
static void blink(int k)
{
    if (s.blink[k] == -1) {
        s.ticks[k] = g_world.tick;
        if (game_rand() % 1000 < 10) {
            s.blink[k] = 0;
        }
    } else if (g_world.tick - s.ticks[k] > 200) {
        if (s.blink[k]++ > 22) {
            s.blink[k] = -1;
        }
        s.ticks[k] = g_world.tick;
    }
}

/* sntrm.exe 0x422A00 Puzzle_Lock_update */
static void lock_frame(void)
{
    struct cursor_info info;
    int hovering = over(g_puzzle_x, g_puzzle_y);
    resource_id cursor = puzzle_graphic(41);

    cursor_get_info(&info);
    if (hovering && info.anim != CURSOR_ANIM_BOUNCE) {
        cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_BOUNCE);
    } else if (!hovering && info.anim != CURSOR_ANIM_NONE) {
        cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_NONE);
    }

    if (s.wheel[0] != 32 || s.wheel[1] != 28 || s.wheel[2] != 0) {
        s_draw_count = 0;
        draw(15, s.wheel[0], 145, 292);
        draw(15, s.wheel[1], 173, 297);
        draw(15, s.wheel[2], 201, 302);
        draw(40, s.light, 337, 127);
        if (s.blink[0] != -1) draw(42, s.blink[0], 318, 102);
        if (s.blink[1] != -1) draw(43, s.blink[1], 318, 99);
    } else {
        /* Open: the screen changes every 10 frames only. */
        if (s.open == 5) {
            play(15);
        }
        if (s.counter++ > 8) {
            if (s.open++ <= 6) {
                s_draw_count = 0;
                draw(16, s.open - 1, 0, 264);
                s.counter = 0;
            } else {
                cursor_hide();
                game_global_flag1_set(1);
                game_flag_set(FLAG_LOCK_OPEN);
                play(16);
                puzzle_exit();
                s.open = 0;
                s.counter = 0;
                return;
            }
        }
    }
    settle(0);
    settle(1);
    settle(2);
    if (s.blink[0] != -1 || s.blink[1] == -1) {
        blink(0);
    }
    if (s.blink[1] != -1 || s.blink[0] == -1) {
        blink(1);
    }
    if (s.light != 0) {
        if (g_world.tick - s.ticks[2] > 100) {
            if (s.light++ > 14) {
                s.light = 0;
            }
            s.ticks[2] = g_world.tick;
        }
    } else {
        s.ticks[2] = g_world.tick;
        if (game_rand() % 1000 < 10) {
            s.light = 1;
        }
    }
    world_update_ambient();
}

static void lock_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(13), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < s_draw_count; i++) {
        puzzle_draw_graphic(s_draws[i].n, s_draws[i].frame, s_draws[i].x, s_draws[i].y);
    }
}

/* sntrm.exe 0x423250 Puzzle_Lock_handleEvent's WM_ASYLUM_INIT */
static void lock_init(void)
{
    resource_id cursor = puzzle_graphic(41);

    screen_clear(0);
    screen_load_palette(puzzle_graphic(14));
    game_flag_set(FLAG_LOCK_STARTED);
    cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_NONE);
    s_draw_count = 0;
}

/* sntrm.exe 0x422FD0 Puzzle_Lock_mouse: a notch up from the lower half,
 * down from the upper one. */
static void lock_mouse_down(int x, int y)
{
    int w;

    if (s.open != 0) {
        return;
    }
    for (w = 0; w < 3; w++) {
        if (puzzle_hit_test(lock_points, x, y, 8 + 2 * w) == 1) {
            if (s.wheel[w] % 4 == 0) {
                play(14);
            }
            s.increment = 1;
            if (s.wheel[w]++ > 42) {
                s.wheel[w] = 0;
            }
        }
    }
    for (w = 0; w < 3; w++) {
        if (puzzle_hit_test(lock_points, x, y, 2 * w) == 1) {
            if (s.wheel[w] % 4 == 0) {
                play(14);
            }
            if (--s.wheel[w] < 0) {
                s.wheel[w] = 43;
            }
            s.increment = 0;
        }
    }
}

static void lock_mouse_up(void)
{
}

static void lock_leave(void)
{
    puzzle_exit();
}

/* The pad's focus: the six halves' centres, upper ones first. */
static void lock_target(int i, int *x, int *y)
{
    int k;

    *x = *y = 0;
    for (k = 0; k < 4; k++) {
        *x += lock_points[halves[i] + k][0];
        *y += lock_points[halves[i] + k][1];
    }
    *x /= 4;
    *y /= 4;
}

const struct puzzle g_puzzle_lock = {
    "the lock", lock_init, lock_frame, lock_draw, lock_mouse_down, lock_mouse_up, lock_leave,
    lock_target, 6
};

/* sntrm.exe 0x4234C0 Puzzle_Lock_reset: the wheels, and chapter 2's
 * state. */
void puzzle_lock_reset(void)
{
    s.wheel[0] = s.wheel[1] = s.wheel[2] = 4;
    chapter2_reset();
}

/* The wheels in the save files' puzzle block (0x45A854 .. 0x45A85C,
 * Puzzle_Lock_reset's stores). */
void puzzle_lock_save(u8 *b)
{
    int i;

    for (i = 0; i < 3; i++) {
        wr_s32(b + PUZZLE_AT(0x45A854) + 4 * i, s.wheel[i]);
    }
}

void puzzle_lock_load(const u8 *b)
{
    int i;

    for (i = 0; i < 3; i++) {
        s.wheel[i] = rd_s32(b + PUZZLE_AT(0x45A854) + 4 * i);
    }
}
