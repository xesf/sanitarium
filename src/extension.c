/*
 * extension.c - extension art (see extension.h). Not in the original.
 *
 * Extension.pak, little-endian:
 *
 *   0x00  "SANX"
 *   0x04  u32 version (1 or 2)
 *   0x08  u32 entry count
 *   0x0C  entries, 20 bytes each:
 *         0x00 u32 resource id of the image
 *         0x04 u32 frame
 *         0x08 u16 height
 *         0x0A u16 left strip width
 *         0x0C u16 right strip width
 *         0x0E u8  left inset, 0x0F u8 right inset: columns inside the
 *                  image at that side that the pack repaints (version 2;
 *                  both 0 in version 1)
 *         0x10 u32 offset of the pixels from the file's start
 *
 * The pixels: the left side's rows (the left strip, then the left
 * inset: left strip width + left inset bytes a row), then the right
 * side's rows (the right inset, then the right strip), one byte a pixel, colour
 * indices into the palette the image is shown with.
 *
 * The inset is new art drawn over the image's own outer columns, in the
 * wide views only (the 4:3 view never draws a pack), for a picture
 * whose sides fade out (a vignette) and would otherwise leave a dark
 * band between the picture and its strips. It is repainted, never a copy
 * of the original's pixels.
 *
 * An entry can also be a sprite's: a frame drawn against the 4:3
 * view's left or right edge, its art cut there (the VCR's black cable,
 * the monitor's lit screen). Its height is the frame's, its strips can
 * be narrower than the background's, its insets are 0, and its colour 0
 * is see-through when the sprite is drawn with its colour key. The
 * engine draws them beside the frame each time it draws the frame, in
 * the wide views only (screen.c), so they keep the sprite's place in
 * the draw order. An animated sprite has an entry a frame.
 *
 * After the last strip, the record of how the strips were made: "NOTE",
 * a u32 length, then that many bytes of UTF-8 text, a line an image.
 * The engine does not read it (tools/extension_pack.py list shows it).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "extension.h"
#include "platform.h"
#include "release.h"
#include "sanitarium.h"
#include "screen.h"

#define PACK_NAME "Extension.pak"
#define HEADER_SIZE 12
#define ENTRY_SIZE 20
#define VERSION_STRIPS 1    /* strips only */
#define VERSION_INSET 2     /* strips and insets */

static u8 *s_data;
static u32 s_size, s_count;

void extension_free(void)
{
    free(s_data);
    s_data = NULL;
    s_size = s_count = 0;
}

static u8 *read_file(const char *path, u32 *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    u8 *d;

    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    d = malloc((size_t)n);
    if (d != NULL && fread(d, 1, (size_t)n, f) != (size_t)n) {
        free(d);
        d = NULL;
    }
    fclose(f);
    *size = (u32)n;
    return d;
}

/* Every entry's pixels inside the file. */
static int valid(const u8 *d, u32 size)
{
    u32 n, i;

    if (size < HEADER_SIZE || memcmp(d, "SANX", 4) != 0
        || (rd_u32(d + 4) != VERSION_STRIPS && rd_u32(d + 4) != VERSION_INSET)) {
        return 0;
    }
    n = rd_u32(d + 8);
    if (n > (size - HEADER_SIZE) / ENTRY_SIZE) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const u8 *e = d + HEADER_SIZE + ENTRY_SIZE * i;
        u32 insets = (u32)e[14] + e[15];
        u32 h = rd_u16(e + 8), bytes = h * ((u32)rd_u16(e + 10) + rd_u16(e + 12) + insets);
        u32 at = rd_u32(e + 16);

        if (at > size || bytes > size - at || (insets != 0 && rd_u32(d + 4) != VERSION_INSET)) {
            return 0;
        }
    }
    return 1;
}

int extension_load(void)
{
    const char *path = getenv("SANITARIUM_EXTENSION");
    char buf[1024];

    extension_free();
    if (path == NULL || *path == '\0') {
        /* In the root given or found, else next to the game's files. */
        if (!release_find_addon(PACK_NAME, buf, sizeof(buf))) {
            return 0;
        }
        path = buf;
    }
    s_data = read_file(path, &s_size);
    if (s_data == NULL) {
        return 0;
    }
    if (!valid(s_data, s_size)) {
        fprintf(stderr, "%s: not an extension pack (version 1 or 2), left out\n", path);
        extension_free();
        return 0;
    }
    s_count = rd_u32(s_data + 8);
    printf("extension art: %u images from %s\n", (unsigned)s_count, path);
    return (int)s_count;
}

static void draw_strip(const u8 *src, int w, int h, int x, int y)
{
    int row;

    for (row = 0; row < h; row++) {
        int from = SAN_MAX(0, -x), to = SAN_MIN(w, g_screen.width - x), sy = y + row;

        if (sy < 0 || sy >= g_screen.height || from >= to) {
            continue;
        }
        memcpy(g_screen.pixels + (size_t)sy * (size_t)g_screen.pitch + x + from, src + (size_t)row * w + from,
               (size_t)(to - from));
    }
}

static const u8 *entry_of(resource_id id, int frame)
{
    u32 i;

    for (i = 0; i < s_count; i++) {
        const u8 *e = s_data + HEADER_SIZE + ENTRY_SIZE * i;

        if (rd_u32(e) == id && rd_u32(e + 4) == (u32)frame) {
            return e;
        }
    }
    return NULL;
}

int extension_strips(resource_id id, int frame, struct extension_strips *s)
{
    const u8 *e = entry_of(id, frame);

    if (e == NULL) {
        return 0;
    }
    s->height = rd_u16(e + 8);
    s->left_inset = e[14];
    s->right_inset = e[15];
    s->left_width = rd_u16(e + 10) + s->left_inset;
    s->right_width = rd_u16(e + 12) + s->right_inset;
    s->left = s_data + rd_u32(e + 16);
    s->right = s->left + (size_t)s->left_width * (size_t)s->height;
    return 1;
}

int extension_has(resource_id id, int frame)
{
    return entry_of(id, frame) != NULL;
}

int extension_draw(resource_id id, int frame, int x, int y, int width)
{
    const u8 *e = entry_of(id, frame);
    int h, lw, rw, li, ri;
    const u8 *px;

    if (e == NULL) {
        return 0;
    }
    h = rd_u16(e + 8);
    lw = rd_u16(e + 10);
    rw = rd_u16(e + 12);
    li = e[14];
    ri = e[15];
    px = s_data + rd_u32(e + 16);
    if (li + ri > width) {
        return 0;   /* insets wider than the image: not this image */
    }
    draw_strip(px, lw + li, h, x - lw, y);
    draw_strip(px + (size_t)(lw + li) * h, ri + rw, h, x + width - ri, y);
    return 1;
}
