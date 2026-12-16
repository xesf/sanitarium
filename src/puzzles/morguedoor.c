/*
 * morguedoor.c - puzzle 11, the morgue door (chapter 7, scripts 13 and
 * 97).
 *
 * Two bolts, one above and one below, each turned by its gear through
 * three steps (gear_step, 0 .. 3). The valve at the top right winds the
 * right gear (rightGear, 0 .. 14); the lever beside it, pushed up or
 * down, lets the wound gear turn the upper or the lower gear one step.
 * The small levers between the gears let a gear run back to 0. The
 * wheel in the middle, turned left, draws a bolt that stands at step 3
 * (its lever's frame 15 and up); turned right, it pushes it back. Both
 * bolts drawn: flags 608, 384 and 391, and back to the scene.
 */

#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

#define OPEN_FLAG_DOOR 608
#define OPEN_FLAG_SHOWN 384
#define OPEN_FLAG_391 391
#define LAST_STEP 3             /* a gear's steps: 0 .. 3 */
#define WOUND 14                /* the right gear, wound */
#define LEVER_REST 4            /* the lever at the top right, at rest */
#define LEVER_UP 0
#define LEVER_DOWN 7
#define BOLT_AT_STEP_3 15       /* a bolt lever's frame at step 3 */
#define BOLT_PUSHED 20          /* its frame where the push back sounds */
#define DONE_WAIT 2000          /* ms, the busy wait after it opens */

/* The scene's graphics (WS_RESOURCES) and sounds (soundResourceIds). */
enum {
    G_BACKGROUND = 19,
    G_PALETTE = 20,
    G_TOP_BOLT = 21,
    G_BOTTOM_BOLT = 22,
    G_TOP_BOLT_OPEN = 23,
    G_BOTTOM_BOLT_OPEN = 24,
    G_VALVE = 25,
    G_WHEEL = 26,
    G_RIGHT_GEAR = 27,
    G_LEVER = 28,
    G_TOP_RELEASE = 29,
    G_BOTTOM_RELEASE = 30,
    G_TOP_GEAR = 31,
    G_BOTTOM_GEAR = 32,
    G_CURSOR = 33,
    S_WHEEL = 0,
    S_VALVE = 1,
    S_LEVER = 2,
    S_BOLT_IN = 3,
    S_BOLT_OUT = 4,
    S_GEAR_TURNS = 5,
    S_RELEASE = 6,
    S_GEAR_CLICK = 7,
    S_GEAR_BACK = 8
};

enum side { TOP, BOTTOM };

/* The hot rectangles (edges out), from Puzzle_MorgueDoor_mouseLeftDown
 * (0x42D1E0); its update tests the same ones for the cursor. */
static const struct rect top_release_rect = { 347, 124, 357, 154 };
static const struct rect bottom_release_rect = { 346, 339, 356, 386 };
static const struct rect valve_rect = { 515, 41, 605, 120 };
static const struct rect wheel_left_rect = { 267, 190, 325, 320 };
static const struct rect wheel_right_rect = { 325, 190, 383, 320 };
static const struct rect lever_up_rect = { 507, 124, 556, 177 };
static const struct rect lever_down_rect = { 556, 124, 605, 177 };

/* One bolt and its gear (0x4572xx and 0x45A9xx). */
struct bolt {
    int step;           /* g_puzzle_morguedoor_data_45A9D8 / _45A9DC */
    int lever;          /* frameIndex_topLever / _bottomLever */
    int open_frame;     /* frameIndex_topLeverOpened / _bottomLeverOpened */
    int is_open;        /* topLeverOpen / bottomLeverOpen: drawn open */
    int drawn;          /* flag6 / flag7: the bolt is out */
    int gear;           /* frameIndex_topGear / _bottomGear */
    int running_back;   /* moveTopGear / flag4 */
    int release;        /* frameIndex_topSmallLever / _bottomSmallLever */
    int count_lever, count_open, count_gear;
};

