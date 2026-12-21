/*
 * hdpack.c - the HD pack: its entries, a QOI decoder and the cache of
 * decoded images (see hd.h). Not in the original.
 *
 * HD.pak, little endian (docs/hd.md):
 *
 *   0x00  "SANH"
 *   0x04  u32 version (2; 1 is read too)
 *   0x08  u32 entry count
 *   0x0C  u32 scale (2)
 *   0x10  entries, 28 bytes each, sorted by resource id, then frame,
 *         then palette. Version 2 may have several entries for a frame,
 *         one per palette it is shown under (hd.c picks one); version 1
 *         has one:
 *         0x00 u32 resource id
 *         0x04 u32 frame
 *         0x08 u16 width, 0x0A u16 height: the frame's size times the scale
 *         0x0C u32 the palette resource the colours were made with
 *         0x10 u32 flags (bit 0: the image has alpha)
 *         0x14 u32 offset of the image from the file's start
 *         0x18 u32 its size
 *
 * Each image is a QOI file (qoiformat.org), RGB or RGBA.
 *
 * Only the table is read at load; an image is read and decoded when it
 * is first drawn, and kept in a cache of decoded images up to a size,
 * the least recently drawn ones going first.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hd.h"
#include "platform.h"
#include "release.h"

#define PACK_NAME "HD.pak"
#define PACK_MAGIC "SANH"
#define PACK_VERSION 2
#define PACK_VERSION_ONE 1  /* one entry a frame */
#define PACK_SCALE 2
#define HEADER_SIZE 16
#define ENTRY_SIZE 28
#define ENTRY_ID 0x00
#define ENTRY_FRAME 0x04
#define ENTRY_WIDTH 0x08
#define ENTRY_HEIGHT 0x0A
#define ENTRY_PALETTE 0x0C
#define ENTRY_FLAGS 0x10
#define ENTRY_OFFSET 0x14
#define ENTRY_SIZE_FIELD 0x18
#define ENTRY_FLAG_ALPHA 0x1u

/* The cache's size: decoded images take 4 bytes a pixel. */
#ifdef __ANDROID__
#define CACHE_BYTES ((size_t)128 << 20)
#else
#define CACHE_BYTES ((size_t)256 << 20)
#endif

struct entry {
    resource_id id;
    u32 frame;
    int width, height;
    resource_id palette;
    u32 flags;
    u32 offset, size;
    u32 *pixels;        /* decoded, or NULL */
    u32 last_used;      /* hd_pack_tick's count when last drawn */
    int bad;            /* could not be read or decoded */
};

static FILE *s_file;
static struct entry *s_entries;
static int s_count;
static size_t s_cached;     /* bytes of decoded images */
static u32 s_tick = 1;

void hd_pack_free(void)
{
    int i;

    for (i = 0; i < s_count; i++) {
        free(s_entries[i].pixels);
    }
    free(s_entries);
    s_entries = NULL;
    s_count = 0;
    s_cached = 0;
    if (s_file != NULL) {
        fclose(s_file);
        s_file = NULL;
    }
}

