/*
 * screen.h - the 8 bit frame the game draws into, and its palette.
 *
 * The original runs at 640 x 480 in 256 colours through DirectDraw. The
 * output here is always wide, 480 lines high:
 *
 *   16:10  768 x 480   the default (Steam Deck)
 *   16:9   854 x 480
 *
 * and the game draws into a view inside it, whose width follows the aspect
 * mode, toggled at any time:
 *
 *   wide   the whole output: scrolling scenes show more of their background
 *   4:3    640 x 480 centred, black bars on both sides: the original
 *
 * The output never changes shape, so the window or display mode does not
 * change on a toggle. Except on a 4:3 display (`fit_4_3`, set from the
 * display's shape by main.c): there the 4:3 view is the whole output,
 * 640 x 480 with no bars, and the wide view is shown letterboxed. `pixels` points at the view's top left corner, so
 * drawing code never sees the bars.
 *
 * Screens drawn for exactly 640 x 480 (menus, encounters, puzzles, the
 * last chapter) are drawn at `origin_x`, centred in the view, with
 * extension art or black on both sides (see docs/widescreen.md).
 *
 * The original kept every frame in a DirectDraw surface and let
 * DirectDraw blit the simple cases. Here every blit is done in software,
 * with the original's own software routines as the model.
 */

#ifndef SAN_SCREEN_H
#define SAN_SCREEN_H

#include "graphic.h"

#define SCREEN_BASE_WIDTH 640
#define SCREEN_HEIGHT 480
#define SCREEN_MAX_WIDTH 854

enum screen_aspect {
    SCREEN_ASPECT_4_3,
    SCREEN_ASPECT_16_10,
    SCREEN_ASPECT_16_9,
    SCREEN_ASPECT_COUNT
};

/* A clip rectangle with inclusive right and bottom, as the original keeps
 * g_clipRect. (IDA types it as a RECT, but Screen_clip at 0x432840 reads its
 * fields in the order left, right, top, bottom.) */
struct screen_clip {
    int left, right, top, bottom;
};

struct screen {
    u8 *pixels;         /* the view: base + view_x */
    int width, height, pitch;   /* of the view; pitch is the output's */
    int origin_x;       /* left edge of the centred 640 wide area, in the view */
    enum screen_aspect aspect;  /* of the view */
    enum screen_aspect wide;    /* of the output: 16:10 or 16:9 */
    int fit_4_3;        /* a 4:3 display: the 4:3 view fills the output */
    u8 *base;           /* the output */
    int out_width;      /* the output's width */
    int view_x;         /* the view's left edge in the output */
    struct screen_clip clip;
    u8 palette[256 * 3];    /* 8 bit RGB, as handed to the platform */
    int palette_dirty;
    int mirror_axis;        /* g_screen_flag, Screen_setFlag; -1 for none */
};

extern struct screen g_screen;

/* `wide` is the output's shape (16:10 or 16:9; anything else gives
 * 16:10), `aspect` the view's to start with. */
void screen_init(enum screen_aspect wide, enum screen_aspect aspect);
void screen_shutdown(void);

/* Changes the view: 4:3, or the output's wide aspect. Giving another wide
 * aspect changes the output's shape too. The content must be drawn again. */
void screen_set_aspect(enum screen_aspect aspect);

/* Wide <-> 4:3. */
void screen_toggle_aspect(void);
/* The view toggle: 4:3, wide, wide in HD (with an HD pack). */
void screen_cycle_view(void);
const char *screen_aspect_name(enum screen_aspect aspect);
int screen_aspect_width(enum screen_aspect aspect);

void screen_clear(u8 colour);
void screen_set_clip(int left, int top, int right, int bottom);
void screen_reset_clip(void);

/* sntrm.exe 0x431EA0 Screen_setFlag: the x around which mirrored frames
 * turn, or -1 to turn them inside the graphic's max width. */
void screen_set_mirror_axis(int x);

/* Draw flags, with the original's values. */
#define SCREEN_FLAG_MIRROR 0x2u            /* DDBLTFX_MIRRORLEFTRIGHT */
#define SCREEN_FLAG_TRANS 0x10000000u      /* through the selected table */
#define SCREEN_FLAG_SOFTWARE 0x80000000u   /* the original's software path */

/* sntrm.exe 0x434F40 Screen_draw: frame `index` of graphic `id` at
 * (x, y), colour 0 transparent. */
int screen_draw(resource_id id, int index, int x, int y, u32 flags);

/* sntrm.exe 0x434FD0 Screen_drawNoColorKey: every pixel drawn. */
int screen_draw_opaque(resource_id id, int index, int x, int y, u32 flags);

/* sntrm.exe 0x434F80 Screen_drawTrans: through translucency table
 * `table` (see screen_setup_trans_tables). */
int screen_draw_trans(resource_id id, int index, int x, int y, u32 flags, int table);

/* Not in the original: frame `f` placed as screen_draw places it, drawn
 * from `pixels` (f->width * f->height, colour 0 left out), through
 * table `table` unless it is -1. */
int screen_draw_pixels(const struct graphic_frame *f, const u8 *pixels, int x, int y, int table);

