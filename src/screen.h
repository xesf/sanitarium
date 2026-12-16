/*
 * screen.h - the 8 bit frame the game draws into, and its palette.
 *
 * The original runs at 640 x 480 in 256 colours through DirectDraw. The
 * frame here is always 480 lines high, but its width follows the aspect
 * mode, which can change at any time:
 *
 *   4:3    640 x 480   the original
 *   16:10  768 x 480
 *   16:9   854 x 480
 *
 * Scrolling scenes show more of their background in the wider modes.
 * Screens drawn for exactly 640 x 480 (menus, encounters, puzzles, the
 * last chapter) are drawn at `origin_x`, centred, with extension art or
 * black on both sides (see docs/widescreen.md).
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
    u8 *pixels;
    int width, height, pitch;
    int origin_x;       /* left edge of the centred 640 wide area */
    enum screen_aspect aspect;
    struct screen_clip clip;
    u8 palette[256 * 3];
    int palette_dirty;
};

extern struct screen g_screen;

void screen_init(enum screen_aspect aspect);
void screen_shutdown(void);

/* Changes the frame width; the content must be drawn again. */
void screen_set_aspect(enum screen_aspect aspect);
const char *screen_aspect_name(enum screen_aspect aspect);
int screen_aspect_width(enum screen_aspect aspect);

void screen_set_palette(const u8 *rgb);
/* Loads the palette of graphic `id`. Returns 0 when it has none. */
int screen_load_palette(resource_id id);

void screen_clear(u8 colour);
void screen_set_clip(int left, int top, int right, int bottom);
void screen_reset_clip(void);

enum {
    SCREEN_DRAW_MIRROR = 2,     /* the original's DDBLTFX_MIRRORLEFTRIGHT */
    SCREEN_DRAW_COLORKEY = 0x100 /* skip pixels of colour 0 */
};

/* Draws a frame with its top left corner at (x + frame->x, y + frame->y).
 * The core of Screen_drawCore (sntrm.exe 0x434C00) without the masked path. */
void screen_draw_frame(const struct graphic_frame *frame, int x, int y, int flags);

/* Draws the part of a frame from (src_x, src_y) of size w x h at (x, y),
 * for backgrounds larger than the screen. */
void screen_draw_frame_region(const struct graphic_frame *frame, int src_x, int src_y,
                              int w, int h, int x, int y);

void screen_fill_rect(int x, int y, int w, int h, u8 colour);

/* Hands the frame (and the palette, if it changed) to the platform. */
void screen_present(void);

/* Writes the frame as a binary PPM. Returns 1 on success. */
int screen_write_ppm(const char *path);

#endif /* SAN_SCREEN_H */