int hd_pack_load(void)
{
    const char *path = getenv("SANITARIUM_HD");
    char buf[1024];
    u8 header[HEADER_SIZE];
    u8 *table;
    long file_size;
    u32 n, i, version = 0;

    hd_pack_free();
    if (path == NULL || *path == '\0') {
        /* In the root given or found, else next to the game's files. */
        if (!release_find_addon(PACK_NAME, buf, sizeof(buf))) {
            return 0;
        }
        path = buf;
    }
    s_file = fopen(path, "rb");
    if (s_file == NULL) {
        return 0;
    }
    if (fseek(s_file, 0, SEEK_END) != 0 || (file_size = ftell(s_file)) < HEADER_SIZE
        || fseek(s_file, 0, SEEK_SET) != 0 || fread(header, HEADER_SIZE, 1, s_file) != 1
        || memcmp(header, PACK_MAGIC, 4) != 0
        || ((version = rd_u32(header + 4)) != PACK_VERSION && version != PACK_VERSION_ONE)
        || rd_u32(header + 12) != PACK_SCALE) {
        fprintf(stderr, "%s: not an HD pack (version %d or %d, scale %d), left out\n", path,
                PACK_VERSION_ONE, PACK_VERSION, PACK_SCALE);
        hd_pack_free();
        return 0;
    }
    n = rd_u32(header + 8);
    if (n == 0 || n > (u32)((file_size - HEADER_SIZE) / ENTRY_SIZE)) {
        hd_pack_free();
        return 0;
    }
    table = malloc((size_t)n * ENTRY_SIZE);
    s_entries = calloc(n, sizeof(*s_entries));
    if (table == NULL || s_entries == NULL || fread(table, ENTRY_SIZE, n, s_file) != n) {
        free(table);
        hd_pack_free();
        return 0;
    }
    for (i = 0; i < n; i++) {
        const u8 *e = table + (size_t)i * ENTRY_SIZE;
        struct entry *d = &s_entries[i];

        d->id = rd_u32(e + ENTRY_ID);
        d->frame = rd_u32(e + ENTRY_FRAME);
        d->width = rd_u16(e + ENTRY_WIDTH);
        d->height = rd_u16(e + ENTRY_HEIGHT);
        d->palette = rd_u32(e + ENTRY_PALETTE);
        d->flags = rd_u32(e + ENTRY_FLAGS);
        d->offset = rd_u32(e + ENTRY_OFFSET);
        d->size = rd_u32(e + ENTRY_SIZE_FIELD);
        if ((long)d->offset > file_size || (long)d->size > file_size - (long)d->offset
            || d->width == 0 || d->height == 0) {
            d->bad = 1;
        }
        if (i > 0 && (d->id < d[-1].id || (d->id == d[-1].id && d->frame < d[-1].frame)
                      || (d->id == d[-1].id && d->frame == d[-1].frame
                          && (version == PACK_VERSION_ONE || d->palette <= d[-1].palette)))) {
            fprintf(stderr, "%s: entries not sorted, left out\n", path);
            free(table);
            hd_pack_free();
            return 0;
        }
    }
    free(table);
    s_count = (int)n;
    printf("HD art: %d images from %s\n", s_count, path);
    return s_count;
}

int hd_pack_count(void)
{
    return s_count;
}

static int same_frame(const struct entry *a, const struct entry *b)
{
    return a->id == b->id && a->frame == b->frame;
}

/* The first entry at or after `index` of its frame that can be read, or
 * -1. */
static int readable_from(int index)
{
    int i;

    for (i = index; i < s_count && same_frame(&s_entries[i], &s_entries[index]); i++) {
        if (!s_entries[i].bad) {
            return i;
        }
    }
    return -1;
}

int hd_pack_find(resource_id id, int frame)
{
    int lo = 0, hi = s_count;

    /* The first entry of the frame: the lowest at or past (id, frame). */
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        const struct entry *e = &s_entries[mid];

        if (e->id < id || (e->id == id && e->frame < (u32)frame)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo >= s_count || s_entries[lo].id != id || s_entries[lo].frame != (u32)frame) {
        return -1;
    }
    return readable_from(lo);
}

int hd_pack_next(int entry)
{
    if (entry < 0 || entry + 1 >= s_count || !same_frame(&s_entries[entry + 1], &s_entries[entry])) {
        return -1;
    }
    return readable_from(entry + 1);
}

resource_id hd_pack_palette(int entry)
{
    return s_entries[entry].palette;
}

/* ------------------------------------------------------------------ */
/* QOI                                                                 */

#define QOI_HEADER_SIZE 14
#define QOI_END_SIZE 8
#define QOI_OP_INDEX 0x00
#define QOI_OP_DIFF 0x40
#define QOI_OP_LUMA 0x80
#define QOI_OP_RUN 0xC0
#define QOI_OP_RGB 0xFE
#define QOI_OP_RGBA 0xFF
#define QOI_MASK_2 0xC0

