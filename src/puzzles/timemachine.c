/*
 * timemachine.c - puzzle 13, the time machine (Puzzle_TimeMachine_* in
 * the IDB; area 1781, "Aztec Calender", in chapter 7, scripts 62 and
 * 98).
 *
 * Five dials, each with a button above (back a notch) and one below
 * (on a notch); a notch is four frames. A carriage runs along the dials
 * to the one whose button was pressed, then turns it. Dial 0 at frame
 * 28 and the others at 0 set flag 925, and a little later it is back to
 * the scene.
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

#define SOLVED_FLAG 925
#define DIALS 5
#define BUTTONS (2 * DIALS)
#define NOTCH 4                 /* frames */
#define TURN_WAIT 5             /* frames between two frames of a dial */
#define CARRIAGE_STEPS 5        /* frames from one dial to the next */
#define SOLVED_DIAL_0 28
#define SOLVED_WAIT 30          /* frames before it leaves */

/* The scene's graphics (WS_RESOURCES) and sounds (soundResourceIds). */
enum {
    G_BACKGROUND = 34,
    G_DIAL = 35,                /* 35 .. 39, one a dial */
    G_CARRIAGE = 40,
    G_PALETTE = 41,
    G_LIGHT = 43,               /* lit until it is solved */
    G_BUTTON = 44,              /* 44 .. 53, one a button: up */
    G_CURSOR = 62,
    S_TURN = 14,
    S_BUTTON = 15,
    S_CARRIAGE = 16,
    S_ARRIVES = 17,
    S_SOLVED = 18
};

/* g_puzzleTimeMachine_rects (0x45A1A0), set by Puzzle_Morgue_reset
 * (0x42E0B0): each dial's button above (back), then below (on). */
static const struct rect buttons[BUTTONS] = {
    { 0, 241, 20, 276 },   { 0, 285, 20, 320 },
    { 117, 245, 137, 280 }, { 117, 284, 137, 319 },
    { 236, 246, 256, 281 }, { 236, 290, 256, 325 },
    { 356, 245, 376, 280 }, { 356, 287, 376, 322 },
    { 476, 248, 496, 283 }, { 475, 290, 495, 325 }
};

/* g_puzzleTimeMachine_point0 .. 4 (0x45AA60): the carriage at each dial. */
static const int stops[DIALS][2] = {
    { -65, -30 }, { -20, -68 }, { 25, -106 }, { 70, -144 }, { 115, -182 }
};

/* Where each dial is drawn (Puzzle_TimeMachine_update, 0x42D5D0). */
static const int dial_at[DIALS][2] = {
    { 23, 215 }, { 70, 217 }, { 189, 217 }, { 309, 218 }, { 429, 212 }
};

/* Puzzle_Morgue_reset's dial frames. */
static const int dial_start[DIALS] = { 0, 4, 20, 16, 20 };

static struct {
    int dial[DIALS];            /* g_puzzleTimeMachine_frameIndex_0 .. 4 */
    int turn[DIALS];            /* frameIncrement_0 .. 4: -1, 0, 1 */
    signed char pressed[DIALS]; /* g_puzzleTimeMachine_state (0x45AA58) */
    int carriage_frame;         /* frameIndex_5 */
    int x, y;                   /* g_puzzleTimeMachine_point (0x45AA88) */
    int at;                     /* currentFrameIndex (0x45AAA4) */
    int step;                   /* data_45AAA8: -4 .. 4 between two */
    int target;                 /* data_45AAAC */
    int wait;                   /* counter2 */
    int starting;               /* data_4572BC: the carriage's sound due */
    int pressing;               /* data_4572CC */
    int released;               /* leftButtonClicked */
    int solved_frames;          /* g_puzzleTimeMachine_counter */
    int count[DIALS], count_carriage;
} s;

static int in(const struct rect *r, int x, int y)
{
    /* sntrm.exe 0x42DDE0 Puzzle_TimeMachine_pointInRect: edges in. */
    return y >= r->top && y <= r->bottom && x >= r->left && x <= r->right;
}

static int button_at(int x, int y)
{
    int i;

    for (i = 0; i < BUTTONS; i++) {
        if (in(&buttons[i], x, y)) {
            return i;
        }
    }
    return -1;
}

static void play(int sound)
{
    sound_play(puzzle_sound(sound), 0, g_sound_sfx_volume, 0);
}

/* sntrm.exe 0x42E340 Puzzle_TimeMachine_updateHelper: the carriage a
 * fifth of the way towards dial `index`. */
