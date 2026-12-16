/*
 * pipes.c - puzzle 1, the pipes (chapter 3, script 55).
 *
 * Four sources (nodes 0 .. 3) feed four tanks (nodes 25 .. 28) through
 * 21 turning pieces (nodes 4 .. 24). Each piece is in one of four
 * positions (a bit: 1, 2, 4, 8); a link between two nodes carries water
 * when both ends' masks have the position's bit. A source spreads 25
 * over the tanks it reaches; the lever (rect 21) drains them and sets
 * flag 96 + n when all four sources reach tank n alone. Spiders walk
 * about and can be squashed.
 */

#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

enum { PIECES = 21, NODES = 29, EDGES = 41, POINTS = 48, SPIDERS = 4 };

/* sntrm.exe 0x441BC8 g_puzzlePipes_rects: the 21 pieces, then the
 * lever. */
static const int rects[22][4] = {
    { 157, 60, 181, 84 },   { 162, 173, 186, 197 }, { 168, 274, 192, 298 }, { 203, 59, 227, 83 },
    { 204, 133, 228, 157 }, { 207, 172, 231, 196 }, { 272, 61, 296, 85 },   { 273, 132, 297, 156 },
    { 273, 262, 297, 286 }, { 318, 169, 342, 193 }, { 318, 207, 342, 231 }, { 317, 260, 341, 284 },
    { 381, 73, 405, 97 },   { 360, 170, 384, 194 }, { 361, 207, 385, 231 }, { 429, 172, 453, 196 },
    { 401, 242, 425, 266 }, { 399, 296, 423, 320 }, { 469, 120, 493, 144 }, { 466, 172, 490, 196 },
    { 460, 294, 484, 318 }, { 541, 92, 590, 265 }
};

/* 0x441D28 g_puzzlePipes_rectsInit: where each spider may walk. */
static const int spider_rects[SPIDERS][4] = {
    { -20, 63, 85, 328 }, { -20, 393, 187, 499 }, { 591, -20, 659, 264 }, { 543, 266, 659, 499 }
};

/* 0x441D68 g_puzzlePipes_points: the 4 tanks' gauges, the water of
 * edges 1 .. 40 (points 4 .. 43; 12, 31, 39 have none), and where the
 * full tank shows (44 .. 47). */
static const int points[POINTS][2] = {
    { 213, 394 }, { 280, 405 }, { 381, 395 }, { 464, 391 }, { 140, 65 },  { 170, 113 },
    { 175, 228 }, { 183, 317 }, { 189, 68 },  { 194, 181 }, { 216, 234 }, { 214, 106 },
    { -1, -1 },   { 246, 66 },  { 248, 137 }, { 245, 202 }, { 311, 45 },  { 280, 105 },
    { 281, 228 }, { 278, 299 }, { 336, 95 },  { 304, 154 }, { 303, 267 }, { 326, 196 },
    { 326, 239 }, { 324, 291 }, { 347, 177 }, { 347, 213 }, { 357, 294 }, { 387, 49 },
    { 407, 125 }, { -1, -1 },   { 370, 244 }, { 401, 177 }, { 406, 213 }, { 405, 273 },
    { 434, 81 },  { 432, 219 }, { 437, 294 }, { -1, -1 },   { 475, 72 },  { 471, 151 },
    { 468, 239 }, { 462, 324 }, { 233, 416 }, { 300, 430 }, { 398, 421 }, { 481, 416 }
};

/* 0x441EE8 and 0x441EF0: graphic 45's and graphic 33's places. */
static const int full_place[2] = { 518, 108 }, top_place[2] = { 204, 377 };

/* 0x441B18: the graphic offset of each position; 0x441B50: each piece's
 * first graphic (3, 7 or 11: three kinds, four positions each). */
static const int position_graphic[9] = { 0, 0, 1, 1, 2, 2, 2, 2, 3 };
static const int piece_graphic[PIECES] = {
    3, 3, 3, 3, 3, 7, 3, 7, 7, 7, 3, 7, 3, 7, 7, 11, 7, 3, 3, 3, 3
};

/* 0x441B40: the tanks' flags. */
static const int tank_flags[4] = { 96, 97, 98, 99 };

/* 0x441EF8: each node's links { node, edge, this mask, its mask } (up
 * to four, node -1 for none). Every edge is in both its nodes. */