static struct {
    struct bolt b[2];
    int valve;          /* frameIndex_topRightValve */
    int wheel;          /* frameIndex_centerValve */
    int wheel_draws;    /* data_4572B0: turned left */
    int right_gear;     /* frameIndex_rightGear */
    int turning;        /* flag5: the right gear turns a gear */
    int lever;          /* frameIndex_topRightLever */
    int lever_up, lever_down;   /* data_4572A4, _4572A8 */
    enum side side;     /* data_4572AC: 1 the top one */
    int count_valve, count_wheel, count_right_gear, count_lever;
    int done;           /* both bolts out: waiting */
    u32 done_tick;
} s;

static const struct {
    int lever_g, open_g, gear_g;
    int lever_x, lever_y, open_x, open_y, gear_x, gear_y;
} s_art[2] = {
    { G_TOP_BOLT, G_TOP_BOLT_OPEN, G_TOP_GEAR, 47, 0, 80, 0, 276, 67 },
    { G_BOTTOM_BOLT, G_BOTTOM_BOLT_OPEN, G_BOTTOM_GEAR, 51, 236, 89, 230, 278, 378 }
};

static int in(const struct rect *r, int x, int y)
{
    return x > r->left && x < r->right && y > r->top && y < r->bottom;
}

static void play(int sound, int volume, int pan)
{
    sound_play(puzzle_sound(sound), 0, volume, pan);
}

static int reversed(void)
{
    return rd_s32(g_world.file.world + WS_STEREO_REVERSED) != 0;
}

/* A gear running back to 0 (its small lever was pulled): ten frames a
 * step. */
static void run_back(struct bolt *b)
{
    if (b->running_back && b->step >= 1 && b->step <= LAST_STEP) {
        if (--b->gear < 0) {
            if (b->step == 1) {
                b->step = 0;
                b->running_back = 0;
                sound_stop(puzzle_sound(S_GEAR_BACK));
                b->gear = 0;
            } else {
                b->step--;
                b->gear = 10;
            }
        }
    }
}

/* The bolt's lever stands at its step unless the bolt is out. */
static void follow_step(struct bolt *b, int moved)
{
    if (moved && !(b->drawn && b->step >= LAST_STEP)) {
        b->lever = 5 * b->step;
    }
}

/* The right gear has turned a gear one step. */
static void stepped(struct bolt *b)
{
    if (b->lever < BOLT_AT_STEP_3) {
        b->lever += 5;
    }
    if (b->step < LAST_STEP) {
        b->step++;
    }
    if (b->step == LAST_STEP && b->drawn == 1) {
        b->lever = b->count_lever - 1;
    }
}

/* The wheel turned left: the bolt's lever wiggles with it, or a bolt at
 * step 3 comes out. */
static void wheel_draws(struct bolt *b)
{
    if (b->lever >= BOLT_AT_STEP_3) {
        if (b->lever == BOLT_AT_STEP_3) {
            play(S_BOLT_OUT, g_sound_sfx_volume - 10, 0);
        }
        if (b->lever >= b->count_lever - 1) {
            b->is_open = 1;
            b->drawn = 1;
            s.wheel = 0;
        } else {
            b->lever++;
        }
    } else if (s.wheel >= 14) {
        b->lever = 5 * b->step;
    } else {
        b->lever = s.wheel / 3 + 5 * b->step;
    }
}

/* The wheel turned right: a bolt that is out goes back in. */
static void wheel_pushes(struct bolt *b)
{
    if (b->lever >= BOLT_AT_STEP_3) {
        if (b->lever == BOLT_PUSHED) {
            play(S_BOLT_IN, g_sound_sfx_volume - 10, 0);
        }
        if (b->lever <= BOLT_AT_STEP_3) {
            s.wheel = 0;
            b->drawn = 0;
        } else {
            b->lever--;
        }
        b->is_open = 0;
    } else {
        b->lever = s.wheel / 3 + 5 * b->step;
    }
}

static void stop_wheel(void)
{
    s.wheel = 0;
    sound_stop(puzzle_sound(S_WHEEL));
}

