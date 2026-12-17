/*
 * puzzle.c - the puzzles (see puzzle.h): which one runs, the input, and
 * what they share. Each puzzle is in its own file here.
 */

#include <stdlib.h>
#include <string.h>

#include "puzzle.h"
#include "chapters/chapter11.h"
#include "puzzle_int.h"
#include "graphic.h"
#include "cursor.h"
#include "game.h"
#include "input.h"
#include "polygon.h"
#include "scene.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

static int s_current = -1;
static int s_pad;
static int s_focus;
int g_puzzle_x = 320, g_puzzle_y = 240;

resource_id puzzle_graphic(int n)
{
    return rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)n);
}

resource_id puzzle_sound(int n)
{
    return rd_u32(g_world.file.world + WS_SOUNDS + 4 * (u32)n);
}

void puzzle_play(int n)
{
    sound_play(puzzle_graphic(n), 0, g_sound_sfx_volume, 0);
}

void puzzle_queue(int n, int frame, int x, int y, int priority)
{
    screen_queue_add(puzzle_graphic(n), frame, g_screen.origin_x + x, y, 0, 0, priority);
}

void puzzle_draw_graphic(int n, int frame, int x, int y)
{
    screen_draw(puzzle_graphic(n), frame, g_screen.origin_x + x, y, 0);
}

void puzzle_solid_point(resource_id id, int frame, int *x, int *y)
{
    struct graphic_frame f;
    int px, py, best = -1, cx, cy;

    if (!graphic_frame(id, frame, &f)) {
        return;
    }
    cx = f.width / 2;
    cy = f.height / 2;
    for (py = 0; py < f.height; py++) {
        for (px = 0; px < f.width; px++) {
            int d = (px - cx) * (px - cx) + (py - cy) * (py - cy);

            if (f.pixels[py * f.width + px] != 0 && (best < 0 || d < best)) {
                best = d;
                *x = f.x + px;
                *y = f.y + py;
            }
        }
    }
    if (best < 0) {
        *x = f.x + cx;
        *y = f.y + cy;
    }
}

int puzzle_in_rect(const struct rect *r, int x, int y)
{
    return x >= r->left && x <= r->right && y >= r->top && y <= r->bottom;
}

/* A ray from (x, y) to the right, to 100 past the second point, against
 * the four edges; an odd count is inside. */
int puzzle_hit_test(const int points[][2], int x, int y, int index)
{
    int ray_x = points[index + 1][0] + x + 100, count = 0, i;

    for (i = index; i < index + 3; i++) {
        count += polygon_segments_cross(x, y, ray_x, y, points[i][0], points[i][1], points[i + 1][0],
                                        points[i + 1][1]);
    }
    count += polygon_segments_cross(x, y, ray_x, y, points[index][0], points[index][1],
                                    points[index + 3][0], points[index + 3][1]);
    return count & 1;
}

/* sntrm.exe 0x42E490 Puzzle_hitTest2: as Puzzle_hitTest, the ray
 * going to points[index + 2].x + x + 700. */
int puzzle_hit_test2(const int points[][2], int x, int y, int index)
{
    int ray_x = points[index + 2][0] + x + 700, count = 0, i;

    for (i = index; i < index + 3; i++) {
        count += polygon_segments_cross(x, y, ray_x, y, points[i][0], points[i][1], points[i + 1][0],
                                        points[i + 1][1]);
    }
    count += polygon_segments_cross(x, y, ray_x, y, points[index][0], points[index][1],
                                    points[index + 3][0], points[index + 3][1]);
    return count & 1;
}

void puzzle_exit(void)
{
    screen_queue_clear();
    screen_clear(0);
    s_current = -1;
    world_resume();
}

/* ------------------------------------------------------------------ */
/* The puzzles                                                         */

/* ------------------------------------------------------------------ */
/* The puzzles                                                         */

