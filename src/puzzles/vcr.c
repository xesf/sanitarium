/*
 * vcr.c - puzzle 0, the VCR (chapter 1).
 */

#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "world.h"

enum { FLAG_VCR_SOLVED = 220 };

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

/* A jack in the hand hides the cursor, and the clicks still come
 * (Game_setGlobalFlag1). */
static void vcr_hold(void)
{
    cursor_hide();
    game_global_flag1_set(1);
}

static void vcr_release(void)
{
    cursor_show();
    game_global_flag1_set(0);
}

/* A click on hole `h` (0 .. 2) holding jack `held` (0 none): the jack in
 * it comes out into the hand, the one held goes in. */
static void vcr_hole(int h, int held)
{
    if (s_vcr.holes[h]) {
        if (h == 2) {
            /* Twice in the original when the yellow jack was in it. */
            sound_stop(puzzle_graphic(47));
        }
        s_vcr.jacks[s_vcr.holes[h] - 1] = 4;
        s_vcr.holes[h] = 0;
        if (!held) {
            puzzle_play(43);
            vcr_hold();
        }
    }
    if (held) {
        puzzle_play(44);
        s_vcr.holes[h] = held;
        if (h == 2 && held != 2 && s_vcr.power == 1) {
            sound_stop(puzzle_graphic(47));
        }
        s_vcr.jacks[held - 1] = h + 1;
    }
    if (h == 2 && s_vcr.holes[2] != 2 && s_vcr.power == 1) {
        s_vcr.stop = s_vcr.play = s_vcr.rewind = s_vcr.power = 0;
    }
}

static void vcr_button(int *state)
{
    puzzle_play(39);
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
        if (puzzle_in_rect(&vcr_rects[VCR_HOLE + h], x, y)) {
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
            puzzle_play(50);
            vcr_release();
        }
        return;
    }
    vcr_release();
    /* The original takes the jack from its resting place even when it
     * is in a hole, which leaves that hole thinking it holds it. */
    for (j = 0; j < 3; j++) {
        if (puzzle_in_rect(&vcr_rects[VCR_JACK + j], x, y)) {
            vcr_hold();
            s_vcr.jacks[j] = 4;
            break;
        }
    }
    if (puzzle_in_rect(&vcr_rects[VCR_POWER], x, y)) {
        puzzle_play(39);
        s_vcr.power = s_vcr.power || s_vcr.holes[2] != 1 ? 3 : 2;
    } else if (puzzle_in_rect(&vcr_rects[VCR_REWIND], x, y)) {
        vcr_button(&s_vcr.rewind);
    } else if (puzzle_in_rect(&vcr_rects[VCR_PLAY], x, y)) {
        vcr_button(&s_vcr.play);
    } else if (puzzle_in_rect(&vcr_rects[VCR_STOP], x, y)) {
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
        if (!sound_is_playing(puzzle_graphic(47))) {
            sound_play(puzzle_graphic(47), 1, g_sound_sfx_volume, 0);
        }
        s_vcr.power = s_vcr.stop = s_vcr.play = s_vcr.rewind = 1;
    } else if (s_vcr.power == 3) {
        s_vcr.power = s_vcr.stop = s_vcr.play = s_vcr.rewind = 0;
        sound_stop(puzzle_graphic(47));
    }
    if (s_vcr.rewind == 3) {
        puzzle_play(46);
        s_vcr.rewind = 1;
    } else if (s_vcr.rewind == 2) {
        s_vcr.rewind = 0;
    }
    if (s_vcr.play == 3) {
        s_vcr.play = 1;
        /* Red in the black hole, yellow in the red, black in the yellow. */
        if (s_vcr.holes[0] == 2 && s_vcr.holes[1] == 3 && s_vcr.holes[2] == 1) {
            cursor_hide();
            game_flag_set(FLAG_VCR_SOLVED);
            s_vcr.done = 1;
        }
    } else if (s_vcr.play == 2) {
        s_vcr.play = 0;
    }
    vcr_button_up(&s_vcr.stop);
}

static void vcr_leave(void)
{
    sound_stop(puzzle_graphic(47));
    puzzle_exit();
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
        if (puzzle_in_rect(&vcr_rects[i], x, y)
            && (i < VCR_HOLE || i >= VCR_JACK || s_vcr.holes[i - VCR_HOLE])) {
            over = 1;
        }
    }
    cursor_get_info(&info);
    if (over && info.anim != CURSOR_ANIM_BOUNCE) {
        cursor_set(puzzle_graphic(28), 0, 5, -1, CURSOR_ANIM_BOUNCE);
    } else if (!over && info.anim != CURSOR_ANIM_NONE) {
        cursor_set(puzzle_graphic(28), 0, 5, -1, CURSOR_ANIM_NONE);
    }
}

/* A jack: at rest, in one of the holes, or held at (x, y) with its
 * hand (`hand`) and its plug. */
