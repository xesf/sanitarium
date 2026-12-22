/*
 * writings.c - puzzle 9, the writings on the wall (chapter 7).
 *
 * The wall (graphic 4) by a flickering light. Holding the magnifying
 * glass (item 3), the player sees through it the wall with its writing
 * (graphic 5, the texts 0x80000721 .. 0x8000072C written on it once at
 * the start), and flag 481 is set. Nothing is solved here: the right
 * button or a key goes back.
 *
 * With a pad the glass goes over a grid of places on the wall.
 */

#include <stdlib.h>
#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "screen.h"
#include "text.h"
#include "world.h"

#define SEEN_FLAG 481           /* the writing was read */
#define GLASS_ITEM 3            /* the magnifying glass, in hand */
#define LINES 12
#define GLASS_FRAMES 26         /* the glass's frames as it comes up */

/* The scene's graphics (WS_RESOURCES) the writings use. */
enum {
    G_WALL = 4,
    G_WRITING = 5,              /* the wall the writing goes on */
    G_PALETTE_DIM = 6,          /* 7 frames in 10: the light flickers */
    G_GLASS_RIM = 7,
    G_GLASS_MASK = 8,
    G_GLASS = 9,                /* the lens, the writing copied into it */
    G_PALETTE = 10,
    G_FONT = 42,
    G_CURSOR = 61
};

/* sntrm.exe 0x42B1D0 Puzzle_Writings_handleEvent, 5122: each text's
 * place (Text_drawSpacing: 16 between lines, wrapped at 24 pixels; see
 * make_writing). */
static const struct {
    int centred, x, y;
} lines[LINES] = {
    { 0, 70, 45 },   { 0, 130, 75 },  { 0, 70, 105 },  { 0, 130, 135 },
    { 0, 70, 165 },  { 0, 130, 195 }, { 0, 70, 225 },  { 0, 130, 255 },
    { 0, 70, 285 },  { 0, 130, 315 }, { 1, 320, 375 }, { 1, 320, 405 }
};

#define TEXT_FIRST 0x80000721u
#define LINE_WIDTH 24           /* Text_drawSpacing's width: a centred text's middle at x + 12 */

/* The glass: where its lens takes the wall from, around the pointer
 * less 50 (0x42AFB0), and where it puts it in graphic 9 (shrunk, as
 * the original's Blt does). */
enum {
    GLASS_OFFSET = 50,
    FROM_LEFT = 20, FROM_TOP = 20, FROM_RIGHT = 115, FROM_BOTTOM = 110,
    LENS_LEFT = 20, LENS_TOP = 20, LENS_RIGHT = 95, LENS_BOTTOM = 90
};

/* 0x457280 .. 0x457288 */
static struct {
    int ready;                  /* g_puzzle_writings_data_457284 */
    int glass;                  /* g_puzzleWritings_hasGlassMagnifier */
    int frame;                  /* g_puzzleWritings_frameIndex */
    int dim;                    /* this frame's palette is the dim one */
} s;

/* The wall with its writing, 640 x 480, made by the first draw. */
static u8 *s_writing;
static int s_writing_made;

static void make_writing(void)
{
    int i, y;

    if (s_writing == NULL) {
        s_writing = (u8 *)malloc(640 * 480);
    }
    if (s_writing == NULL) {
        return;
    }
    screen_draw_opaque(puzzle_graphic(G_WRITING), 0, g_screen.origin_x, 0, 0);
    text_load_font(puzzle_graphic(G_FONT));
    /* Text_drawEx (0x4359E0) wraps these texts at 24 pixels, narrower
     * than any first word. Such a word gives a line of length -1 (the
     * original bug that text.c fixes), which draws the whole text on one
     * line; the byte before each text (the previous one's end, 0 for all
     * twelve) then ends the loop. So the original shows each text whole
     * on its line, and the writings rely on it: text_draw_wrapped gave
     * each word a line of its own, in columns over each other, and the
     * glass showed them corrupted (as ScummVM #13145 reports of its
     * engine). Fixed: each text drawn whole on its line. */
    for (i = 0; i < LINES; i++) {
        const char *t = text_get(text_own(TEXT_FIRST + (u32)i));

        if (lines[i].centred) {
            text_draw_centered(g_screen.origin_x + lines[i].x, lines[i].y, LINE_WIDTH, t);
        } else {
            text_set_position(g_screen.origin_x + lines[i].x, lines[i].y);
            text_draw(t);
        }
    }
    for (y = 0; y < 480 && y < g_screen.height; y++) {
        memcpy(s_writing + y * 640, g_screen.pixels + (size_t)y * (size_t)g_screen.pitch + g_screen.origin_x,
               640);
    }
    s_writing_made = 1;
}