static void move_carriage(int index)
{
    int next;

    if (s.turn[index] == 0 || s.at == index) {
        return;
    }
    if (s.at < index) {
        if (++s.step != CARRIAGE_STEPS) {
            s.x = stops[s.at][0] + s.step * (stops[s.at + 1][0] - stops[s.at][0]) / CARRIAGE_STEPS;
            s.y = stops[s.at][1] + s.step * (stops[s.at + 1][1] - stops[s.at][1]) / CARRIAGE_STEPS;
            return;
        }
        next = s.at + 1;
    } else {
        if (--s.step != -CARRIAGE_STEPS) {
            s.x = stops[s.at][0] - s.step * (stops[s.at - 1][0] - stops[s.at][0]) / CARRIAGE_STEPS;
            s.y = stops[s.at][1] - s.step * (stops[s.at - 1][1] - stops[s.at][1]) / CARRIAGE_STEPS;
            return;
        }
        next = s.at - 1;
    }
    s.step = 0;
    s.at = next;
    s.x = stops[next][0];
    s.y = stops[next][1];
    if (next == s.target) {
        play(S_ARRIVES);
    }
}

static void update_cursor(void)
{
    struct cursor_info c;
    int hot = button_at(g_puzzle_x, g_puzzle_y) >= 0;

    cursor_get_info(&c);
    if (hot && c.anim != CURSOR_ANIM_BOUNCE) {
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_BOUNCE);
    } else if (!hot && c.anim != CURSOR_ANIM_NONE) {
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_NONE);
    }
}

static int solved(void)
{
    int k;

    for (k = 1; k < DIALS; k++) {
        if (s.dial[k] != 0) {
            return 0;
        }
    }
    return s.dial[0] == SOLVED_DIAL_0;
}

/* sntrm.exe 0x42D5D0 Puzzle_TimeMachine_update (its drawing is
 * timemachine_draw). */
static void timemachine_frame(void)
{
    int k;

    update_cursor();
    if (!solved()) {
        s.released = 1;
    } else {
        sound_stop(puzzle_sound(S_ARRIVES));
        sound_stop(puzzle_sound(S_CARRIAGE));
        if (!game_flag_get(SOLVED_FLAG)) {
            play(S_SOLVED);
        }
        game_flag_set(SOLVED_FLAG);
        s.solved_frames++;
    }
    if (s.solved_frames > SOLVED_WAIT && game_flag_get(SOLVED_FLAG)) {
        static const u8 black[768];

        cursor_hide();
        game_global_flag1_set(1);
        screen_set_palette(black);
        puzzle_exit();
        return;
    }

    if (s.turn[s.at] != 0) {
        /* The carriage at a dial to turn: it turns with it. */
        s.starting = 0;
        s.pressing = 0;
        s.carriage_frame += s.turn[s.at];
        if (s.wait > TURN_WAIT - 1) {
            s.wait = 0;
            if (!sound_is_playing(puzzle_sound(S_TURN))) {
                play(S_TURN);
            }
            s.dial[s.at] += s.turn[s.at];
        } else {
            s.wait++;
        }
    } else {
        if (s.starting == 1) {
            s.starting = 0;
            play(S_CARRIAGE);
        }
        for (k = 0; k < DIALS; k++) {
            if (s.pressed[k] != 0) {
                s.target = k;
                move_carriage(k);
                break;
            }
        }
    }

    /* A dial stops at its next notch once the carriage is there. */
    if (s.wait == 0 && s.pressing == 0 && s.released && s.step == 0 && s.at == s.target) {
        for (k = 0; k < DIALS; k++) {
            if ((signed char)s.dial[k] % NOTCH == 0) {
                s.turn[k] = 0;
            }
        }
        memset(s.pressed, 0, sizeof(s.pressed));
    }

    if (s.carriage_frame >= s.count_carriage) {
        s.carriage_frame = 0;
    }
    if (s.carriage_frame < 0) {
        s.carriage_frame += s.count_carriage;
    }
    for (k = 0; k < DIALS; k++) {
        if (s.dial[k] >= s.count[k]) {
            s.dial[k] = 0;
        }
        if (s.dial[k] < 0) {
            s.dial[k] = s.count[k] - 1;
        }
    }
}

static void timemachine_draw(void)
{
    int k;

    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), 0, g_screen.origin_x, 0, 0);
    for (k = 0; k < DIALS; k++) {
        puzzle_draw_graphic(G_DIAL + k, s.dial[k], dial_at[k][0], dial_at[k][1]);
    }
    if (!solved()) {
        puzzle_draw_graphic(G_LIGHT, 0, 599, 220);
    }
    puzzle_draw_graphic(G_CARRIAGE, s.carriage_frame, s.x, s.y);
    /* A button is drawn up unless pressed. */
    for (k = 0; k < BUTTONS; k++) {
        if (s.pressed[k / 2] != (k % 2 ? 1 : -1)) {
            puzzle_draw_graphic(G_BUTTON + k, 0, buttons[k].left, buttons[k].top);
        }
    }
}

