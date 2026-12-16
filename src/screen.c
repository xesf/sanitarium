/*
 * screen.c - the 8 bit frame and its palette (see screen.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "screen.h"

struct screen g_screen;

static const struct {
    int width;
    const char *name;
} s_aspects[SCREEN_ASPECT_COUNT] = {
    { 640, "4:3" },
    { 768, "16:10" },
    { 854, "16:9" },
};

int screen_aspect_width(enum screen_aspect aspect)
{
    return s_aspects[aspect].width;
}

const char *screen_aspect_name(enum screen_aspect aspect)
{
    return s_aspects[aspect].name;
}

void screen_init(enum screen_aspect aspect)
{
    memset(&g_screen, 0, sizeof(g_screen));
    g_screen.pitch = SCREEN_MAX_WIDTH;
    g_screen.height = SCREEN_HEIGHT;
    g_screen.pixels = calloc((size_t)SCREEN_MAX_WIDTH * SCREEN_HEIGHT, 1);
    if (g_screen.pixels == NULL) {
        san_fatal("Out of memory for the screen");
    }
    screen_set_aspect(aspect);
}

void screen_shutdown(void)
{
    free(g_screen.pixels);
    g_screen.pixels = NULL;
}

void screen_set_aspect(enum screen_aspect aspect)
{
    if ((int)aspect < 0 || aspect >= SCREEN_ASPECT_COUNT) {
        aspect = SCREEN_ASPECT_4_3;
    }
    g_screen.aspect = aspect;
    g_screen.width = s_aspects[aspect].width;
    g_screen.origin_x = (g_screen.width - SCREEN_BASE_WIDTH) / 2;
    screen_reset_clip();
    memset(g_screen.pixels, 0, (size_t)g_screen.pitch * g_screen.height);
}

void screen_set_palette(const u8 *rgb)
{
    memcpy(g_screen.palette, rgb, sizeof(g_screen.palette));
    g_screen.palette_dirty = 1;
}

int screen_load_palette(resource_id id)
{
    u8 rgb[256 * 3];

    memcpy(rgb, g_screen.palette, sizeof(rgb));
    if (!graphic_palette(id, rgb)) {
        return 0;
    }
    screen_set_palette(rgb);
    return 1;
}

void screen_clear(u8 colour)
{
    int y;

    for (y = 0; y < g_screen.height; y++) {
        memset(g_screen.pixels + (size_t)y * g_screen.pitch, colour, (size_t)g_screen.width);
    }
}

void screen_set_clip(int left, int top, int right, int bottom)
{
    g_screen.clip.left = SAN_MAX(left, 0);
    g_screen.clip.top = SAN_MAX(top, 0);
    g_screen.clip.right = SAN_MIN(right, g_screen.width - 1);
    g_screen.clip.bottom = SAN_MIN(bottom, g_screen.height - 1);
}

void screen_reset_clip(void)
{
    screen_set_clip(0, 0, g_screen.width - 1, g_screen.height - 1);
}

/* Rectangles with exclusive right and bottom, like Win32's RECT. */
struct rect {
    int left, top, right, bottom;
};

/* sntrm.exe 0x432840 Screen_clip. A mirrored source loses its columns on
 * the opposite side. The original clips the top without checking that
 * the rectangle is still not empty; callers test that afterwards. */
static void screen_clip(struct rect *src, struct rect *dst, int flags, const struct screen_clip *clip)
{
    int diff;

    diff = clip->left - dst->left;
    if (diff > 0) {
        dst->left = clip->left;
        if (flags & SCREEN_DRAW_MIRROR) {
            src->right -= diff;
        } else {
            src->left += diff;
        }
    }
    diff = dst->right - clip->right - 1;
    if (diff > 0) {
        dst->right -= diff;
        if (flags & SCREEN_DRAW_MIRROR) {
            src->left += diff;
        } else {
            src->right -= diff;
        }
    }
    diff = clip->top - dst->top;
    if (diff > 0) {
        dst->top = clip->top;
        src->top += diff;
    }
    diff = dst->bottom - clip->bottom - 1;
    if (diff > 0) {
        src->bottom -= diff;
        dst->bottom -= diff;
    }
}

