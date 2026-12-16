/*
 * puzzle.c - the puzzles (see puzzle.h).
 */

#include <stdlib.h>
#include <string.h>

#include "puzzle.h"
#include "chapter2.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "input.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "world.h"

static int s_current = -1;

/* The puzzle's pointer this frame, 640 x 480; with a pad, the centre of
 * the part in focus. */
static int s_x = 320, s_y = 240;
static int s_pad;
static int s_focus;

static resource_id graphic(int n)
{
    return rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)n);
}

static void play(int n)
{
    sound_play(graphic(n), 0, g_sound_sfx_volume, 0);
}

static void queue(int n, int frame, int x, int y, int priority)
{
    screen_queue_add(graphic(n), frame, g_screen.origin_x + x, y, 0, 0, priority);
}

struct rect {
    int left, top, right, bottom;
};

/* sntrm.exe 0x41C0D0 Puzzle_VCR_inPolygon (a rectangle, edges in) */
static int in_rect(const struct rect *r, int x, int y)
{
    return x >= r->left && x <= r->right && y >= r->top && y <= r->bottom;
}

/* Back to the scene: Game_switchEventHandler(Scene_handleEvent), with
 * the scene's WM_ASYLUM_INIT. */
/* (sntrm.exe 0x420070 Puzzle_exit, for the others) */
static void back_to_scene(void)
{
    screen_queue_clear();
    screen_clear(0);
    s_current = -1;
    world_resume();
}

/* ------------------------------------------------------------------ */
/* 0: the VCR (chapter 1)                                              */

/* sntrm.exe 0x446780 g_puzzle_VCR_Polygons: rewind, stop, play, power,
 * the black, red and yellow holes, and where the black, red and yellow
 * jacks rest (checked against the exe). */
static const struct rect vcr_rects[10] = {
    { 247, 343, 314, 387 }, { 331, 348, 379, 395 }, { 396, 353, 466, 399 },
    { 507, 342, 563, 389 }, { 340, 406, 371, 431 }, { 410, 411, 441, 435 },
    { 483, 416, 514, 444 }, { 0, 411, 60, 480 },    { 76, 428, 160, 480 },
    { 187, 439, 240, 480 }
};

enum { VCR_REWIND, VCR_STOP, VCR_PLAY, VCR_POWER, VCR_HOLE = 4, VCR_JACK = 7 };

/* 0x45A820 .. 0x45A84C. Buttons: 0 off, 1 on, 2 pressed while off, 3
 * pressed while on. holes[]: the jack (1 black, 2 red, 3 yellow) in
 * each, or 0. jacks[]: 0 resting, 1 .. 3 in that hole, 4 held. */
static struct {
    int power, rewind, play, stop;
    int holes[3];
    int jacks[3];
    int tv_frame;
    int done;
} s_vcr;

static int vcr_held(void)
{
    if (s_vcr.jacks[0] == 4) return 1;
    if (s_vcr.jacks[1] == 4) return 2;
    return s_vcr.jacks[2] == 4 ? 3 : 0;
}

static void vcr_hold(void)
{
    cursor_hide();
}

static void vcr_release(void)
{
    cursor_show();
}

/* A click on hole `h` (0 .. 2) holding jack `held` (0 none): the jack in
 * it comes out into the hand, the one held goes in. */
static void vcr_hole(int h, int held)
{
    if (s_vcr.holes[h]) {
        if (h == 2) {
            /* Twice in the original when the yellow jack was in it. */
            sound_stop(graphic(47));
        }
        s_vcr.jacks[s_vcr.holes[h] - 1] = 4;
        s_vcr.holes[h] = 0;
        if (!held) {
            play(43);
            vcr_hold();
        }
    }
    if (held) {
        play(44);
        s_vcr.holes[h] = held;
        if (h == 2 && held != 2 && s_vcr.power == 1) {
            sound_stop(graphic(47));
        }
        s_vcr.jacks[held - 1] = h + 1;
    }
    if (h == 2 && s_vcr.holes[2] != 2 && s_vcr.power == 1) {
        s_vcr.stop = s_vcr.play = s_vcr.rewind = s_vcr.power = 0;
    }
}

static void vcr_button(int *state)
{
    play(39);
    if (*state == 0) {
        *state = 2;
    } else if (*state == 1) {
        *state = 3;
    }
}

/* sntrm.exe 0x41C110 Puzzle_VCR_mouseDown (the left button; the right
 * one leaves, see vcr_leave). */