/* g_puzzle_eventHandlers, in its order. */
static struct puzzle s_puzzles[17] = {
    { "the VCR", 0, 0, 0, 0, 0, 0, 0, 0 },     /* g_puzzle_vcr */
    { "the pipes", 0, 0, 0, 0, 0, 0, 0, 0 },   /* g_puzzle_pipes */
    { "tic tac toe", 0, 0, 0, 0, 0, 0, 0, 0 }, /* g_puzzle_tictactoe */
    { "the lock", 0, 0, 0, 0, 0, 0, 0, 0 },    /* g_puzzle_lock */
    { "(none)", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the wheel", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the salvation board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the youth board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the key hides to board", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the writings", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the furnace (cut)", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the morgue door", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the clock", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the time machine", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the fisherman", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the hive machine", 0, 0, 0, 0, 0, 0, 0, 0 },
    { "the hive control", 0, 0, 0, 0, 0, 0, 0, 0 }
};

static void fill_table(void)
{
    s_puzzles[0] = g_puzzle_vcr;
    s_puzzles[1] = g_puzzle_pipes;
    s_puzzles[2] = g_puzzle_tictactoe;
    s_puzzles[3] = g_puzzle_lock;
    s_puzzles[5] = g_puzzle_wheel;
    s_puzzles[6] = g_puzzle_board_salvation;
    s_puzzles[7] = g_puzzle_board_youth;
    s_puzzles[8] = g_puzzle_board_key;
    s_puzzles[9] = g_puzzle_writings;
    s_puzzles[11] = g_puzzle_morguedoor;
    s_puzzles[12] = g_puzzle_clock;
    s_puzzles[13] = g_puzzle_timemachine;
    s_puzzles[14] = g_puzzle_fisherman;
    s_puzzles[15] = g_puzzle_hive_machine;
    s_puzzles[16] = g_puzzle_hive_control;
}

static const struct puzzle *current(void)
{
    return s_current >= 0 ? &s_puzzles[s_current] : NULL;
}

static int step_focus(const struct puzzle *p, int from, int dx, int dy);

/* With SAN_PUZZLE_CHECK set: whether the directions reach every part
 * there now from the first one (a check that a pad can do all a mouse
 * can; each part is a click). Logged, nothing else. */
static void check_pad(const struct puzzle *p)
{
    static const int dirs[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    u8 seen[256];
    int queue[256], head = 0, tail = 0, i, k, x, y, there = 0, first = -1, missing = 0;

    if (getenv("SAN_PUZZLE_CHECK") == NULL || p->targets > 256) {
        return;
    }
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < p->targets; i++) {
        p->target(i, &x, &y);
        san_log("pad check %s: part %d at (%d, %d)\n", p->name, i, x, y);
        if (x != PUZZLE_NO_TARGET) {
            there++;
            if (first < 0) {
                first = i;
            }
        }
    }
    if (first < 0) {
        san_log("pad check %s: no parts\n", p->name);
        return;
    }
    seen[first] = 1;
    queue[tail++] = first;
    while (head < tail) {
        int from = queue[head++];

        for (k = 0; k < 4; k++) {
            int to = step_focus(p, from, dirs[k][0], dirs[k][1]);

            if (!seen[to]) {
                seen[to] = 1;
                queue[tail++] = to;
            }
        }
    }
    for (i = 0; i < p->targets; i++) {
        p->target(i, &x, &y);
        if (x != PUZZLE_NO_TARGET && !seen[i]) {
            san_log("pad check %s: part %d (%d, %d) not reached\n", p->name, i, x, y);
            missing++;
        }
    }
    san_log("pad check %s: %d of %d parts reached\n", p->name, there - missing, there);
}

void puzzle_start(int n)
{
    fill_table();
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
    check_pad(&s_puzzles[n]);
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
        cursor_draw(g_screen.origin_x + g_puzzle_x, g_puzzle_y);
    }
}

/* The part in direction (dx, dy) from the one in focus: the best lined
 * up, then the nearest. */