static void vcr_jack(int state, int rest, int rest_x, int rest_y, int first, int hand, int x, int y)
{
    static const int hole_x[3] = { 329, 402, 477 }, hole_y[3] = { 407, 413, 418 };

    if (state == 0) {
        puzzle_queue(rest, 0, rest_x, rest_y, 3);
    } else if (state >= 1 && state <= 3) {
        /* The jack's graphic in hole n is first + 3 (n - 1). */
        puzzle_queue(first + 3 * (state - 1), 0, hole_x[state - 1], hole_y[state - 1], 3);
    } else if (state == 4) {
        puzzle_queue(hand, 0, x - 114, SAN_MAX(y, 356) - 14, 1);
        puzzle_queue(30, 0, x - (y < 356 ? 0 : (y - 356) / 4), 450, 2);
    }
}

static void vcr_light(int state, int on, int on_x, int on_y, int down, int down_x, int down_y)
{
    if (state == 1) {
        puzzle_queue(on, 0, on_x, on_y, 3);
    } else if (state > 1 && state <= 3) {
        puzzle_queue(down, 0, down_x, down_y, 3);
    }
}

static void vcr_success(void);

/* sntrm.exe 0x41C980 Puzzle_VCR_updateScreen, up to the success */
static void vcr_frame(void)
{
    int x = g_puzzle_x, y = SAN_MIN(g_puzzle_y, 465);

    vcr_cursor(g_puzzle_x, g_puzzle_y);
    screen_queue_clear();
    vcr_jack(s_vcr.jacks[0], 1, 0, 411, 5, 27, x, y);
    vcr_jack(s_vcr.jacks[1], 2, 76, 428, 4, 25, x, y);
    vcr_jack(s_vcr.jacks[2], 3, 187, 439, 6, 26, x, y);
    vcr_light(s_vcr.power, 17, 512, 347, 21, 506, 343);
    vcr_light(s_vcr.rewind, 14, 248, 347, 18, 245, 344);
    vcr_light(s_vcr.play, 16, 401, 359, 20, 391, 355);
    vcr_light(s_vcr.stop, 15, 330, 354, 19, 326, 350);
    if (s_vcr.power == 1) {
        int count = graphic_frame_count(puzzle_graphic(22));

        puzzle_queue(22, s_vcr.tv_frame, 0, 37, 1);
        puzzle_queue(23, s_vcr.tv_frame, 238, 22, 1);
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
    sound_stop(puzzle_graphic(47));
    puzzle_exit();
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
    screen_load_palette(puzzle_graphic(29));
    if (vcr_held()) {
        vcr_hold();
    } else {
        cursor_set(puzzle_graphic(28), 0, 5, -1, CURSOR_ANIM_BOUNCE);
    }
}

static void vcr_draw(void)
{
    screen_draw_opaque(puzzle_graphic(0), 0, g_screen.origin_x, 0, 0);
    screen_queue_draw();
}

/* Where the pad's focus can go: each part's centre. */
static void vcr_target(int i, int *x, int *y)
{
    *x = (vcr_rects[i].left + vcr_rects[i].right) / 2;
    *y = (vcr_rects[i].top + vcr_rects[i].bottom) / 2;
}

const struct puzzle g_puzzle_vcr = {
    "the VCR", vcr_init, vcr_frame, vcr_draw, vcr_mouse_down, vcr_mouse_up, vcr_leave,
    vcr_target, 10
};

void puzzle_vcr_reset(void)
{
    memset(&s_vcr, 0, sizeof(s_vcr));
}

/* Its part of the save files' puzzle block (0x45A820 .. 0x45A84C): the
 * buttons, the holes, the jacks, the TV's frame (0x45A848) and done. */
void puzzle_vcr_save(u8 *b)
{
    int i;

    wr_s32(b + PUZZLE_AT(0x45A820), s_vcr.power);
    wr_s32(b + PUZZLE_AT(0x45A824), s_vcr.rewind);
    wr_s32(b + PUZZLE_AT(0x45A828), s_vcr.play);
    wr_s32(b + PUZZLE_AT(0x45A82C), s_vcr.stop);
    for (i = 0; i < 3; i++) {
        wr_s32(b + PUZZLE_AT(0x45A830) + 4 * i, s_vcr.holes[i]);
        wr_s32(b + PUZZLE_AT(0x45A83C) + 4 * i, s_vcr.jacks[i]);
    }
    wr_s32(b + PUZZLE_AT(0x45A848), s_vcr.tv_frame);
    wr_s32(b + PUZZLE_AT(0x45A84C), s_vcr.done);
}

void puzzle_vcr_load(const u8 *b)
{
    int i;

    s_vcr.power = rd_s32(b + PUZZLE_AT(0x45A820));
    s_vcr.rewind = rd_s32(b + PUZZLE_AT(0x45A824));
    s_vcr.play = rd_s32(b + PUZZLE_AT(0x45A828));
    s_vcr.stop = rd_s32(b + PUZZLE_AT(0x45A82C));
    for (i = 0; i < 3; i++) {
        s_vcr.holes[i] = rd_s32(b + PUZZLE_AT(0x45A830) + 4 * i);
        s_vcr.jacks[i] = rd_s32(b + PUZZLE_AT(0x45A83C) + 4 * i);
    }
    s_vcr.tv_frame = rd_s32(b + PUZZLE_AT(0x45A848));
    s_vcr.done = rd_s32(b + PUZZLE_AT(0x45A84C));
}