static void blit(const u8 *pixels, int pixels_pitch, struct rect src, struct rect dst, int flags)
{
    int w = src.right - src.left;
    int h = src.bottom - src.top;
    int x, y;

    if (w <= 0 || h <= 0 || dst.right <= dst.left || dst.bottom <= dst.top) {
        return;
    }
    for (y = 0; y < h; y++) {
        const u8 *in = pixels + (size_t)(src.top + y) * pixels_pitch;
        u8 *out = g_screen.pixels + (size_t)(dst.top + y) * g_screen.pitch + dst.left;

        if (flags & SCREEN_DRAW_MIRROR) {
            /* The leftmost output column is the rightmost source column. */
            in += src.right - 1;
            for (x = 0; x < w; x++) {
                u8 c = in[-x];

                if (c != 0 || !(flags & SCREEN_DRAW_COLORKEY)) {
                    out[x] = c;
                }
            }
        } else if (flags & SCREEN_DRAW_COLORKEY) {
            in += src.left;
            for (x = 0; x < w; x++) {
                if (in[x] != 0) {
                    out[x] = in[x];
                }
            }
        } else {
            memcpy(out, in + src.left, (size_t)w);
        }
    }
}

void screen_draw_frame(const struct graphic_frame *frame, int x, int y, int flags)
{
    struct rect src, dst;

    dst.left = x + frame->x;
    dst.top = y + frame->y;
    dst.right = dst.left + frame->width;
    dst.bottom = dst.top + frame->height;
    src.left = 0;
    src.top = 0;
    src.right = frame->width;
    src.bottom = frame->height;
    screen_clip(&src, &dst, flags, &g_screen.clip);
    blit(frame->pixels, frame->width, src, dst, flags);
}

void screen_draw_frame_region(const struct graphic_frame *frame, int src_x, int src_y,
                              int w, int h, int x, int y)
{
    struct rect src, dst;

    /* Keep the region inside the frame first. */
    if (src_x < 0) { x -= src_x; w += src_x; src_x = 0; }
    if (src_y < 0) { y -= src_y; h += src_y; src_y = 0; }
    w = SAN_MIN(w, frame->width - src_x);
    h = SAN_MIN(h, frame->height - src_y);
    if (w <= 0 || h <= 0) {
        return;
    }
    src.left = src_x;
    src.top = src_y;
    src.right = src_x + w;
    src.bottom = src_y + h;
    dst.left = x;
    dst.top = y;
    dst.right = x + w;
    dst.bottom = y + h;
    screen_clip(&src, &dst, 0, &g_screen.clip);
    blit(frame->pixels, frame->width, src, dst, 0);
}

void screen_fill_rect(int x, int y, int w, int h, u8 colour)
{
    int x0 = SAN_MAX(x, g_screen.clip.left);
    int y0 = SAN_MAX(y, g_screen.clip.top);
    int x1 = SAN_MIN(x + w - 1, g_screen.clip.right);
    int y1 = SAN_MIN(y + h - 1, g_screen.clip.bottom);
    int row;

    for (row = y0; row <= y1 && x1 >= x0; row++) {
        memset(g_screen.pixels + (size_t)row * g_screen.pitch + x0, colour, (size_t)(x1 - x0 + 1));
    }
}

void screen_present(void)
{
    static int presented_width;

    if (presented_width != g_screen.width) {
        platform_video_set_mode(g_screen.width, g_screen.height);
        presented_width = g_screen.width;
    }
    if (g_screen.palette_dirty) {
        platform_video_set_palette(g_screen.palette);
        g_screen.palette_dirty = 0;
    }
    platform_video_present(g_screen.pixels, g_screen.pitch);
}

int screen_write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int x, y;

    if (f == NULL) {
        return 0;
    }
    fprintf(f, "P6\n%d %d\n255\n", g_screen.width, g_screen.height);
    for (y = 0; y < g_screen.height; y++) {
        const u8 *row = g_screen.pixels + (size_t)y * g_screen.pitch;

        for (x = 0; x < g_screen.width; x++) {
            fwrite(&g_screen.palette[3 * row[x]], 3, 1, f);
        }
    }
    return fclose(f) == 0;
}
