/*
 * clock.c - puzzle 12, the clock (chapter 10, script 25).
 *
 * Twelve hours round the face. A click on one turns the hand, a frame
 * at a time, to that hour; with the cursor hidden meanwhile, so no other
 * click is taken. The hand stopping on twelve sets flag 511 and the
 * puzzle ends; the right button (cancel) leaves.
 */

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"

#define HOURS 12
#define SOLVED_FLAG 511

/* The scene's graphics (WS_RESOURCES). */
enum {
    G_PENDULUM = 2,         /* swings, a frame each update */
    G_HAND = 3,             /* a frame per position of the hand */
    G_WEIGHT = 4,           /* always frame 6 */
    G_BACKGROUND = 5,
    G_PALETTE = 6,
    G_CURSOR = 7
};

/* The first frames (Puzzle_Clock_reset 0x41D7D0, and message 5122). */
enum { HAND_START = 10, WEIGHT_FRAME = 6 };

/* sntrm.exe 0x441990: the hand's frame at each hour, 1 .. 12 (read from
 * the exe; [11], at 0x4419BC, is the one Puzzle_Clock_setFlag tests). */
static const int hour_frame[HOURS] = { 2, 4, 6, 8, 10, 11, 13, 15, 17, 19, 21, 0 };

/* sntrm.exe 0x441A00 .. 0x441A17: where the pendulum, the hand and the
 * weight are drawn (read from the exe). */
static const int pendulum_at[2] = { 322, 187 };
static const int hand_at[2] = { 267, 109 };
static const int weight_at[2] = { 274, 124 };

/* sntrm.exe 0x441A30 g_puzzleClock_Rects: each hour's rectangle, edges
 * in (read from the exe, 12 up to 0x441AF8). */
static const struct rect hour_rect[HOURS] = {
    { 354, 121, 373, 142 }, { 384, 119, 405, 146 }, { 405, 135, 424, 160 },
    { 404, 168, 425, 193 }, { 389, 205, 410, 236 }, { 359, 240, 383, 270 },
    { 325, 255, 341, 284 }, { 294, 253, 313, 284 }, { 277, 237, 294, 264 },
    { 273, 201, 301, 235 }, { 290, 168, 315, 195 }, { 315, 133, 344, 162 }
};

/* 0x456394, 0x45AAB4, 0x45AAB8, 0x456398, 0x45638C, 0x456390 */
static struct {
    int pendulum;           /* g_puzzleClock_frameIndex_0 */
    int hand;               /* g_puzzleClock_frameIndex_2 */
    int weight;             /* g_puzzleClock_frameIndex_1 */
    int target;             /* g_puzzleClock_currentFrameIndex */
    int turning;            /* g_puzzleClock_showCursor: the hand turns */
    int leaving;            /* g_puzzleClock_rightButtonClicked */
    int rect;               /* g_puzzleClock_currentRect */
    int shown_pendulum, shown_hand; /* drawn, before this update's step */
} s = { 0, HAND_START, WEIGHT_FRAME, HAND_START, 0, 0, -2, 0, HAND_START };

