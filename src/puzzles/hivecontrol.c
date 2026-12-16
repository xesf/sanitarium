/*
 * hivecontrol.c - puzzle 16, the hive control (chapter 6).
 *
 * Two displays show a number each: the three levers (bits 1, 2 and 4,
 * the same for both) plus 8 times the display's own counter (0 to 2,
 * stepped by its button). A dial has six positions. A display's lamp
 * button lights that display's lamp for this dial position when the
 * display shows the number the position wants (pairs[] below). Twelve
 * lamps: flag 640, and back to the scene. A big button puts the levers,
 * counters and dial back.
 */

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

#define LAMPS 12
#define DIAL_POSITIONS 6
#define DIAL_START 3
#define SOLVED_FLAG 640

/* The scene's graphics (WS_RESOURCES) the control uses. */
enum {
    G_BACKGROUND = 28,
    G_PALETTE = 29,
    G_CURSOR = 30,
    G_LIGHTS = 31,          /* looping, a frame each 3 */
    G_HUM = 32,             /* looping, a frame each 2, not while resetting */
    G_RESETTING = 33,
    G_LEVER = 34,           /* 34 to 36 */
    G_DIAL = 37,
    G_RESET = 38,
    G_COUNTER = 39,         /* 39 and 40 */
    G_LAMP_BUTTON = 41,     /* 41 (display 1) and 42 (display 0) */
    G_GATE = 43,            /* 43 to 48: each lever's two gates */
    G_DIAL_BUTTON = 49,     /* 49 to 54 */
    G_DISPLAY = 55,         /* 55 and 56 */
    G_GAUGE2 = 57,
    G_LAMP = 58,            /* 58 to 63 display 0's, 64 to 69 display 1's */
    G_TRANS_TABLE = 70,
    G_GAUGE1 = 71,
    G_IDLE = 72,
    G_HIVE_SOUND = 73,
    G_AMBIENT_SOUND = 74,
    G_COUNTER_SOUND = 75,
    G_DIAL_SOUND = 76,
    G_BUTTON_SOUND = 77,
    G_RESET_SOUND = 78,
    G_RESETTING_SOUND = 79,
    G_COUNTER_PRESS_SOUND = 80,
    G_LEVER_SOUND = 81,
    G_LAMP_SOUND = 82,
    G_SOLVED_SOUND = 83
};

/* The records at 0x446C08 (handleMessage17_stru_446C08), by what they
 * place. */
enum {
    R_BACKGROUND = 0,
    R_LIGHTS = 3,
    R_HUM = 4,
    R_RESETTING = 5,
    R_LEVER = 6,            /* 6 to 8 */
    R_DIAL = 9,
    R_RESET = 10,
    R_COUNTER = 11,         /* 11 and 12 */
    R_LAMP_BUTTON = 13,     /* 13 and 14 */
    R_GATE = 15,            /* 15 to 20 */
    R_DIAL_BUTTON = 21,     /* 21 to 26 */
    R_DISPLAY = 27,         /* 27 and 28 */
    R_GAUGE2 = 29,
    R_LAMP = 30,            /* 30 to 35, 36 to 41 */
    R_GAUGE1 = 42,
    R_IDLE = 43,
    RECORDS = 44
};

/* sntrm.exe 0x446C08: frame, x, y (the frames start at 0). */
static const int places[RECORDS][2] = {
    { 0, 0 }, { -1, -1 }, { -1, -1 }, { 486, 292 }, { 257, 88 }, { 210, 79 }, { 338, 141 },
    { 375, 151 }, { 403, 162 }, { 9, 40 }, { 219, 86 }, { 163, 310 }, { 204, 262 },
    { 362, 338 }, { 320, 375 }, { 326, 162 }, { 379, 86 }, { 275, 186 }, { 420, 59 },
    { 386, 194 }, { 433, 111 }, { 102, 201 }, { 100, 171 }, { 108, 141 }, { 125, 112 },
    { 140, 85 }, { 161, 54 }, { 304, 215 }, { 411, 66 }, { 157, 148 }, { 103, 57 },
    { 103, 57 }, { 103, 57 }, { 103, 57 }, { 103, 57 }, { 103, 57 }, { 132, 69 },
    { 132, 69 }, { 132, 69 }, { 132, 69 }, { 132, 69 }, { 132, 69 }, { 458, 279 },
    { 232, 80 }
};