/* The lever at the top right reached its end: a wound right gear turns
 * the gear of its side. */
static void release(enum side side)
{
    if (s.right_gear != WOUND) {
        return;
    }
    if (s.b[side].step < LAST_STEP) {
        play(S_GEAR_CLICK, g_sound_sfx_volume, reversed() ? 2000 : -2000);
    }
    play(S_GEAR_TURNS, g_sound_sfx_volume - 100, reversed() ? -3000 : 3000);
    s.turning = 1;
}

static void wrap(int *frame, int count)
{
    if (*frame > count - 1 || *frame < 0) {
        *frame = 0;
    }
}

static void update_cursor(void)
{
    int x = g_puzzle_x, y = g_puzzle_y;
    int hot = in(&top_release_rect, x, y) || in(&bottom_release_rect, x, y) || in(&valve_rect, x, y)
              || in(&wheel_left_rect, x, y) || in(&wheel_right_rect, x, y) || in(&lever_up_rect, x, y)
              || in(&lever_down_rect, x, y);
    struct cursor_info c;

    cursor_get_info(&c);
    if (hot && c.anim != CURSOR_ANIM_BOUNCE) {
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_BOUNCE);
    } else if (!hot && c.anim != CURSOR_ANIM_NONE) {
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_NONE);
    }
}

/* sntrm.exe 0x42C610 Puzzle_MorgueDoor_update (its drawing is
 * morguedoor_draw). */
static void morguedoor_frame(void)
{
    struct bolt *top = &s.b[TOP], *bottom = &s.b[BOTTOM];
    int k;

    if (s.done) {
        /* The original waits here, the screen standing still. */
        if (g_world.tick - s.done_tick >= DONE_WAIT) {
            static const u8 black[768];

            s.done = 0;
            cursor_hide();
            game_global_flag1_set(1);
            screen_set_palette(black);
            puzzle_exit();
        }
        return;
    }
    update_cursor();
    for (k = 0; k < 2; k++) {
        int moved = s.b[k].running_back;

        run_back(&s.b[k]);
        follow_step(&s.b[k], moved);
    }

    /* The right gear unwinds into a gear of its side. */
    if (s.turning) {
        struct bolt *b = &s.b[s.side];
        int f = --s.right_gear;

        if (b->step < LAST_STEP) {
            b->gear = 10 * (WOUND - f) / WOUND;
        }
        if (f == 0) {
            s.turning = 0;
            stepped(b);
        }
    }

    /* The valve winds the right gear, a frame in three. */
    if (s.valve % 3 == 1 && s.right_gear < WOUND) {
        s.right_gear++;
    }
    if (s.right_gear > WOUND && s.valve == 4) {
        s.right_gear = WOUND;
    }

    /* The lever at the top right: pushed up, down, or back to rest. */
    if (s.lever_up) {
        if (--s.lever < LEVER_UP) {
            s.lever = LEVER_UP;
            s.lever_up = 0;
            release(TOP);
        }
    } else if (s.lever_down) {
        if (++s.lever > LEVER_DOWN) {
            s.lever = LEVER_DOWN;
            s.lever_down = 0;
            release(BOTTOM);
        }
    } else if (s.lever > LEVER_REST) {
        s.lever--;
    } else if (s.lever < LEVER_REST) {
        s.lever++;
    }

    if (s.valve != 0) {
        s.valve++;
    }

    /* The wheel. */
    if (s.wheel != 0) {
        if (s.wheel_draws) {
            if (top->drawn && top->lever >= BOLT_AT_STEP_3) {
                stop_wheel();
            } else if (bottom->drawn && bottom->lever >= BOLT_AT_STEP_3) {
                stop_wheel();
            } else {
                s.wheel++;
                wheel_draws(top);
                wheel_draws(bottom);
            }
        } else if ((top->drawn != 1 && top->lever >= BOLT_AT_STEP_3)
                   || (bottom->drawn != 1 && bottom->lever >= BOLT_AT_STEP_3)) {
            stop_wheel();
        } else {
            s.wheel--;
            wheel_pushes(top);
            wheel_pushes(bottom);
        }
    }

    for (k = 0; k < 2; k++) {
        if (s.b[k].gear > s.b[k].count_gear - 1) {
            s.b[k].gear = 0;
        }
        wrap(&s.b[k].open_frame, s.b[k].count_open);
    }
    if (bottom->lever > bottom->count_lever - 1) {
        bottom->lever = 0;
    }
    wrap(&s.valve, s.count_valve);
    if (s.wheel > s.count_wheel - 1) {
        s.wheel = 0;
    }
    if (s.right_gear > s.count_right_gear - 1) {
        s.right_gear = 0;
    }
    if (s.lever > s.count_lever - 1) {
        s.lever = 0;
    }

    /* The small levers: pulled, a gear runs back to 0. Only the upper
     * one sets its gear's frame (to 10), so the lower gear's first step
     * back is at once. */
    for (k = 0; k < 2; k++) {
        struct bolt *b = &s.b[k];

        if (b->release != 0 && ++b->release > 5) {
            b->release = 0;
            if (b->step > 0) {
                b->running_back = 1;
                play(S_GEAR_BACK, g_sound_sfx_volume - 10, 0);
            }
            if (k == TOP) {
                b->gear = 10;
            }
        }
    }

    if (top->drawn == 1 && bottom->drawn == 1) {
        game_flag_set(OPEN_FLAG_DOOR);
        game_flag_set(OPEN_FLAG_SHOWN);
        game_flag_set(OPEN_FLAG_391);
        s.done = 1;
        s.done_tick = g_world.tick;
    }
}