static const struct link {
    signed char node, edge;
    unsigned char mask, other;
} links[NODES][4] = {
    { { 4, 1, 15, 12 } },
    { { 10, 13, 15, 3 } },
    { { 16, 26, 15, 6 } },
    { { 22, 37, 15, 6 } },
    { { 0, 1, 12, 15 }, { 5, 2, 9, 6 }, { 7, 5, 3, 6 } },
    { { 4, 2, 6, 9 }, { 6, 3, 9, 6 }, { 9, 6, 3, 14 } },
    { { 5, 3, 6, 9 }, { 25, 4, 9, 15 }, { 9, 7, 3, 13 } },
    { { 4, 5, 6, 3 }, { 8, 8, 9, 6 }, { 10, 10, 3, 12 } },
    { { 7, 8, 6, 9 }, { 9, 9, 9, 7 }, { 11, 11, 3, 14 } },
    { { 5, 6, 14, 3 }, { 6, 7, 13, 3 }, { 8, 9, 7, 9 }, { 12, 12, 11, 14 } },
    { { 7, 10, 12, 3 }, { 1, 13, 3, 15 }, { 11, 14, 9, 7 } },
    { { 8, 11, 14, 3 }, { 10, 14, 7, 9 }, { 12, 15, 13, 7 }, { 13, 18, 11, 14 } },
    { { 9, 12, 14, 11 }, { 11, 15, 7, 13 }, { 26, 16, 13, 15 }, { 15, 19, 11, 14 } },
    { { 16, 17, 7, 12 }, { 11, 18, 14, 11 }, { 14, 20, 13, 6 }, { 17, 23, 11, 14 } },
    { { 13, 20, 6, 13 }, { 15, 21, 9, 7 }, { 18, 24, 3, 14 } },
    { { 12, 19, 14, 11 }, { 14, 21, 7, 9 }, { 27, 22, 13, 15 }, { 21, 25, 11, 12 } },
    { { 13, 17, 12, 7 }, { 2, 26, 6, 15 }, { 19, 33, 3, 5 } },
    { { 13, 23, 14, 11 }, { 22, 27, 7, 12 }, { 18, 28, 13, 7 }, { 19, 30, 11, 10 } },
    { { 14, 24, 14, 3 }, { 17, 28, 7, 13 }, { 20, 29, 13, 14 }, { 20, 31, 11, 7 } },
    { { 17, 30, 10, 11 }, { 16, 33, 5, 3 }, { 20, 34, 5, 11 }, { 23, 36, 10, 12 } },
    { { 18, 29, 14, 13 }, { 18, 31, 7, 11 }, { 21, 32, 13, 6 }, { 19, 34, 11, 5 } },
    { { 15, 25, 12, 11 }, { 20, 32, 6, 13 }, { 24, 35, 3, 12 } },
    { { 17, 27, 12, 7 }, { 3, 37, 6, 15 }, { 23, 38, 9, 6 } },
    { { 19, 36, 12, 10 }, { 22, 38, 6, 9 }, { 24, 39, 9, 6 } },
    { { 21, 35, 12, 3 }, { 23, 39, 6, 9 }, { 28, 40, 9, 15 } },
    { { 6, 4, 15, 9 } },
    { { 12, 16, 15, 13 } },
    { { 15, 22, 15, 13 } },
    { { 24, 40, 15, 9 } }
};

/* A spider: 0x4565B0, 52 bytes each. */
struct spider {
    int active, squashed, moving, dir;
    int frame, frame_count;
    int target_x, target_y, x, y, width, height;
    resource_id graphic;
};

static struct {
    int mask[NODES];            /* 0x45A860; nodes 4 .. 24 the pieces */
    int visited[NODES];         /* 0x456688 */
    int reach[4][4];            /* 0x456700: source, tank */
    int wet[EDGES];             /* 0x456740 */
    unsigned char level[4];     /* 0x4567E8, drawn */
    unsigned char target[4];    /* 0x4567EC */
    int frames[POINTS];         /* 0x4567F0 */
    int reached[4];             /* 0x456910: tanks each source reaches */
    int sources[4];             /* 0x456920: sources reaching each tank */
    int source;                 /* 0x4565A0 */
    int draining;               /* 0x4567E4 */
    int lever_frame;            /* 0x456904 */
    int active_count;           /* 0x456908 */
    int music_volume;           /* 0x456930 */
    int rect;                   /* 0x446B00 g_puzzlePipes_rectIndex */
    struct spider spiders[SPIDERS];
} s;

static struct {
    resource_id id;
    int frame, x, y;
    u32 flags;
} s_draws[128];
static int s_draw_count;