static void vcr_mouse_down(int x, int y)
{
    int held, h, j;

    if (s_vcr.done == 1) {
        return;
    }
    held = vcr_held();
    for (h = 0; h < 3; h++) {
        if (in_rect(&vcr_rects[VCR_HOLE + h], x, y)) {
            vcr_hole(h, held);
            break;
        }
    }
    held = vcr_held();
    if (held) {
        /* Over the jacks' resting places: put it back. */
        if (x >= vcr_rects[7].left && x <= vcr_rects[9].right && y >= vcr_rects[7].top
            && y <= vcr_rects[9].bottom) {
            s_vcr.jacks[held - 1] = 0;
            play(50);
            vcr_release();
        }
        return;
    }
    vcr_release();
    /* The original takes the jack from its resting place even when it
     * is in a hole, which leaves that hole thinking it holds it. */
    for (j = 0; j < 3; j++) {
        if (in_rect(&vcr_rects[VCR_JACK + j], x, y)) {
            vcr_hold();
            s_vcr.jacks[j] = 4;
            break;
        }
    }
    if (in_rect(&vcr_rects[VCR_POWER], x, y)) {
        play(39);
        s_vcr.power = s_vcr.power || s_vcr.holes[2] != 1 ? 3 : 2;
    } else if (in_rect(&vcr_rects[VCR_REWIND], x, y)) {
        vcr_button(&s_vcr.rewind);
    } else if (in_rect(&vcr_rects[VCR_PLAY], x, y)) {
        vcr_button(&s_vcr.play);
    } else if (in_rect(&vcr_rects[VCR_STOP], x, y)) {
        vcr_button(&s_vcr.stop);
    }
}

static void vcr_button_up(int *state)
{
    if (*state == 3) {
        *state = 1;
    } else if (*state == 2) {
        *state = 0;
    }
}

/* sntrm.exe 0x41C670 Puzzle_VCR_mouse_up (the left button) */
static void vcr_mouse_up(void)
{
    if (s_vcr.done == 1) {
        return;
    }
    if (s_vcr.power == 2) {
        if (!sound_is_playing(graphic(47))) {
            sound_play(graphic(47), 1, g_sound_sfx_volume, 0);
        }
        s_vcr.power = s_vcr.stop = s_vcr.play = s_vcr.rewind = 1;
    } else if (s_vcr.power == 3) {
        s_vcr.power = s_vcr.stop = s_vcr.play = s_vcr.rewind = 0;
        sound_stop(graphic(47));
    }
    if (s_vcr.rewind == 3) {
        play(46);
        s_vcr.rewind = 1;
    } else if (s_vcr.rewind == 2) {
        s_vcr.rewind = 0;
    }
    if (s_vcr.play == 3) {
        s_vcr.play = 1;
        /* Red in the black hole, yellow in the red, black in the yellow. */
        if (s_vcr.holes[0] == 2 && s_vcr.holes[1] == 3 && s_vcr.holes[2] == 1) {
            cursor_hide();
            game_flag_set(220);
            s_vcr.done = 1;
        }
    } else if (s_vcr.play == 2) {
        s_vcr.play = 0;
    }
    vcr_button_up(&s_vcr.stop);
}

static void vcr_leave(void)
{
    sound_stop(graphic(47));
    back_to_scene();
}

/* sntrm.exe 0x41C7D0 Puzzle_VCR_updateCursor: it moves over what can be
 * clicked. */
static void vcr_cursor(int x, int y)
{
    struct cursor_info info;
    int over = 0, i;

    if (vcr_held()) {
        return;
    }
    for (i = 0; i < 10; i++) {
        if (in_rect(&vcr_rects[i], x, y)
            && (i < VCR_HOLE || i >= VCR_JACK || s_vcr.holes[i - VCR_HOLE])) {
            over = 1;
        }
    }
    cursor_get_info(&info);
    if (over && info.anim != CURSOR_ANIM_BOUNCE) {
        cursor_set(graphic(28), 0, 5, -1, CURSOR_ANIM_BOUNCE);
    } else if (!over && info.anim != CURSOR_ANIM_NONE) {
        cursor_set(graphic(28), 0, 5, -1, CURSOR_ANIM_NONE);
    }
}

/* A jack: at rest, in one of the holes, or held at (x, y) with its
 * hand (`hand`) and its plug. */