/* Not in the original: the same, `pixels` made from frame `index` of
 * graphic `id` (see through where they are 0): in the HD mode the HD
 * image of that frame is drawn where they are not 0. */
int screen_draw_pixels_of(resource_id id, int index, const struct graphic_frame *f, const u8 *pixels,
                          int x, int y, int table);

/* Not in the original: the same with a mask (as screen_draw_masked). */
int screen_draw_pixels_masked(const struct graphic_frame *f, const u8 *pixels, int x, int y,
                              resource_id mask_id, int mask_x, int mask_y);

/* sntrm.exe 0x435010 Screen_drawDest: behind the 1 bit mask `mask` drawn
 * at (mask_x, mask_y). A set bit hides the frame. */
int screen_draw_masked(resource_id id, int index, int x, int y,
                       resource_id mask, int mask_x, int mask_y, u32 flags);

/* sntrm.exe 0x4348F0 Screen_addGraphicToQueueCrossFade: blends the frame
 * with frame 0 of `under` (seen through an offset of (under_x, under_y))
 * through table `table`, and writes the result to the screen. */
int screen_draw_crossfade(resource_id id, int index, int x, int y,
                          resource_id under, int under_x, int under_y,
                          int colorkey, int table);

/* Draws the part of a frame from (src_x, src_y) of size w x h at (x, y),
 * for backgrounds larger than the screen. */
void screen_draw_frame_region(resource_id id, int index, int src_x, int src_y,
                              int w, int h, int x, int y);

/* A one pixel line, clipped; for debug views. Not in the original. */
void screen_draw_line(int x0, int y0, int x1, int y1, u8 colour);

/* sntrm.exe 0x436320 Screen_fillRect */
void screen_fill_rect(int x, int y, int w, int h, u8 colour);

/*
 * Translucency tables: 64 KB each, indexed [source << 8 | destination].
 * sntrm.exe 0x433640 Screen_setupTransTables, 0x433700
 * Screen_clearTransTables and 0x433750 Screen_selectTransTable.
 */
void screen_setup_trans_tables(int count, const resource_id *ids);
void screen_clear_trans_tables(void);
int screen_select_trans_table(int index);
int screen_trans_table_count(void);

/*
 * The draw queue (sntrm.exe 0x4300B0 Screen_clearGraphicsInQueue, 0x430140
 * Screen_addGraphicToQueue, 0x4301F0 Screen_addGraphicToQueueMasked,
 * 0x4300F0 Screen_drawGraphicsInQueue). Items are drawn from the highest
 * priority number down to 0, and in the order they were added within one
 * priority, so priority 0 ends up in front.
 */
#define SCREEN_QUEUE_PRIORITIES 4096
#define SCREEN_QUEUE_ITEMS 2048

void screen_queue_clear(void);
/* `table` is 0 for none, or the translucency table + 1. */
void screen_queue_add(resource_id id, int index, int x, int y, u32 flags, int table, int priority);
void screen_queue_add_masked(resource_id id, int index, int x, int y, resource_id mask,
                             int mask_x, int mask_y, u32 flags, int priority);
void screen_queue_draw(void);

/*
 * Palette. `screen_palette_*` take 6 bit palette blocks from the
 * resources and keep a copy of the last one set, to fade from.
 */
void screen_set_palette(const u8 *rgb);   /* 8 bit RGB, 256 entries */
/* Loads the palette of graphic `id`. Returns 0 when it has none. */
int screen_load_palette(resource_id id);

/* sntrm.exe 0x4153F0 Screen_setPaletteGamma: brightens the palette of
 * graphic `id` by `level` (0..), writing 8 bit RGB into `rgb`. */
void screen_palette_gamma(resource_id id, int level, u8 *rgb);
/* The palette of `id` brightened by the gamma setting, when it is on. */
void screen_gamma_level(resource_id id);

/* sntrm.exe 0x432460 Screen_palette_doFade: fades from the current palette
 * to the one of `id` in `steps` steps of `ms` each. The original ran it in
 * a thread; here screen_present advances it. */
void screen_fade_to_palette(resource_id id, int steps, int ms);

/* sntrm.exe 0x4322E0 Screen_paletteFade: fades every entry to the colour
 * of entry `index`, presenting each step. Blocks, as in the original. */
void screen_fade_to_colour(int index, int steps, int ms);

/* Whether a fade started by screen_fade_to_palette is running. */
int screen_fade_running(void);
void screen_fade_stop(void);

/* sntrm.exe 0x4071D0 Screen_makeGreyPalette: the palette of `id` in
 * grey, into `rgb`; screen_grey_palette shows it. */
void screen_grey_of(resource_id id, u8 *rgb);
void screen_grey_palette(resource_id id);

/* Not in the original, for the HD mode (hd.h): while on, what is drawn
 * shows as 2 x 2 blocks of its colours when the HD pack lacks it (text,
 * the cursor), not filtered. */
void screen_hd_block(int on);

/* Translucency table `index` (64 KB), or NULL. */
const u8 *screen_trans_table(int index);

/* Hands the frame (and the palette, if it changed) to the platform: in
 * the HD mode, the HD frame. */
void screen_present(void);

/* Writes the whole output as a binary PPM. Returns 1 on success. */
int screen_write_ppm(const char *path);

#endif /* SAN_SCREEN_H */