/* What a click can hit, in Puzzle_HiveControl_mouseleft's order. */
enum {
    HIT_DIAL = 0,           /* 0 to 5: the dial's positions */
    HIT_COUNTER = 6,        /* 6 and 7 */
    HIT_LEVER = 8,          /* 8 to 10 */
    HIT_RESET = 11,
    HIT_LAMP_0 = 12,        /* display 0's lamp button */
    HIT_LAMP_1 = 13,
    HITS = 14
};

/* sntrm.exe 0x442ED8 handleMessage17_dword_442EDC - 4: each hit's
 * graphic and record. */
static const int hits[HITS][2] = {
    { 49, 21 }, { 50, 22 }, { 51, 23 }, { 52, 24 }, { 53, 25 }, { 54, 26 }, { 39, 11 },
    { 40, 12 }, { 34, 6 }, { 35, 7 }, { 36, 8 }, { 38, 10 }, { 42, 14 }, { 41, 13 }
};

/* sntrm.exe 0x442F48 (handleMessage17_dword_442F4C - 4): lamp i lights
 * when display i / 6 shows [i][0] with the dial at [i][1]. */
static const int pairs[LAMPS][2] = {
    { 5, 0 }, { 12, 1 }, { 22, 2 }, { 13, 3 }, { 20, 4 }, { 6, 5 },
    { 21, 0 }, { 4, 1 }, { 14, 2 }, { 13, 3 }, { 20, 4 }, { 6, 5 }
};

/* sntrm.exe 0x442FA8 handleMessage17_frameNumArray01: the dial's frame
 * at each position. */
static const int dial_frames[DIAL_POSITIONS] = { 14, 12, 8, 5, 2, 0 };