static void morguedoor_draw(void)
{
    int k;

    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), 0, g_screen.origin_x, 0, 0);
    for (k = 0; k < 2; k++) {
        puzzle_draw_graphic(s_art[k].lever_g, s.b[k].lever, s_art[k].lever_x, s_art[k].lever_y);
    }
    for (k = 0; k < 2; k++) {
        if (s.b[k].is_open) {
            puzzle_draw_graphic(s_art[k].open_g, s.b[k].open_frame, s_art[k].open_x, s_art[k].open_y);
        }
    }
    puzzle_draw_graphic(G_VALVE, s.valve, 515, 41);
    puzzle_draw_graphic(G_WHEEL, s.wheel, 267, 190);
    puzzle_draw_graphic(G_RIGHT_GEAR, s.right_gear, 388, 105);
    puzzle_draw_graphic(G_LEVER, s.lever, 491, 143);
    puzzle_draw_graphic(G_TOP_RELEASE, s.b[TOP].release, 347, 124);
    puzzle_draw_graphic(G_BOTTOM_RELEASE, s.b[BOTTOM].release, 346, 339);
    for (k = 0; k < 2; k++) {
        puzzle_draw_graphic(s_art[k].gear_g, s.b[k].gear, s_art[k].gear_x, s_art[k].gear_y);
    }
}

static int count(int g)
{
    return graphic_frame_count(puzzle_graphic(g));
}

/* sntrm.exe 0x42D430 Puzzle_MorgueDoor_handleEvent's WM_ASYLUM_INIT. It
 * ends with a click where the pointer stands, left out here as in the
 * other puzzles: the pointer is where the scene was clicked. */
static void morguedoor_init(void)
{
    int k;

    cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_NONE);
    for (k = 0; k < 2; k++) {
        s.b[k].count_lever = count(s_art[k].lever_g);
        s.b[k].count_open = count(s_art[k].open_g);
        s.b[k].count_gear = count(s_art[k].gear_g);
    }
    s.count_valve = count(G_VALVE);
    s.count_wheel = count(G_WHEEL);
    s.count_right_gear = count(G_RIGHT_GEAR);
    s.count_lever = count(G_LEVER);
    s.done = 0;
    screen_load_palette(puzzle_graphic(G_PALETTE));
}