static void draw_id(resource_id id, int frame, int x, int y, u32 flags)
{
    if (s_draw_count < (int)(sizeof(s_draws) / sizeof(s_draws[0]))) {
        s_draws[s_draw_count].id = id;
        s_draws[s_draw_count].frame = frame;
        s_draws[s_draw_count].x = x;
        s_draws[s_draw_count].y = y;
        s_draws[s_draw_count].flags = flags;
        s_draw_count++;
    }
}

/* sntrm.exe 0x425570 Puzzle_Pipes_setupHelper: the water from node
 * `index` on. */
static void flow(int index)
{
    int k;

    if (index >= 25) {
        s.reach[s.source][index - 25] = 1;
        s.reached[s.source]++;
        s.sources[index - 25]++;
    }
    if (s.visited[index]) {
        return;
    }
    s.visited[index] = 1;
    for (k = 0; k < 4; k++) {
        const struct link *l = &links[index][k];

        if (l->mask == 0 || !(s.mask[index] & l->mask)) {
            continue;
        }
        s.wet[l->edge] = 1;
        if (s.mask[l->node] & l->other) {
            flow(l->node);
        }
    }
}

/* sntrm.exe 0x425620 Puzzle_Pipes_setup. With `now`, the gauges show
 * the new levels at once. */
static void setup(int now)
{
    int i, t;

    memset(s.wet, 0, sizeof(s.wet));
    memset(s.reach, 0, sizeof(s.reach));
    memset(s.reached, 0, sizeof(s.reached));
    memset(s.sources, 0, sizeof(s.sources));
    for (i = 0; i < 4; i++) {
        memset(s.visited, 0, sizeof(s.visited));
        s.source = i;
        flow(i);
    }
    /* A 16 byte clear: the four levels and the first three frames. */
    memset(s.target, 0, sizeof(s.target));
    s.frames[0] = s.frames[1] = s.frames[2] = 0;
    for (i = 0; i < 4; i++) {
        for (t = 0; t < 4; t++) {
            if (s.reach[i][t]) {
                s.target[t] = (unsigned char)(s.target[t] + 25 / s.reached[i]);
            }
        }
    }
    if (now) {
        memcpy(s.level, s.target, sizeof(s.level));
    }
}

/* sntrm.exe 0x425700 Puzzle_Pipes_findRect: a piece, the lever (21), a
 * spider (22 .. 25, live or not), or -1. */
static int find_rect(int x, int y)
{
    int i;

    for (i = 0; i < 22; i++) {
        if (x >= rects[i][0] && y >= rects[i][1] && x <= rects[i][2] && y <= rects[i][3]) {
            return i;
        }
    }
    for (i = 0; i < SPIDERS; i++) {
        const struct spider *p = &s.spiders[i];

        if (x >= p->x - p->width / 2 && y >= p->y - p->height / 2 && x <= p->x + p->width / 2
            && y <= p->y + p->height / 2) {
            return 22 + i;
        }
    }
    return -1;
}

/* sntrm.exe 0x425EE0 Puzzle_Pipes_updateCursor */
static void update_cursor(void)
{
    int r = find_rect(g_puzzle_x, g_puzzle_y);
    resource_id c = puzzle_graphic(16);

    if (s.rect != r) {
        s.rect = r;
        cursor_set(c, 0, graphic_frame_count(c), 0, r == -1 ? CURSOR_ANIM_NONE : CURSOR_ANIM_BOUNCE);
    }
}

/* sntrm.exe 0x425950 Puzzle_Pipes_checkFlags: tank n's flag when all
 * four sources reach it and no other. */
static void check_flags(void)
{
    int n, k;

    for (n = 0; n < 4; n++) {
        if (s.sources[n] != 4) {
            game_flag_clear(tank_flags[n]);
            continue;
        }
        game_flag_set(tank_flags[n]);
        for (k = 0; k < 4; k++) {
            if (k != n && s.sources[k] != 0) {
                game_flag_clear(tank_flags[n]);
                break;
            }
        }
    }
}

/* sntrm.exe 0x426080 Puzzle_Pipes_initResources: the spiders, each
 * less likely as more come. */