/* sntrm.exe 0x41D610 Puzzle_Clock_findRect */
static int find_rect(int x, int y)
{
    int i;

    for (i = 0; i < HOURS; i++) {
        if (puzzle_in_rect(&hour_rect[i], x, y)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x41D5A0 Puzzle_Clock_updateCursor: bouncing over an hour. */
static void update_cursor(void)
{
    int r = find_rect(g_puzzle_x, g_puzzle_y);

    if (r != s.rect) {
        resource_id id = puzzle_graphic(G_CURSOR);

        s.rect = r;
        cursor_set(id, 0, graphic_frame_count(id), -1, r == -1 ? CURSOR_ANIM_NONE : CURSOR_ANIM_BOUNCE);
    }
}

/* sntrm.exe 0x41D4E0 Puzzle_Clock_setFlag: the hand on twelve. */
static void set_flag(void)
{
    if (s.hand == hour_frame[HOURS - 1]) {
        game_flag_set(SOLVED_FLAG);
    }
}

/* sntrm.exe 0x41D7D0 Puzzle_Clock_reset */
void puzzle_clock_reset(void)
{
    s.hand = HAND_START;
    s.weight = WEIGHT_FRAME;
    s.pendulum = 0;
}

/* sntrm.exe 0x41D3E0 Puzzle_Clock_handleEvent, message 5122 */
static void clock_init(void)
{
    s.rect = -2;
    update_cursor();
    screen_load_palette(puzzle_graphic(G_PALETTE));
    cursor_show();
    s.weight = WEIGHT_FRAME;
    s.hand = HAND_START;
    s.target = HAND_START;
    s.turning = 0;
    s.leaving = 0;
}

/* sntrm.exe 0x41D500 Puzzle_Clock_mouseleft: the hand starts towards
 * the hour (a first step at once), the cursor hidden. */
static void clock_down(int x, int y)
{
    int r = find_rect(x, y);

    if (r < 0) {
        return;
    }
    s.target = hour_frame[r];
    s.hand = (s.hand + 1) % graphic_frame_count(puzzle_graphic(G_HAND));
    s.turning = 1;
    cursor_hide();
}

static void clock_up(void)
{
}

/* sntrm.exe 0x41D4D0 Puzzle_Clock_mouseright */
static void clock_leave(void)
{
    set_flag();
    s.leaving = 1;
}

/* sntrm.exe 0x41D660 Puzzle_Clock_update, its state (from the
 * disassembly: each frame count is the graphic's, where the export
 * passes the frame). The drawing is clock_draw. */
static void clock_frame(void)
{
    update_cursor();
    s.shown_pendulum = s.pendulum;
    s.shown_hand = s.hand;
    s.pendulum = (s.pendulum + 1) % graphic_frame_count(puzzle_graphic(G_PENDULUM));
    if (s.target != s.hand) {
        s.hand = (s.hand + 1) % graphic_frame_count(puzzle_graphic(G_HAND));
    } else if (s.turning) {
        s.turning = 0;
        cursor_show();
        set_flag();
    }
    if (s.leaving) {
        puzzle_exit();
    } else if (game_flag_get(SOLVED_FLAG)) {
        clock_leave();
    }
}

/* The original draws before it steps: the frames kept in clock_frame. */
static void clock_draw(void)
{
    screen_draw_opaque(puzzle_graphic(G_BACKGROUND), 0, g_screen.origin_x, 0, 0);
    puzzle_draw_graphic(G_PENDULUM, s.shown_pendulum, pendulum_at[0], pendulum_at[1]);
    puzzle_draw_graphic(G_WEIGHT, s.weight, weight_at[0], weight_at[1]);
    puzzle_draw_graphic(G_HAND, s.shown_hand, hand_at[0], hand_at[1]);
}

/* The pad: the twelve hours. */
static void clock_target(int i, int *x, int *y)
{
    *x = (hour_rect[i].left + hour_rect[i].right) / 2;
    *y = (hour_rect[i].top + hour_rect[i].bottom) / 2;
}

const struct puzzle g_puzzle_clock = {
    "the clock", clock_init, clock_frame, clock_draw, clock_down, clock_up, clock_leave,
    clock_target, HOURS
};

/* The hand (g_puzzleClock_frameIndex_2, 0x45AAB4) and the weight
 * (_frameIndex_1, 0x45AAB8) in the save files' puzzle block. */
void puzzle_clock_save(u8 *b)
{
    wr_s32(b + PUZZLE_AT(0x45AAB4), s.hand);
    wr_s32(b + PUZZLE_AT(0x45AAB8), s.weight);
}

void puzzle_clock_load(const u8 *b)
{
    s.hand = s.shown_hand = rd_s32(b + PUZZLE_AT(0x45AAB4));
    s.weight = rd_s32(b + PUZZLE_AT(0x45AAB8));
}