static u32 rd_be32(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

/* Decodes a QOI image of `width` x `height` into `out` as 0xAARRGGBB.
 * Returns 0 when the data is not that image. */
static int qoi_decode(const u8 *data, u32 size, int width, int height, u32 *out)
{
    u8 index[64][4];
    u8 r = 0, g = 0, b = 0, a = 255;
    size_t n = (size_t)width * (size_t)height, i = 0;
    u32 p = QOI_HEADER_SIZE, end;
    int run = 0;

    if (size < QOI_HEADER_SIZE + QOI_END_SIZE || memcmp(data, "qoif", 4) != 0
        || rd_be32(data + 4) != (u32)width || rd_be32(data + 8) != (u32)height
        || (data[12] != 3 && data[12] != 4)) {
        return 0;
    }
    memset(index, 0, sizeof(index));
    end = size - QOI_END_SIZE;
    for (i = 0; i < n; i++) {
        if (run > 0) {
            run--;
        } else if (p < end) {
            u8 op = data[p++];

            if (op == QOI_OP_RGB) {
                if (p + 3 > end) return 0;
                r = data[p];
                g = data[p + 1];
                b = data[p + 2];
                p += 3;
            } else if (op == QOI_OP_RGBA) {
                if (p + 4 > end) return 0;
                r = data[p];
                g = data[p + 1];
                b = data[p + 2];
                a = data[p + 3];
                p += 4;
            } else if ((op & QOI_MASK_2) == QOI_OP_INDEX) {
                r = index[op][0];
                g = index[op][1];
                b = index[op][2];
                a = index[op][3];
            } else if ((op & QOI_MASK_2) == QOI_OP_DIFF) {
                r = (u8)(r + ((op >> 4) & 3) - 2);
                g = (u8)(g + ((op >> 2) & 3) - 2);
                b = (u8)(b + (op & 3) - 2);
            } else if ((op & QOI_MASK_2) == QOI_OP_LUMA) {
                int dg, b2;

                if (p + 1 > end) return 0;
                b2 = data[p++];
                dg = (op & 0x3F) - 32;
                r = (u8)(r + dg - 8 + ((b2 >> 4) & 0x0F));
                g = (u8)(g + dg);
                b = (u8)(b + dg - 8 + (b2 & 0x0F));
            } else {
                run = op & 0x3F;
            }
            {
                int h = (r * 3 + g * 5 + b * 7 + a * 11) % 64;

                index[h][0] = r;
                index[h][1] = g;
                index[h][2] = b;
                index[h][3] = a;
            }
        } else {
            return 0;   /* the data ends before the image */
        }
        out[i] = ((u32)a << 24) | ((u32)r << 16) | ((u32)g << 8) | b;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The cache                                                           */

void hd_pack_tick(void)
{
    s_tick++;
}

/* Frees the least recently drawn images (not those drawn in this tick)
 * until `need` more bytes fit. */
static void make_room(size_t need)
{
    while (s_cached + need > CACHE_BYTES) {
        int i, oldest = -1;

        for (i = 0; i < s_count; i++) {
            const struct entry *e = &s_entries[i];

            if (e->pixels != NULL && e->last_used != s_tick
                && (oldest < 0 || e->last_used < s_entries[oldest].last_used)) {
                oldest = i;
            }
        }
        if (oldest < 0) {
            return;     /* everything is in use: go over the size */
        }
        free(s_entries[oldest].pixels);
        s_entries[oldest].pixels = NULL;
        s_cached -= (size_t)s_entries[oldest].width * (size_t)s_entries[oldest].height * 4;
    }
}

static int decode(struct entry *e)
{
    size_t bytes = (size_t)e->width * (size_t)e->height * 4;
    u8 *data;
    int ok;

    make_room(bytes);
    data = malloc(e->size);
    e->pixels = malloc(bytes);
    if (data == NULL || e->pixels == NULL || fseek(s_file, (long)e->offset, SEEK_SET) != 0
        || fread(data, 1, e->size, s_file) != e->size) {
        ok = 0;
    } else {
        ok = qoi_decode(data, e->size, e->width, e->height, e->pixels);
    }
    free(data);
    if (!ok) {
        fprintf(stderr, "HD art: image %08X frame %u cannot be decoded, left out\n", (unsigned)e->id,
                (unsigned)e->frame);
        free(e->pixels);
        e->pixels = NULL;
        e->bad = 1;
        return 0;
    }
    if (!(e->flags & ENTRY_FLAG_ALPHA)) {
        size_t i, n = (size_t)e->width * (size_t)e->height;

        for (i = 0; i < n; i++) {
            e->pixels[i] |= 0xFF000000u;
        }
    }
    s_cached += bytes;
    return 1;
}

int hd_pack_image(int index, struct hd_image *out)
{
    struct entry *e;

    if (index < 0 || index >= s_count) {
        return 0;
    }
    e = &s_entries[index];
    if (e->bad || (e->pixels == NULL && !decode(e))) {
        return 0;
    }
    e->last_used = s_tick;
    out->width = e->width;
    out->height = e->height;
    out->alpha = (e->flags & ENTRY_FLAG_ALPHA) != 0;
    out->palette = e->palette;
    out->pixels = e->pixels;
    return 1;
}

void hd_pack_size(int index, int *width, int *height)
{
    *width = s_entries[index].width;
    *height = s_entries[index].height;
}

size_t hd_pack_cached_bytes(void)
{
    return s_cached;
}