static void init_spiders(void)
{
    static const int walk[4] = { 34, 36, 35, 35 };
    int i;

    s.active_count = 0;
    for (i = 0; i < SPIDERS; i++) {
        struct spider *p = &s.spiders[i];
        const int *r = spider_rects[i];
        struct graphic_frame f;

        p->active = game_rand() % 100 < 10 * (4 - s.active_count);
        p->squashed = 0;
        p->moving = 0;
        p->dir = game_rand() % 4;
        p->frame = 0;
        p->target_x = r[0];
        p->target_y = r[1];
        p->x = r[0] + game_rand() % (r[2] - r[0] + 1);
        p->y = r[1] + game_rand() % (r[3] - r[1] + 1);
        p->graphic = puzzle_graphic(walk[p->dir]);
        p->frame_count = graphic_frame_count(p->graphic);
        p->width = p->height = 0;
        if (graphic_frame(p->graphic, p->frame, &f)) {
            p->width = f.width;
            p->height = f.height;
        }
        if (p->active) {
            s.active_count++;
        }
    }
}

/* The spiders' part of Puzzle_Pipes_update: drawn, and a live one walks
 * now and then (2.5 % of the frames) to a random point straight ahead. */
static void update_spiders(void)
{
    int i;

    for (i = 0; i < SPIDERS; i++) {
        struct spider *p = &s.spiders[i];
        const int *r = spider_rects[i];

        if (!p->active) {
            continue;
        }
        draw_id(p->graphic, p->frame / 2, p->x - p->width / 2, p->y - p->height / 2,
                p->dir == 3 ? SCREEN_FLAG_MIRROR : 0);
        if (p->squashed) {
            continue;
        }
        if (p->moving) {
            if (p->x == p->target_x && p->y == p->target_y) {
                p->moving = 0;
                continue;
            }
            p->frame = (p->frame + 1) % (2 * p->frame_count);
            switch (p->dir) {
            case 0: p->y--; break;
            case 1: p->y++; break;
            case 2: p->x--; break;
            case 3: p->x++; break;
            default: break;
            }
        } else if (game_rand() % 1000 < 25) {
            p->moving = 1;
            p->dir = game_rand() % 4;
            switch (p->dir) {
            case 0:
                p->target_x = p->x;
                p->target_y = r[1] + game_rand() % (p->y - r[1] + 1);
                p->graphic = puzzle_graphic(34);
                break;
            case 1:
                p->target_x = p->x;
                p->target_y = p->y + game_rand() % (r[3] - p->y + 1);
                p->graphic = puzzle_graphic(36);
                break;
            case 2:
                p->target_x = r[0] + game_rand() % (p->x - r[0] + 1);
                p->target_y = p->y;
                p->graphic = puzzle_graphic(35);
                break;
            default:
                p->target_x = p->x + game_rand() % (r[2] - p->x + 1);
                p->target_y = p->y;
                p->graphic = puzzle_graphic(35);
                break;
            }
        }
    }
}

static void leave(void)
{
    sound_stop(puzzle_graphic(41));
    sound_set_music_volume(s.music_volume);
    puzzle_exit();
}

/* sntrm.exe 0x4259D0 Puzzle_Pipes_update */
static void pipes_frame(void)
{
    int i;

    s_draw_count = 0;
    update_cursor();
    for (i = 0; i < PIECES; i++) {
        /* g_puzzlePipes_frameIndexes (0x4568B0) is never set: frame 0. */
        int n = piece_graphic[i] + position_graphic[s.mask[4 + i]];

        draw_id(puzzle_graphic(n), 0, rects[i][0], rects[i][1], 0);
    }
    for (i = 0; i < 44; i++) {
        if (i < 4) {
            /* A tank's gauge, its level moving a step a frame. */
            draw_id(puzzle_graphic(18), s.frames[i], points[i][0], points[i][1] - (s.level[i] >> 1) + 49, 0);
            if (s.level[i] < s.target[i]) {
                s.level[i]++;
            } else if (s.level[i] > s.target[i]) {
                s.level[i]--;
            }
        } else if (s.wet[i - 3] && i != 12 && i != 31 && i != 39) {
            int n = i == 8 || i == 9 || i == 22 || i == 23 || i == 26 || i == 27 ? 32 : 15;
            int count = graphic_frame_count(puzzle_graphic(n));

            draw_id(puzzle_graphic(n), s.frames[i], points[i][0], points[i][1], 0);
            s.frames[i]++;
            s.frames[i] = count > 0 ? s.frames[i] % count : 0;
        }
    }
    draw_id(puzzle_graphic(33), 0, top_place[0], top_place[1], 0);
    for (i = 0; i < 4; i++) {
        if (s.level[i] == 100) {
            draw_id(puzzle_graphic(40), s.frames[44 + i], points[44 + i][0], points[44 + i][1], 0);
            draw_id(puzzle_graphic(45), 0, full_place[0], full_place[1], 0);
            break;
        }
    }
    if (s.draining && s.lever_frame == 0) {
        cursor_hide();
    }
    draw_id(puzzle_graphic(2), s.lever_frame, rects[21][0], rects[21][1], 0);
    if (s.draining) {
        s.lever_frame++;
    }
    update_spiders();
    world_update_ambient();
    if (s.draining && s.lever_frame >= graphic_frame_count(puzzle_graphic(2))) {
        s.draining = 0;
        s.lever_frame = 0;
        cursor_show();
        leave();
    }
}