/* sntrm.exe 0x42B1D0 Puzzle_Writings_handleEvent, 5122 (WM_ASYLUM_INIT) */
static void writings_init(void)
{
    s.ready = 0;
    s.glass = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_FIELD_638) == GLASS_ITEM;
    s_writing_made = 0;
    screen_load_palette(puzzle_graphic(G_PALETTE));
    s.ready = 1;
    if (s.glass) {
        cursor_hide();
        game_global_flag1_set(1);
        game_flag_set(SEEN_FLAG);
    } else {
        cursor_set(puzzle_graphic(G_CURSOR), 0, 7, -1, CURSOR_ANIM_NONE);
    }
}

/* sntrm.exe 0x42AFB0 Puzzle_Writings_update, its state: the light, and
 * the glass coming up inside the wall's middle, going down outside. */
static void writings_frame(void)
{
    s.dim = s.ready && game_rand() % 10 < 7;
    screen_load_palette(puzzle_graphic(s.dim ? G_PALETTE_DIM : G_PALETTE));
    if (g_puzzle_y <= 20 || g_puzzle_y >= 430 || g_puzzle_x >= 530 || g_puzzle_x <= 50) {
        if (s.frame > 0) {
            s.frame--;
        }
    } else if (s.frame < GLASS_FRAMES) {
        s.frame++;
    }
}

/* The lens: graphic 9 with the wall's writing from (left, top) ..
 * (right, bottom) shrunk into its LENS rectangle. */
static void draw_glass(int x, int y)
{
    static u8 *lens;
    static size_t lens_size;
    struct graphic_frame f;
    int top = y + FROM_TOP, bottom = y + FROM_BOTTOM, left = x + FROM_LEFT, right = x + FROM_RIGHT;
    int lx, ly;

    if (!graphic_frame(puzzle_graphic(G_GLASS), 0, &f)) {
        return;
    }
    if (lens_size < (size_t)(f.width * f.height)) {
        free(lens);
        lens_size = (size_t)(f.width * f.height);
        lens = (u8 *)malloc(lens_size);
        if (lens == NULL) {
            lens_size = 0;
            return;
        }
    }
    memcpy(lens, f.pixels, (size_t)(f.width * f.height));
    top = SAN_MAX(top, 0);
    bottom = SAN_MIN(bottom, 480);
    if (s_writing != NULL && bottom > top) {
        for (ly = LENS_TOP; ly < LENS_BOTTOM && ly < f.height; ly++) {
            int sy = top + (ly - LENS_TOP) * (bottom - top) / (LENS_BOTTOM - LENS_TOP);

            for (lx = LENS_LEFT; lx < LENS_RIGHT && lx < f.width; lx++) {
                int sx = left + (lx - LENS_LEFT) * (right - left) / (LENS_RIGHT - LENS_LEFT);

                /* Outside the wall the original's Blt draws nothing. */
                if (sx >= 0 && sx < 640 && sy >= 0 && sy < 480) {
                    lens[ly * f.width + lx] = s_writing[sy * 640 + sx];
                }
            }
        }
    }
    screen_draw_pixels_masked(&f, lens, g_screen.origin_x + x, y, puzzle_graphic(G_GLASS_MASK),
                              g_screen.origin_x + x, y);
}

/* sntrm.exe 0x42AFB0 Puzzle_Writings_update, the drawing */
static void writings_draw(void)
{
    int x = g_puzzle_x - GLASS_OFFSET, y = g_puzzle_y - GLASS_OFFSET;

    if (!s_writing_made) {
        make_writing();
    }
    screen_draw_opaque(puzzle_graphic(G_WALL), 0, g_screen.origin_x, 0, 0);
    if (s.glass) {
        draw_glass(x, y);
        puzzle_draw_graphic(G_GLASS_RIM, s.frame, x, y);
    }
}

/* sntrm.exe 0x42B1B0 Puzzle_Writings_mouse: a click does nothing. */
static void writings_down(int x, int y)
{
    (void)x;
    (void)y;
}

static void writings_up(void)
{
}

/* The right button (or a key): the screen goes black, the player stays
 * held for the script that follows. */
static void writings_leave(void)
{
    static const u8 black[768];

    cursor_hide();
    game_global_flag1_set(1);
    screen_set_palette(black);
    puzzle_exit();
}

/* The pad: a grid of places for the glass over the written part of the
 * wall. The lens shows the wall from 30 left to 65 right and 30 above
 * to 60 below the pointer; the steps overlap a little, so every word is
 * read whole from one place or the next. The last row stays above 430,
 * where the glass goes down (writings_frame). */
#define GRID_COLUMNS 6
#define GRID_ROWS 6
#define GRID_LEFT 100           /* the first place: the lens from x 70 */
#define GRID_TOP 60             /* and from y 30 */
#define GRID_STEP_X 80
#define GRID_STEP_Y 73

static void writings_target(int i, int *x, int *y)
{
    *x = GRID_LEFT + GRID_STEP_X * (i % GRID_COLUMNS);
    *y = GRID_TOP + GRID_STEP_Y * (i / GRID_COLUMNS);
}

const struct puzzle g_puzzle_writings = {
    "the writings", writings_init, writings_frame, writings_draw, writings_down, writings_up,
    writings_leave, writings_target, GRID_COLUMNS * GRID_ROWS
};