static void vcr_jack(int state, int rest, int rest_x, int rest_y, int first, int hand, int x, int y)
{
    static const int hole_x[3] = { 329, 402, 477 }, hole_y[3] = { 407, 413, 418 };

    if (state == 0) {
        queue(rest, 0, rest_x, rest_y, 3);
    } else if (state >= 1 && state <= 3) {
        /* The jack's graphic in hole n is first + 3 (n - 1). */
        queue(first + 3 * (state - 1), 0, hole_x[state - 1], hole_y[state - 1], 3);
    } else if (state == 4) {
        queue(hand, 0, x - 114, SAN_MAX(y, 356) - 14, 1);
        queue(30, 0, x - (y < 356 ? 0 : (y - 356) / 4), 450, 2);
    }
}

static void vcr_light(int state, int on, int on_x, int on_y, int down, int down_x, int down_y)
{
    if (state == 1) {
        queue(on, 0, on_x, on_y, 3);
    } else if (state > 1 && state <= 3) {
        queue(down, 0, down_x, down_y, 3);
    }
}

static void vcr_success(void);

/* sntrm.exe 0x41C980 Puzzle_VCR_updateScreen, up to the success */
static void vcr_frame(void)
{
    int x = s_x, y = SAN_MIN(s_y, 465);

    vcr_cursor(s_x, s_y);
    screen_queue_clear();
    vcr_jack(s_vcr.jacks[0], 1, 0, 411, 5, 27, x, y);
    vcr_jack(s_vcr.jacks[1], 2, 76, 428, 4, 25, x, y);
    vcr_jack(s_vcr.jacks[2], 3, 187, 439, 6, 26, x, y);
    vcr_light(s_vcr.power, 17, 512, 347, 21, 506, 343);
    vcr_light(s_vcr.rewind, 14, 248, 347, 18, 245, 344);
    vcr_light(s_vcr.play, 16, 401, 359, 20, 391, 355);
    vcr_light(s_vcr.stop, 15, 330, 354, 19, 326, 350);
    if (s_vcr.power == 1) {
        int count = graphic_frame_count(graphic(22));

        queue(22, s_vcr.tv_frame, 0, 37, 1);
        queue(23, s_vcr.tv_frame, 238, 22, 1);
        s_vcr.tv_frame = count > 0 ? (s_vcr.tv_frame + 1) % count : 0;
    }
    if (s_vcr.done) {
        vcr_success();
    }
}

/* The rest of Puzzle_VCR_updateScreen: the scene fades out, the movie
 * plays, and Movie_play hands back to Scene_handleEvent; the scene
 * comes back in grey between bars (world_matte_step from 85, as for
 * script opcode 0x49). */
static void vcr_success(void)
{
    cursor_show();
    if (!g_script_headless) {
        puzzle_draw();
        screen_present();
        screen_fade_to_colour(0, 25, 10);
    }
    sound_stop(graphic(47));
    back_to_scene();
    memcpy(g_world.matte_grey, g_screen.palette, sizeof(g_world.matte_grey));
    screen_grey_of(world_scene_palette(), g_world.matte_grey);
    g_world.movie = 2;
    g_world.matte_movie = 1;
    g_world.matte_sound = 1;
    g_world.matte_init = 1;
    g_world.matte_var2 = 0;
    g_world.matte_once = 1;
    g_world.matte = 85;
}

/* sntrm.exe 0x41D250 Puzzle_VCR_handleEvent: its WM_ASYLUM_INIT (the
 * buttons and keys are in puzzle_input). */
static void vcr_init(void)
{
    screen_load_palette(graphic(29));
    if (vcr_held()) {
        cursor_hide();
    } else {
        cursor_set(graphic(28), 0, 5, -1, CURSOR_ANIM_BOUNCE);
    }
}

static void vcr_draw(void)
{
    screen_draw_opaque(graphic(0), 0, g_screen.origin_x, 0, 0);
    screen_queue_draw();
}

/* Where the pad's focus can go: each part's centre. */
static void vcr_target(int i, int *x, int *y)
{
    *x = (vcr_rects[i].left + vcr_rects[i].right) / 2;
    *y = (vcr_rects[i].top + vcr_rects[i].bottom) / 2;
}

/* ------------------------------------------------------------------ */
/* The puzzles                                                         */

struct puzzle {
    const char *name;
    void (*init)(void);
    void (*frame)(void);
    void (*draw)(void);
    void (*down)(int x, int y);
    void (*up)(void);
    void (*leave)(void);
    void (*target)(int i, int *x, int *y);
    int targets;
};