/* sntrm.exe 0x42DF30 Puzzle_TimeMachine_handleEvent's WM_ASYLUM_INIT. It
 * ends with a click where the pointer stands, left out here as in the
 * other puzzles. */
static void timemachine_init(void)
{
    int k;

    s.solved_frames = 0;
    cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_BOUNCE);
    for (k = 0; k < DIALS; k++) {
        s.count[k] = graphic_frame_count(puzzle_graphic(G_DIAL + k));
    }
    s.count_carriage = graphic_frame_count(puzzle_graphic(G_CARRIAGE));
    screen_load_palette(puzzle_graphic(G_PALETTE));
}

/* sntrm.exe 0x42DE20 Puzzle_TimeMachine_mouseLeftDown */
static void timemachine_down(int x, int y)
{
    int i;

    if (game_flag_get(SOLVED_FLAG)) {
        return;
    }
    s.released = 0;
    i = button_at(x, y);
    if (i < 0) {
        return;
    }
    play(S_BUTTON);
    s.starting = 1;
    s.pressing = 1;
    s.turn[i / 2] = i % 2 ? 1 : -1;
    s.pressed[i / 2] = (signed char)s.turn[i / 2];
}

/* sntrm.exe 0x42DF20 Puzzle_TimeMachine_mouseLeftUp */
static void timemachine_up(void)
{
    s.released = 1;
}

/* WM_RBUTTONDOWN (a key goes back without the black). */
static void timemachine_leave(void)
{
    static const u8 black[768];

    cursor_hide();
    game_global_flag1_set(1);
    screen_set_palette(black);
    puzzle_exit();
}

/* The pad: the buttons. */
static void timemachine_target(int i, int *x, int *y)
{
    *x = (buttons[i].left + buttons[i].right) / 2;
    *y = (buttons[i].top + buttons[i].bottom) / 2;
}

/* Its part of Puzzle_Morgue_reset (0x42E0B0). */
void puzzle_timemachine_reset(void)
{
    memset(&s, 0, sizeof(s));
    memcpy(s.dial, dial_start, sizeof(s.dial));
    s.x = stops[0][0];
    s.y = stops[0][1];
}

const struct puzzle g_puzzle_timemachine = {
    "the time machine", timemachine_init, timemachine_frame, timemachine_draw, timemachine_down,
    timemachine_up, timemachine_leave, timemachine_target, BUTTONS
};

/* The machine in the save files' puzzle block: the dials (frameIndex_0
 * .. 4, 0x45AA40 .. 0x45AA50, from Puzzle_Morgue_reset's stores), the
 * pressed bytes (0x45AA58), the carriage's point (0x45AA88), the
 * increments (0x45AA90), the dial it is at and its step and target
 * (0x45AAA4 .. 0x45AAAC). The points 0x45AA60 .. 0x45AA84 are constants. */
void puzzle_timemachine_save(u8 *b)
{
    int i;

    for (i = 0; i < DIALS; i++) {
        wr_s32(b + PUZZLE_AT(0x45AA40) + 4 * i, s.dial[i]);
        wr_s32(b + PUZZLE_AT(0x45AA90) + 4 * i, s.turn[i]);
        b[PUZZLE_AT(0x45AA58) + i] = (u8)s.pressed[i];
        wr_s32(b + PUZZLE_AT(0x45AA60) + 8 * i, stops[i][0]);
        wr_s32(b + PUZZLE_AT(0x45AA64) + 8 * i, stops[i][1]);
    }
    wr_s32(b + PUZZLE_AT(0x45AA88), s.x);
    wr_s32(b + PUZZLE_AT(0x45AA8C), s.y);
    wr_s32(b + PUZZLE_AT(0x45AAA4), s.at);
    wr_s32(b + PUZZLE_AT(0x45AAA8), s.step);
    wr_s32(b + PUZZLE_AT(0x45AAAC), s.target);
}

void puzzle_timemachine_load(const u8 *b)
{
    int i;

    for (i = 0; i < DIALS; i++) {
        s.dial[i] = rd_s32(b + PUZZLE_AT(0x45AA40) + 4 * i);
        s.turn[i] = rd_s32(b + PUZZLE_AT(0x45AA90) + 4 * i);
        s.pressed[i] = (signed char)b[PUZZLE_AT(0x45AA58) + i];
    }
    s.x = rd_s32(b + PUZZLE_AT(0x45AA88));
    s.y = rd_s32(b + PUZZLE_AT(0x45AA8C));
    s.at = rd_s32(b + PUZZLE_AT(0x45AAA4));
    s.step = rd_s32(b + PUZZLE_AT(0x45AAA8));
    s.target = rd_s32(b + PUZZLE_AT(0x45AAAC));
}