static int step_focus(const struct puzzle *p, int from, int dx, int dy)
{
    int best = from, best_d = 0x7FFFFFFF, i, fx, fy;

    p->target(from, &fx, &fy);
    for (i = 0; i < p->targets; i++) {
        int x, y, ax, ay, d;

        if (i == from) {
            continue;
        }
        p->target(i, &x, &y);
        if (x == PUZZLE_NO_TARGET) {
            continue;
        }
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

/* When the part in focus went away (a letter used, a spider gone), the
 * part nearest to where the focus was. */
static void keep_focus(const struct puzzle *p)
{
    int i, x, y, best = -1, best_d = 0x7FFFFFFF;

    p->target(s_focus, &x, &y);
    if (x != PUZZLE_NO_TARGET) {
        return;
    }
    for (i = 0; i < p->targets; i++) {
        int d;

        p->target(i, &x, &y);
        if (x == PUZZLE_NO_TARGET) {
            continue;
        }
        d = (x - g_puzzle_x) * (x - g_puzzle_x) + (y - g_puzzle_y) * (y - g_puzzle_y);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (best >= 0) {
        s_focus = best;
    }
}

void puzzle_focus_part(int part)
{
    const struct puzzle *p = current();

    if (p != NULL && part >= 0 && part < p->targets) {
        s_focus = part;
    }
}

void puzzle_input(int pointer_x, int pointer_y)
{
    const struct puzzle *p = current();

    if (p == NULL) {
        return;
    }
    if (input_pressed(INPUT_CANCEL)
        || (input_pressed(INPUT_POINTER_SECONDARY) && game_takes_clicks())) {
        /* The right button, or a key (Puzzle_*_handleEvent). */
        p->leave();
        return;
    }
    if (pointer_x >= 0) {
        s_pad = 0;
        g_puzzle_x = pointer_x;
        g_puzzle_y = pointer_y;
        if (input_pressed(INPUT_POINTER_PRIMARY) && game_takes_clicks()) {
            p->down(g_puzzle_x, g_puzzle_y);
        }
        if (input_released(INPUT_POINTER_PRIMARY) && game_takes_clicks()) {
            p->up();
        }
        return;
    }
    s_pad = 1;
    keep_focus(p);
    if (input_pressed(INPUT_LEFT)) s_focus = step_focus(p, s_focus, -1, 0);
    if (input_pressed(INPUT_RIGHT)) s_focus = step_focus(p, s_focus, 1, 0);
    if (input_pressed(INPUT_UP)) s_focus = step_focus(p, s_focus, 0, -1);
    if (input_pressed(INPUT_DOWN)) s_focus = step_focus(p, s_focus, 0, 1);
    p->target(s_focus, &g_puzzle_x, &g_puzzle_y);
    if (input_pressed(INPUT_LEFT) || input_pressed(INPUT_RIGHT) || input_pressed(INPUT_UP)
        || input_pressed(INPUT_DOWN)) {
        san_log("puzzle focus %d\n", s_focus);
    }
    if (input_pressed(INPUT_CONFIRM) && game_takes_clicks()) {
        p->down(g_puzzle_x, g_puzzle_y);
    }
    if (input_released(INPUT_CONFIRM) && game_takes_clicks()) {
        p->up();
    }
}

/* sntrm.exe 0x4158F0 Game_reset: every puzzle's reset, from the table at
 * 0x4463EC (chapter 2's state among them). */
/* The puzzle block as the last load left it: what no hook maps. */
static u8 s_block[PUZZLE_BLOCK_SIZE];

void puzzle_reset(void)
{
    puzzle_lock_reset();      /* chapter 2's state with it */
    puzzle_vcr_reset();
    puzzle_pipes_reset();
    puzzle_wheel_reset();     /* the boards and chapter 5's lightning */
    puzzle_hive_control_reset();
    puzzle_morguedoor_reset();
    puzzle_timemachine_reset();
    puzzle_fisherman_reset();
    puzzle_clock_reset();
    chapter11_reset();        /* not a puzzle: the table's chapter 11 entry */
    s_current = -1;
    memset(s_block, 0, sizeof(s_block));
}

/* Savegame_saveData's "Blowup Puzzle Data" (0x4114E0): the block as
 * the exe keeps it. */
void puzzle_block_save(u8 *block)
{
    memcpy(block, s_block, PUZZLE_BLOCK_SIZE);
    puzzle_vcr_save(block);
    puzzle_lock_save(block);
    puzzle_pipes_save(block);
    puzzle_wheel_save(block);
    puzzle_boards_save(block);
    puzzle_morguedoor_save(block);
    puzzle_timemachine_save(block);
    puzzle_fisherman_save(block);
    puzzle_clock_save(block);
}

void puzzle_block_load(const u8 *block)
{
    memcpy(s_block, block, PUZZLE_BLOCK_SIZE);
    puzzle_vcr_load(block);
    puzzle_lock_load(block);
    puzzle_pipes_load(block);
    puzzle_wheel_load(block);
    puzzle_boards_load(block);
    puzzle_morguedoor_load(block);
    puzzle_timemachine_load(block);
    puzzle_fisherman_load(block);
    puzzle_clock_load(block);
    s_current = -1;
}
