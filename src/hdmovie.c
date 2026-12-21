/*
 * hdmovie.c - the HD movies: data/HDMovies/MOVnnn.hdm, the frames of a
 * movie as JPEG at twice the size the player sees (see hd.h). Not in the
 * original.
 *
 * MOVnnn.hdm, little endian (docs/hd.md, made by tools/hd_movies.py):
 *
 *   0x00  "SANM"
 *   0x04  u32 version (1)
 *   0x08  u16 width, 0x0A u16 height (1280 x 640 for the game's movies)
 *   0x0C  u32 frame count, the SMK's
 *   0x10  u32 microseconds a frame, the SMK's
 *   0x14  u32 the movie's number
 *   0x18  u32 flags (0), 0x1C u32 reserved
 *   0x20  the index, 8 bytes a frame: u32 offset from the file's start,
 *         u32 size; frames that repeat share an offset
 *   then one baseline JPEG a distinct frame.
 *
 * Only the header and the index are read at open; each frame is read and
 * decoded when it is shown.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hd.h"
#include "jpeg.h"
#include "platform.h"
#include "release.h"

#define HDM_HEADER 0x20
#define HDM_VERSION 1
#define HDM_WIDTH 0x08
#define HDM_HEIGHT 0x0A
#define HDM_COUNT 0x0C
#define HDM_FRAME_US 0x10
#define HDM_NUMBER 0x14
#define HDM_ENTRY 8         /* an index entry */
#define HDM_FRAMES_MAX 100000

struct hd_movie {
    FILE *f;
    int width, height, count;
    u32 frame_us;
    u8 *index;              /* count entries of HDM_ENTRY bytes */
    long file_size;
    u8 *data;               /* the JPEG read last */
    size_t data_size;
    struct jpeg_image img;
    u32 decoded;            /* the offset of the frame in img, 0: none */
};

struct hd_movie *hd_movie_open(int number)
{
    char name[32], path[1024];
    u8 head[HDM_HEADER];
    struct hd_movie *m;
    int i;

    snprintf(name, sizeof(name), "HDMovies/MOV%03d.hdm", number);
    if (!release_find_addon(name, path, sizeof(path))) {
        return NULL;
    }
    m = calloc(1, sizeof(*m));
    if (m == NULL || (m->f = fopen(path, "rb")) == NULL) {
        free(m);
        return NULL;
    }
    if (fread(head, sizeof(head), 1, m->f) != 1 || memcmp(head, "SANM", 4) != 0
        || rd_u32(head + 4) != HDM_VERSION || rd_u32(head + HDM_NUMBER) != (u32)number) {
        san_log("%s: not an HD movie of version %d\n", path, HDM_VERSION);
        hd_movie_close(m);
        return NULL;
    }
    m->width = rd_u16(head + HDM_WIDTH);
    m->height = rd_u16(head + HDM_HEIGHT);
    m->count = (int)SAN_MIN(rd_u32(head + HDM_COUNT), (u32)HDM_FRAMES_MAX);
    m->frame_us = rd_u32(head + HDM_FRAME_US);
    fseek(m->f, 0, SEEK_END);
    m->file_size = ftell(m->f);
    m->index = malloc((size_t)m->count * HDM_ENTRY + 1);
    if (m->width == 0 || m->height == 0 || m->count == 0 || m->index == NULL
        || fseek(m->f, HDM_HEADER, SEEK_SET) != 0
        || fread(m->index, HDM_ENTRY, (size_t)m->count, m->f) != (size_t)m->count) {
        san_log("%s: damaged\n", path);
        hd_movie_close(m);
        return NULL;
    }
    for (i = 0; i < m->count; i++) {
        u32 off = rd_u32(m->index + HDM_ENTRY * i), size = rd_u32(m->index + HDM_ENTRY * i + 4);

        if (off < HDM_HEADER || size == 0 || (long)off > m->file_size
            || (long)size > m->file_size - (long)off) {
            san_log("%s: frame %d is outside the file\n", path, i);
            hd_movie_close(m);
            return NULL;
        }
    }
    san_log("HD movie %d: %d frames of %d x %d\n", number, m->count, m->width, m->height);
    return m;
}

void hd_movie_close(struct hd_movie *m)
{
    if (m == NULL) {
        return;
    }
    if (m->f != NULL) {
        fclose(m->f);
    }
    free(m->index);
    free(m->data);
    jpeg_image_free(&m->img);
    free(m);
}

int hd_movie_frame_count(const struct hd_movie *m)
{
    return m->count;
}

const u32 *hd_movie_frame(struct hd_movie *m, int frame, int *width, int *height)
{
    u32 off, size;

    if (frame < 0 || frame >= m->count) {
        return NULL;
    }
    off = rd_u32(m->index + HDM_ENTRY * frame);
    size = rd_u32(m->index + HDM_ENTRY * frame + 4);
    if (off != m->decoded) {
        if (size > m->data_size) {
            free(m->data);
            m->data = malloc(size);
            m->data_size = m->data != NULL ? size : 0;
            if (m->data == NULL) {
                return NULL;
            }
        }
        m->decoded = 0;
        if (fseek(m->f, (long)off, SEEK_SET) != 0 || fread(m->data, 1, size, m->f) != size
            || !jpeg_decode(m->data, size, &m->img) || m->img.width != m->width
            || m->img.height != m->height) {
            return NULL;
        }
        m->decoded = off;
    }
    *width = m->img.width;
    *height = m->img.height;
    return m->img.pixels;
}