/* g_puzzle_eventHandlers, in its order. */
static const struct puzzle s_puzzles[17] = {
    { "the VCR", vcr_init, vcr_frame, vcr_draw, vcr_mouse_down, vcr_mouse_up, vcr_leave,
      vcr_target, 10 },
    { "the pipes", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "tic tac toe", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the lock", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "(none)", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the wheel", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the salvation board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the youth board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the key hides to board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the writings", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "puzzle 11", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the morgue door", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the clock", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the time machine", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the fisherman", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the hive machine", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the hive control", 0, 0, 0, 0, 0, 0, 0, 0 }
};

static const struct puzzle *current(void)
{
    return s_current >= 0 ? &s_puzzles[s_current] : NULL;
}

void puzzle_start(int n)
{
    screen_clear(0);
    screen_queue_clear();
    if (n < 0 || n >= 17 || s_puzzles[n].init == NULL) {
        san_log("puzzle %d (%s): not written yet\n", n, n >= 0 && n < 17 ? s_puzzles[n].name : "?");
        return;
    }
    san_log("puzzle %d: %s\n", n, s_puzzles[n].name);
    s_current = n;
    s_focus = 0;
    s_puzzles[n].init();
}

int puzzle_current(void)
{
    return s_current;
}

/* sntrm.exe 0x41D380 Puzzle_VCR_update and the others' WM_ASYLUM_UPDATE:
 * the screen once every 55 ms. */
void puzzle_frame(void)
{
    const struct puzzle *p = current();

    if (p != NULL) {
        p->frame();
    }
}

void puzzle_draw(void)
{
    const struct puzzle *p = current();

    if (p == NULL) {
        return;
    }
    p->draw();
    if (s_pad && !cursor_hidden()) {
        cursor_draw(g_screen.origin_x + s_x, s_y);
    }
}

/* The part in direction (dx, dy) from the one in focus: the best lined
 * up, then the nearest. */
static int step_focus(const struct puzzle *p, int dx, int dy)
{
    int best = s_focus, best_d = 0x7FFFFFFF, i, fx, fy;

    p->target(s_focus, &fx, &fy);
    for (i = 0; i < p->targets; i++) {
        int x, y, ax, ay, d;

        if (i == s_focus) {
            continue;
        }
        p->target(i, &x, &y);
        ax = (x - fx) * dx + (y - fy) * dy;     /* along */
        ay = abs((x - fx) * dy) + abs((y - fy) * dx);     /* across */
        if (ax <= 0) {
            continue;
        }
        d = ay * 256 / ax + ax / 2;
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

void puzzle_input(int pointer_x, int pointer_y)
{
    const struct puzzle *p = current();

    if (p == NULL) {
        return;
    }
    if (input_pressed(INPUT_CANCEL) || input_pressed(INPUT_POINTER_SECONDARY)) {
        /* The right button, or a key (Puzzle_*_handleEvent). */
        p->leave();
        return;
    }
    if (pointer_x >= 0) {
        s_pad = 0;
        s_x = pointer_x;
        s_y = pointer_y;
        if (input_pressed(INPUT_POINTER_PRIMARY)) {
            p->down(s_x, s_y);
        }
        if (input_released(INPUT_POINTER_PRIMARY)) {
            p->up();
        }
        return;
    }
    s_pad = 1;
    if (input_pressed(INPUT_LEFT)) s_focus = step_focus(p, -1, 0);
    if (input_pressed(INPUT_RIGHT)) s_focus = step_focus(p, 1, 0);
    if (input_pressed(INPUT_UP)) s_focus = step_focus(p, 0, -1);
    if (input_pressed(INPUT_DOWN)) s_focus = step_focus(p, 0, 1);
    p->target(s_focus, &s_x, &s_y);
    if (input_pressed(INPUT_LEFT) || input_pressed(INPUT_RIGHT) || input_pressed(INPUT_UP)
        || input_pressed(INPUT_DOWN)) {
        san_log("puzzle focus %d\n", s_focus);
    }
    if (input_pressed(INPUT_CONFIRM)) {
        p->down(s_x, s_y);
    }
    if (input_released(INPUT_CONFIRM)) {
        p->up();
    }
}

/* sntrm.exe 0x4158F0 Game_reset: every puzzle's reset, from the table at
 * 0x4463EC (chapter 2's state among them). */
void puzzle_reset(void)
{
    chapter2_reset();
    memset(&s_vcr, 0, sizeof(s_vcr));
    s_current = -1;
}