static void pipes_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(1), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < s_draw_count; i++) {
        screen_draw(s_draws[i].id, s_draws[i].frame, g_screen.origin_x + s_draws[i].x, s_draws[i].y,
                    s_draws[i].flags);
    }
}

/* sntrm.exe 0x425F50 Puzzle_Pipes_handleEvent's WM_ASYLUM_INIT: the
 * music down to -1000 at most, the water's sound. */
static void pipes_init(void)
{
    int volume = sound_music_volume();

    s.music_volume = volume;
    sound_set_music_volume(volume >= -1000 ? -1000 : volume);
    sound_play(puzzle_graphic(41), 1, g_sound_ambient_volume, 0);
    screen_load_palette(puzzle_graphic(0));
    s.rect = -2;
    update_cursor();
    cursor_show();
    init_spiders();
    setup(1);
    s_draw_count = 0;
}

/* sntrm.exe 0x4257E0 Puzzle_Pipes_leftdown */
static void pipes_mouse_down(int x, int y)
{
    int r = find_rect(x, y);

    if (r == -1) {
        return;
    }
    if (r == 21) {
        sound_play(puzzle_graphic(43), 0, g_sound_sfx_volume, 0);
        s.draining = 1;
        check_flags();
    } else if (r < 21) {
        sound_play(puzzle_graphic(42), 0, g_sound_sfx_volume, 0);
        s.mask[4 + r] *= 2;
        if (s.mask[4 + r] > 8) {
            s.mask[4 + r] = 1;
        }
        setup(0);
    } else {
        static const int squash[4] = { 37, 39, 38, 38 };
        struct spider *p = &s.spiders[r - 22];

        sound_play(puzzle_graphic(44), 0, g_sound_sfx_volume, 0);
        p->squashed = 1;
        p->frame = 0;
        if (p->dir >= 0 && p->dir < 4) {
            p->graphic = puzzle_graphic(squash[p->dir]);
        }
        speech_play_player(11);
    }
}

static void pipes_mouse_up(void)
{
}

/* The right button (keys only take screenshots here). */
static void pipes_leave(void)
{
    leave();
}

/* The pad's focus: the pieces, the lever, and the spiders that walk. */
static void pipes_target(int i, int *x, int *y)
{
    if (i < 22) {
        *x = (rects[i][0] + rects[i][2]) / 2;
        *y = (rects[i][1] + rects[i][3]) / 2;
    } else if (s.spiders[i - 22].active && !s.spiders[i - 22].squashed) {
        *x = s.spiders[i - 22].x;
        *y = s.spiders[i - 22].y;
    } else {
        *x = *y = PUZZLE_NO_TARGET;
    }
}

const struct puzzle g_puzzle_pipes = {
    "the pipes", pipes_init, pipes_frame, pipes_draw, pipes_mouse_down, pipes_mouse_up, pipes_leave,
    pipes_target, 22 + SPIDERS
};

/* sntrm.exe 0x4261D0 Puzzle_Pipes_reset: the pieces' first positions. */
void puzzle_pipes_reset(void)
{
    static const int first[PIECES] = {
        1, 1, 2, 1, 2, 1, 1, 1, 2, 8, 2, 2, 2, 1, 8, 1, 2, 2, 8, 4, 4
    };
    int i;

    memset(&s, 0, sizeof(s));
    for (i = 0; i < 4; i++) {
        s.mask[i] = 15;
        s.mask[25 + i] = 15;
    }
    for (i = 0; i < PIECES; i++) {
        s.mask[4 + i] = first[i];
    }
}

/* The pieces in the save files' puzzle block: the 29 masks from
 * 0x45A860 (up to 0x45A8D0, the wheel's position follows). */
void puzzle_pipes_save(u8 *b)
{
    int i;

    for (i = 0; i < NODES; i++) {
        wr_s32(b + PUZZLE_AT(0x45A860) + 4 * i, s.mask[i]);
    }
}

void puzzle_pipes_load(const u8 *b)
{
    int i;

    for (i = 0; i < NODES; i++) {
        s.mask[i] = rd_s32(b + PUZZLE_AT(0x45A860) + 4 * i);
    }
}