/* sntrm.exe 0x42D1E0 Puzzle_MorgueDoor_mouseLeftDown */
static void morguedoor_down(int x, int y)
{
    if (s.done) {
        return;
    }
    if (in(&top_release_rect, x, y)) {
        s.b[TOP].release = 1;
        play(S_RELEASE, g_sound_sfx_volume - 10, 0);
    }
    if (in(&bottom_release_rect, x, y)) {
        s.b[BOTTOM].release = 1;
        play(S_RELEASE, g_sound_sfx_volume - 10, 0);
    }
    if (in(&valve_rect, x, y)) {
        if (s.valve == 0) {
            s.valve = 1;
            play(S_VALVE, g_sound_sfx_volume - 10, 0);
        }
        return;
    }
    if (in(&wheel_left_rect, x, y)) {
        if (s.wheel == 0) {
            s.wheel = 1;
            play(S_WHEEL, g_sound_sfx_volume - 10, 0);
            s.wheel_draws = 1;
        }
        return;
    }
    if (in(&wheel_right_rect, x, y)) {
        if (s.wheel == 0) {
            s.wheel = 14;
            play(S_WHEEL, g_sound_sfx_volume - 10, 0);
            s.wheel_draws = 0;
        }
        return;
    }
    if (s.lever != LEVER_REST) {
        return;
    }
    if (in(&lever_up_rect, x, y)) {
        play(S_LEVER, g_sound_sfx_volume - 10, 0);
        s.lever_up = 1;
        s.side = TOP;
    } else if (in(&lever_down_rect, x, y)) {
        play(S_LEVER, g_sound_sfx_volume - 10, 0);
        s.lever_down = 1;
        s.side = BOTTOM;
    }
}

static void morguedoor_up(void)
{
}

/* WM_RBUTTONUP (a key goes back without the black). */
static void morguedoor_leave(void)
{
    static const u8 black[768];

    if (s.done) {
        return;
    }
    cursor_hide();
    game_global_flag1_set(1);
    screen_set_palette(black);
    puzzle_exit();
}

/* The pad: each hot rectangle's middle. */
static void morguedoor_target(int i, int *x, int *y)
{
    static const struct rect *const rects[7] = {
        &valve_rect, &lever_up_rect, &lever_down_rect, &top_release_rect,
        &wheel_left_rect, &wheel_right_rect, &bottom_release_rect
    };

    *x = (rects[i]->left + rects[i]->right) / 2;
    *y = (rects[i]->top + rects[i]->bottom) / 2;
}

/* Its part of Puzzle_Morgue_reset (0x42E0B0): the lever at rest and both
 * gears at 0. The original keeps the rest from the program's start. */
void puzzle_morguedoor_reset(void)
{
    memset(&s, 0, sizeof(s));
    s.lever = LEVER_REST;
    s.side = BOTTOM;
}

const struct puzzle g_puzzle_morguedoor = {
    "the morgue door", morguedoor_init, morguedoor_frame, morguedoor_draw, morguedoor_down,
    morguedoor_up, morguedoor_leave, morguedoor_target, 7
};

/* The bolts in the save files' puzzle block (0x45A9D8 .. 0x45A9EC):
 * the steps, whether each is out (flag6, flag7) and drawn open. */
void puzzle_morguedoor_save(u8 *b)
{
    int i;

    for (i = 0; i < 2; i++) {
        wr_s32(b + PUZZLE_AT(0x45A9D8) + 4 * i, s.b[i].step);
        wr_s32(b + PUZZLE_AT(0x45A9E0) + 4 * i, s.b[i].drawn);
        wr_s32(b + PUZZLE_AT(0x45A9E8) + 4 * i, s.b[i].is_open);
    }
}

void puzzle_morguedoor_load(const u8 *b)
{
    int i;

    for (i = 0; i < 2; i++) {
        s.b[i].step = rd_s32(b + PUZZLE_AT(0x45A9D8) + 4 * i);
        s.b[i].drawn = rd_s32(b + PUZZLE_AT(0x45A9E0) + 4 * i);
        s.b[i].is_open = rd_s32(b + PUZZLE_AT(0x45A9E8) + 4 * i);
    }
}