static struct {
    int frame[RECORDS];     /* the records' frames */
    int lever[3];           /* 0x446BD8: up (1) or down; both displays' */
    int count[2];           /* 0x446BE4, 0x446BFC */
    int display[2];         /* the frames of records 27 and 28 */
    int lamp[LAMPS];        /* handleMessage17_dword_45AADC */
    int dial;               /* handleMessage17_dword_446E28 */
    int dial_to;            /* handleMessage17_dword_446E24, or -1 */
    int counting;           /* handleMessage17_frameNum01, or -1 */
    int lamp_press;         /* handleMessage17_dword_446E1C, or -1 */
    int lever_press;        /* handleMessage17_dword_446E20, or -1 */
    int moving;             /* handleMessage17_dword_457268: +-(lever + 1) */
    int reset_press;        /* handleMessage17_dword_45725C */
    int resetting;          /* handleMessage1617_dword_457258 */
    int gauge1, gauge2;     /* g_puzzleHiveControl_data_457260, _457264 */
    int solved;             /* g_puzzleHiveControl_counter */
    int volume;             /* g_puzzleHiveControl_soundVolume */
    int rect;               /* g_puzzleHiveControl_rectIndex */
} s = { { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, DIAL_START, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, -2 };

static struct {
    int n, frame, record, trans;
} s_draws[48];
static int s_draw_count;

static void draw(int n, int frame, int record, int trans)
{
    if (s_draw_count < (int)(sizeof(s_draws) / sizeof(s_draws[0]))) {
        s_draws[s_draw_count].n = n;
        s_draws[s_draw_count].frame = frame;
        s_draws[s_draw_count].record = record;
        s_draws[s_draw_count].trans = trans;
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

/* sntrm.exe 0x429980 Puzzle_HiveControl_updateScreenHelper1: each
 * display finds its number in the table at 0x442A58 (the levers, the
 * counter and the display, 0 or 1, against the number). The table is
 * the levers as bits 1, 2, 4 plus 8 times the counter (all 48 rows
 * checked), so it is computed here. */
static void update_displays(void)
{
    int d;

    for (d = 0; d < 2; d++) {
        s.display[d] = s.lever[0] + 2 * s.lever[1] + 4 * s.lever[2] + 8 * s.count[d];
    }
}

/* sntrm.exe 0x42A5D0 Puzzle_HiveControl_updateScreenHelper2: display
 * d's lamp for the dial's position, if the display shows its number. */
static void try_lamp(int d)
{
    int i;

    for (i = 6 * d; i < 6 * d + 6; i++) {
        if (s.display[d] == pairs[i][0] && s.dial == pairs[i][1]) {
            if (!s.lamp[i]) {
                s.lamp[i] = 1;
                s.gauge1++;
                s.gauge2++;
            }
            return;
        }
    }
}

/* sntrm.exe 0x42A650 Puzzle_HiveControl_updateScreenHelper3: the big
 * button's work done, all back. */
static void reset_controls(void)
{
    int i;

    s.frame[R_DIAL] = dial_frames[DIAL_START];
    s.dial = DIAL_START;
    for (i = 0; i < 3; i++) {
        s.lever[i] = 0;
    }
    s.count[0] = s.count[1] = 0;
    s.frame[R_BACKGROUND] = 0;
    for (i = R_GATE; i < R_GATE + 6; i++) {
        s.frame[i] = 0;
    }
    update_displays();
}

/* sntrm.exe 0x429CB0 Puzzle_HiveControl_findRect: what is under (x, y),
 * by its pixels. */
static int find_hit(int x, int y)
{
    int i;

    for (i = 0; i < HITS; i++) {
        int r = hits[i][1];

        if (world_hit_pixel(puzzle_graphic(hits[i][0]), s.frame[r], x - places[r][0],
                            y - places[r][1], 0)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x429C40 Puzzle_HiveControl_updateCursor */
static void update_cursor(void)
{
    int r = find_hit(g_puzzle_x, g_puzzle_y);
    resource_id id = puzzle_graphic(G_CURSOR);

    if (r != s.rect) {
        s.rect = r;
        cursor_set(id, 0, graphic_frame_count(id), -1, r == -1 ? CURSOR_ANIM_NONE : CURSOR_ANIM_BOUNCE);
    }
}

/* One lever's two gates opening (+) or closing (-). */
static void move_gates(int v)
{
    int a = R_GATE + 2 * v, done = 0, k;

    for (k = 0; k < 2; k++) {
        int r = a + k, n = G_GATE + 2 * v + k;

        if (s.moving > 0) {
            if (s.frame[r] + 1 >= frames(n)) {
                s.lever[v] = 1;
                done++;
            } else {
                s.frame[r]++;
            }
        } else if (s.frame[r] - 1 < 0) {
            s.lever[v] = 0;
            done++;
        } else {
            s.frame[r]--;
        }
    }
    if (done == 2) {
        s.moving = 0;
        update_displays();
        cursor_show();
    }
}

/* sntrm.exe 0x429DF0 Puzzle_HiveControl_updateScreen */
static void update_screen(void)
{
    int v;

    for (v = 0; v < 6; v++) {
        draw(G_DIAL_BUTTON + v, s.frame[R_DIAL_BUTTON + v], R_DIAL_BUTTON + v, 0);
        if (s.lamp[v]) {
            draw(G_LAMP + v, s.frame[R_LAMP + v], R_LAMP + v, 0);
        }
        if (s.lamp[6 + v]) {
            draw(G_LAMP + 6 + v, s.frame[R_LAMP + 6 + v], R_LAMP + 6 + v, 0);
        }
    }
    draw(G_DIAL, s.frame[R_DIAL], R_DIAL, 0);
    if (s.dial_to != -1) {
        int n = frames(G_DIAL);

        s.frame[R_DIAL] = s.dial_to <= s.dial ? (s.frame[R_DIAL] + 1) % n
                                              : (s.frame[R_DIAL] + n - 1) % n;
        if (s.frame[R_DIAL] == dial_frames[s.dial_to]) {
            s.dial = s.dial_to;
            s.dial_to = -1;
            cursor_show();
        }
    }
    for (v = 0; v < 2; v++) {
        draw(G_COUNTER + v, s.frame[R_COUNTER + v], R_COUNTER + v, 0);
        if (s.counting == v && ++s.frame[R_COUNTER + v] == frames(G_COUNTER + v)) {
            s.frame[R_COUNTER + v] = 0;
            s.counting = -1;
            s.count[v] = (s.count[v] + 1) % 3;
            update_displays();
            play(G_COUNTER_SOUND);
            cursor_show();
        }
    }
    draw(G_RESET, s.frame[R_RESET], R_RESET, 0);
    if (s.reset_press && ++s.frame[R_RESET] == frames(G_RESET)) {
        s.frame[R_RESET] = 0;
        s.reset_press = 0;
        s.resetting = 1;
        play(G_RESET_SOUND);
    }
    if (s.resetting) {
        draw(G_RESETTING, s.frame[R_RESETTING], R_RESETTING, 0);
        if (s.frame[R_RESETTING] == 7) {
            play(G_RESETTING_SOUND);
        }
        if (s.frame[R_RESETTING] + 1 >= frames(G_RESETTING)) {
            s.frame[R_RESETTING] = 0;
            s.resetting = 0;
            reset_controls();
            cursor_show();
        } else {
            s.frame[R_RESETTING]++;
        }
    } else {
        draw(G_IDLE, s.frame[R_IDLE], R_IDLE, 0);
        draw(G_HUM, s.frame[R_HUM] / 2, R_HUM, 0);
        s.frame[R_HUM] = (s.frame[R_HUM] + 1) % (2 * frames(G_HUM));
    }
    for (v = 0; v < 2; v++) {
        draw(G_DISPLAY + v, s.display[v], R_DISPLAY + v, 0);
    }
    /* The levers, the last first. */
    for (v = 2; v >= 0; v--) {
        draw(G_GATE + 2 * v, s.frame[R_GATE + 2 * v], R_GATE + 2 * v, 1);
        draw(G_GATE + 2 * v + 1, s.frame[R_GATE + 2 * v + 1], R_GATE + 2 * v + 1, 1);
        if (s.moving != 0 && (s.moving < 0 ? -s.moving : s.moving) == v + 1) {
            move_gates(v);
        }
        draw(G_LEVER + v, s.frame[R_LEVER + v], R_LEVER + v, 0);
        if (s.lever_press == v && ++s.frame[R_LEVER + v] == frames(G_LEVER + v)) {
            s.frame[R_LEVER + v] = 0;
            s.moving = s.lever[v] ? -(v + 1) : v + 1;
            s.lever_press = -1;
            play(G_LEVER_SOUND);
        }
    }
    /* Graphic 41 is display 1's button, 42 display 0's. */
    for (v = 0; v < 2; v++) {
        draw(G_LAMP_BUTTON + v, s.frame[R_LAMP_BUTTON + v], R_LAMP_BUTTON + v, 0);
        if (s.lamp_press == (v ^ 1) && ++s.frame[R_LAMP_BUTTON + v] == frames(G_LAMP_BUTTON + v)) {
            s.frame[R_LAMP_BUTTON + v] = 0;
            try_lamp(v ^ 1);
            s.lamp_press = -1;
            cursor_show();
        }
    }
    draw(G_LIGHTS, s.frame[R_LIGHTS] / 3, R_LIGHTS, 0);
    s.frame[R_LIGHTS] = (s.frame[R_LIGHTS] + 1) % (3 * frames(G_LIGHTS));
    draw(G_GAUGE1, s.frame[R_GAUGE1], R_GAUGE1, 0);
    if (s.gauge1) {
        s.frame[R_GAUGE1]++;
        if (--s.gauge1 == 0) {
            /* The hive quietens with each lamp. */
            s.volume -= 50;
            play(G_LAMP_SOUND);
            sound_set_volume(puzzle_graphic(G_HIVE_SOUND), s.volume);
        }
    }
    draw(G_GAUGE2, s.frame[R_GAUGE2], R_GAUGE2, 0);
    if (s.gauge2) {
        s.gauge2--;
        s.frame[R_GAUGE2]++;
    }
}

/* sntrm.exe 0x429A40 Puzzle_HiveControl_mouseright */
static void control_leave(void)
{
    sound_stop(puzzle_graphic(G_HIVE_SOUND));
    sound_stop(puzzle_graphic(G_AMBIENT_SOUND));
    puzzle_exit();      /* the scene's shade tables back */
}

/* sntrm.exe 0x429D90 Puzzle_HiveControl_playSound: all twelve lamps. */
static void check_lamps(void)
{
    int i;

    for (i = 0; i < LAMPS; i++) {
        if (!s.lamp[i]) {
            return;
        }
    }
    if (!game_flag_get(SOLVED_FLAG)) {
        game_flag_set(SOLVED_FLAG);
        s.solved = 1;
        play(G_SOLVED_SOUND);
        cursor_hide();
    }
}

/* sntrm.exe 0x429D30 Puzzle_HiveControl_update */
static void control_frame(void)
{
    s_draw_count = 0;
    update_cursor();
    update_screen();
    if (!s.gauge1 && !s.gauge2) {
        check_lamps();
    }
    if (s.solved) {
        if (s.solved < 30 || sound_is_playing(puzzle_graphic(G_SOLVED_SOUND))) {
            s.solved++;
        } else {
            control_leave();
            cursor_show();
        }
    }
}

static void control_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), s.frame[R_BACKGROUND],
                       g_screen.origin_x + places[R_BACKGROUND][0], places[R_BACKGROUND][1], 0);
    for (i = 0; i < s_draw_count; i++) {
        int r = s_draws[i].record;

        if (s_draws[i].trans) {
            screen_draw_trans(puzzle_graphic(s_draws[i].n), s_draws[i].frame,
                              g_screen.origin_x + places[r][0], places[r][1], 0, 0);
        } else {
            puzzle_draw_graphic(s_draws[i].n, s_draws[i].frame, places[r][0], places[r][1]);
        }
    }
}

/* sntrm.exe 0x429920 Puzzle_HiveControl_init */
static void start(void)
{
    s.solved = 0;
    s.reset_press = 0;
    s.resetting = 0;
    s.gauge1 = s.gauge2 = 0;
    s.moving = 0;
    s.counting = -1;
    s.lamp_press = -1;
    s.lever_press = -1;
    s.dial_to = -1;
    s.frame[R_DIAL] = dial_frames[s.dial];
    update_displays();
}

/* sntrm.exe 0x429820 Puzzle_HiveControl_handleEvent's WM_ASYLUM_INIT:
 * the gates see through table 70, the hive hums. */
static void control_init(void)
{
    resource_id table = puzzle_graphic(G_TRANS_TABLE);

    start();
    s.rect = -2;
    update_cursor();
    screen_load_palette(puzzle_graphic(G_PALETTE));
    cursor_show();
    screen_setup_trans_tables(1, &table);
    screen_select_trans_table(0);
    sound_play(puzzle_graphic(G_HIVE_SOUND), 1, s.volume, 0);
    sound_play(puzzle_graphic(G_AMBIENT_SOUND), 1, g_sound_ambient_volume, 0);
    s_draw_count = 0;
}

/* sntrm.exe 0x429AA0 Puzzle_HiveControl_mouseleft: each part moves
 * with the cursor hidden. */
static void control_mouse_down(int x, int y)
{
    int i = find_hit(x, y);

    if (i < 0) {
        return;
    }
    if (i < HIT_DIAL + DIAL_POSITIONS) {
        if (s.dial != i) {
            s.dial_to = i;
            cursor_hide();
            play(G_DIAL_SOUND);
        }
    } else if (i < HIT_LEVER) {
        s.counting = i - HIT_COUNTER;
        cursor_hide();
        play(G_COUNTER_PRESS_SOUND);
    } else if (i < HIT_RESET) {
        s.lever_press = i - HIT_LEVER;
        cursor_hide();
    } else if (i == HIT_RESET) {
        s.reset_press = 1;
        cursor_hide();
        play(G_BUTTON_SOUND);
    } else {
        s.lamp_press = i - HIT_LAMP_0;
        cursor_hide();
        play(G_BUTTON_SOUND);
    }
}

static void control_mouse_up(void)
{
}

/* The pad's focus: on each part, near its middle. */
static void control_target(int i, int *x, int *y)
{
    int r = hits[i][1], px = 0, py = 0;

    puzzle_solid_point(puzzle_graphic(hits[i][0]), s.frame[r], &px, &py);
    *x = places[r][0] + px;
    *y = places[r][1] + py;
}

const struct puzzle g_puzzle_hive_control = {
    "the hive control", control_init, control_frame, control_draw, control_mouse_down,
    control_mouse_up, control_leave, control_target, HITS
};

/* sntrm.exe 0x42AA30 Puzzle_HiveControl_reset. The lamps are kept in
 * the original (they are only zero when the program starts); a new
 * game here puts them out too. */
void puzzle_hive_control_reset(void)
{
    int i;

    s.volume = g_sound_ambient_volume;
    for (i = 0; i < 3; i++) {
        s.lever[i] = 0;
    }
    s.count[0] = s.count[1] = 0;
    for (i = 0; i < RECORDS; i++) {
        s.frame[i] = 0;
    }
    for (i = 0; i < LAMPS; i++) {
        s.lamp[i] = 0;
    }
    s.dial = DIAL_START;
}
