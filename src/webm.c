/*
 * webm.c - a WebM (Matroska) reader (webm.h). Not in the original.
 *
 * Written from the EBML (RFC 8794) and Matroska (RFC 9559) element
 * descriptions. An element is an ID (a variable size integer, its marker
 * bit kept, 1 to 4 bytes), a size (a variable size integer, 1 to 8
 * bytes, all ones for "unknown"), then its data. Integers are big
 * endian.
 *
 * The header elements (EBML, Info, Tracks) are read whole into memory
 * and parsed there; the Clusters are read one child at a time, so that a
 * Cluster of unknown size ends where the next top level element starts.
 */

#include "webm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Element IDs */
#define ID_EBML                 0x1A45DFA3u
#define ID_DOCTYPE              0x4282u
#define ID_SEGMENT              0x18538067u
#define ID_INFO                 0x1549A966u
#define ID_TIMECODE_SCALE       0x2AD7B1u
#define ID_DURATION             0x4489u
#define ID_TRACKS               0x1654AE6Bu
#define ID_TRACK_ENTRY          0xAEu
#define ID_TRACK_NUMBER         0xD7u
#define ID_TRACK_TYPE           0x83u
#define ID_CODEC_ID             0x86u
#define ID_DEFAULT_DURATION     0x23E383u
#define ID_CONTENT_ENCODINGS    0x6D80u
#define ID_VIDEO                0xE0u
#define ID_PIXEL_WIDTH          0xB0u
#define ID_PIXEL_HEIGHT         0xBAu
#define ID_CLUSTER              0x1F43B675u
#define ID_TIMECODE             0xE7u
#define ID_SIMPLE_BLOCK         0xA3u
#define ID_BLOCK_GROUP          0xA0u
#define ID_BLOCK                0xA1u
#define ID_REFERENCE_BLOCK      0xFBu

#define TRACK_TYPE_VIDEO 1
#define DEFAULT_TIMECODE_SCALE 1000000u    /* 1 ms */

/* Block flags */
#define BLOCK_KEY       0x80u   /* SimpleBlock only */
#define BLOCK_LACING    0x06u
#define LACING_XIPH     1
#define LACING_FIXED    2
#define LACING_EBML     3

#define HEADER_MAX (1u << 20)       /* Info, Tracks: read whole */
#define BLOCK_MAX (64u << 20)       /* a block's data */
#define LACE_MAX 256
#define UNKNOWN_SIZE (~(u64)0)

struct webm {
    FILE *f;
    long long file_size, pos, segment_end;
    u64 timecode_scale;
    u64 track;                  /* the video track's number */
    long long cluster_time;
    struct webm_info info;
    u8 *buf;
    size_t buf_size;
    /* The frames of the block read last (several when laced). */
    const u8 *lace_data;
    size_t lace_sizes[LACE_MAX];
    int lace_count, lace_at, lace_key;
    int64_t lace_time;
};

/* ------------------------------------------------------------------ */
/* Integers from memory, bounds checked                                */

/* A variable size integer at *p (before end), its marker bit removed
 * unless `keep`. Returns its length, 0 when it does not fit or is not
 * one. All value bits set (unknown) gives UNKNOWN_SIZE. */
static int mem_vint(const u8 **p, const u8 *end, int keep, u64 *value)
{
    const u8 *s = *p;
    int len = 1, i;
    u64 v;

    if (s >= end || s[0] == 0) {
        return 0;
    }
    while (!(s[0] & (0x80 >> (len - 1)))) {
        len++;
    }
    if (end - s < len) {
        return 0;
    }
    v = keep ? s[0] : (u64)(s[0] & (0xFF >> len));
    for (i = 1; i < len; i++) {
        v = (v << 8) | s[i];
    }
    if (!keep && v == ((u64)1 << (7 * len)) - 1) {
        v = UNKNOWN_SIZE;
    }
    *p = s + len;
    *value = v;
    return len;
}

static u64 mem_uint(const u8 *p, u64 size)
{
    u64 v = 0, i;

    for (i = 0; i < size && i < 8; i++) {
        v = (v << 8) | p[i];
    }
    return v;
}

static double mem_float(const u8 *p, u64 size)
{
    if (size == 4) {
        u32 bits = (u32)mem_uint(p, 4);
        float f;

        memcpy(&f, &bits, sizeof(f));
        return f;
    }
    if (size == 8) {
        u64 bits = mem_uint(p, 8);
        double d;

        memcpy(&d, &bits, sizeof(d));
        return d;
    }
    return 0;
}

/* The next child of a buffer: *p moves past it. Returns 0 at the end or
 * when it does not fit. */
static int mem_element(const u8 **p, const u8 *end, u32 *id, const u8 **data, u64 *size)
{
    u64 v;
    int len = mem_vint(p, end, 1, &v);

    if (len == 0 || len > 4) {
        return 0;
    }
    *id = (u32)v;
    if (!mem_vint(p, end, 0, size) || *size == UNKNOWN_SIZE || *size > (u64)(end - *p)) {
        return 0;
    }
    *data = *p;
    *p += *size;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The file                                                            */

static int file_vint(struct webm *w, int keep, u64 *value, int max_len)
{
    u8 b[8];
    const u8 *p = b;
    int c = getc(w->f), len = 1, i;

    if (c == EOF || c == 0) {
        return 0;
    }
    b[0] = (u8)c;
    while (!(b[0] & (0x80 >> (len - 1)))) {
        len++;
    }
    if (len > max_len) {
        return 0;
    }
    for (i = 1; i < len; i++) {
        if ((c = getc(w->f)) == EOF) {
            return 0;
        }
        b[i] = (u8)c;
    }
    w->pos += len;
    return mem_vint(&p, b + len, keep, value) == len;
}

/* An element's header at the file's position, which must be before
 * `end`; its data must end there too, unless its size is unknown. */
static int file_element(struct webm *w, long long end, u32 *id, u64 *size)
{
    u64 v;

    if (w->pos >= end || !file_vint(w, 1, &v, 4)) {
        return 0;
    }
    *id = (u32)v;
    if (!file_vint(w, 0, size, 8)) {
        return 0;
    }
    return *size == UNKNOWN_SIZE || *size <= (u64)(end - w->pos);
}

static int file_skip(struct webm *w, u64 size)
{
    if (size == UNKNOWN_SIZE || fseek(w->f, (long)size, SEEK_CUR) != 0) {
        return 0;
    }
    w->pos += (long long)size;
    return 1;
}

static int file_read(struct webm *w, u64 size, u64 max)
{
    if (size == UNKNOWN_SIZE || size > max) {
        return 0;
    }
    if (size > w->buf_size) {
        u8 *b = realloc(w->buf, (size_t)size);

        if (b == NULL) {
            return 0;
        }
        w->buf = b;
        w->buf_size = (size_t)size;
    }
    if (size > 0 && fread(w->buf, 1, (size_t)size, w->f) != size) {
        return 0;
    }
    w->pos += (long long)size;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The header                                                          */

static int read_ebml_header(struct webm *w, u64 size)
{
    const u8 *p, *end, *data;
    u64 n;
    u32 id;

    if (!file_read(w, size, HEADER_MAX)) {
        return 0;
    }
    p = w->buf;
    end = w->buf + size;
    while (mem_element(&p, end, &id, &data, &n)) {
        if (id == ID_DOCTYPE) {
            if (!(n == 4 && memcmp(data, "webm", 4) == 0) && !(n == 8 && memcmp(data, "matroska", 8) == 0)) {
                return 0;
            }
        }
    }
    return 1;
}

static void read_info(struct webm *w, const u8 *p, const u8 *end)
{
    const u8 *data;
    u64 n;
    u32 id;

    while (mem_element(&p, end, &id, &data, &n)) {
        if (id == ID_TIMECODE_SCALE && n > 0) {
            w->timecode_scale = mem_uint(data, n);
        } else if (id == ID_DURATION) {
            w->info.duration_ms = mem_float(data, n);
        }
    }
}

/* A TrackEntry: kept when it is the first video track, not encoded. */
static void read_track(struct webm *w, const u8 *p, const u8 *end)
{
    struct webm_info info;
    const u8 *data;
    u64 n, number = 0, type = 0;
    u32 id;
    int encoded = 0;

    memset(&info, 0, sizeof(info));
    while (mem_element(&p, end, &id, &data, &n)) {
        switch (id) {
        case ID_TRACK_NUMBER:
            number = mem_uint(data, n);
            break;
        case ID_TRACK_TYPE:
            type = mem_uint(data, n);
            break;
        case ID_CODEC_ID:
            memcpy(info.codec, data, (size_t)SAN_MIN(n, sizeof(info.codec) - 1));
            break;
        case ID_DEFAULT_DURATION:
            info.frame_ns = mem_uint(data, n);
            break;
        case ID_CONTENT_ENCODINGS:
            encoded = 1;        /* compressed or encrypted: not read */
            break;
        case ID_VIDEO: {
            const u8 *q = data, *vd;
            u64 vn;
            u32 vid;

            while (mem_element(&q, data + n, &vid, &vd, &vn)) {
                if (vid == ID_PIXEL_WIDTH) {
                    info.width = (int)mem_uint(vd, vn);
                } else if (vid == ID_PIXEL_HEIGHT) {
                    info.height = (int)mem_uint(vd, vn);
                }
            }
            break;
        }
        default:
            break;
        }
    }
    if (type == TRACK_TYPE_VIDEO && number != 0 && !encoded && w->track == 0) {
        w->track = number;
        info.duration_ms = w->info.duration_ms;
        w->info = info;
    }
}

static void read_tracks(struct webm *w, const u8 *p, const u8 *end)
{
    const u8 *data;
    u64 n;
    u32 id;

    while (mem_element(&p, end, &id, &data, &n)) {
        if (id == ID_TRACK_ENTRY) {
            read_track(w, data, data + n);
        }
    }
}

struct webm *webm_open(const char *path)
{
    struct webm *w = calloc(1, sizeof(*w));
    u64 size;
    u32 id;
    double duration;

    if (w == NULL || (w->f = fopen(path, "rb")) == NULL) {
        free(w);
        return NULL;
    }
    w->timecode_scale = DEFAULT_TIMECODE_SCALE;
    if (fseek(w->f, 0, SEEK_END) != 0 || (w->file_size = ftell(w->f)) <= 0 || fseek(w->f, 0, SEEK_SET) != 0) {
        webm_close(w);
        return NULL;
    }
    if (!file_element(w, w->file_size, &id, &size) || id != ID_EBML || !read_ebml_header(w, size)
        || !file_element(w, w->file_size, &id, &size) || id != ID_SEGMENT) {
        webm_close(w);
        return NULL;
    }
    w->segment_end = size == UNKNOWN_SIZE ? w->file_size : w->pos + (long long)size;
    /* Up to the first Cluster, whose header is read again by webm_next. */
    for (;;) {
        long long at = w->pos;

        if (!file_element(w, w->segment_end, &id, &size)) {
            webm_close(w);
            return NULL;
        }
        if (id == ID_CLUSTER) {
            if (fseek(w->f, (long)at, SEEK_SET) != 0) {
                webm_close(w);
                return NULL;
            }
            w->pos = at;
            break;
        }
        if (id == ID_INFO || id == ID_TRACKS) {
            if (!file_read(w, size, HEADER_MAX)) {
                webm_close(w);
                return NULL;
            }
            if (id == ID_INFO) {
                read_info(w, w->buf, w->buf + size);
            } else {
                read_tracks(w, w->buf, w->buf + size);
            }
        } else if (!file_skip(w, size)) {
            webm_close(w);
            return NULL;
        }
    }
    if (w->track == 0) {
        webm_close(w);
        return NULL;
    }
    /* Duration counts in timecodes. */
    duration = w->info.duration_ms;
    w->info.duration_ms = duration * (double)w->timecode_scale / 1e6;
    return w;
}

void webm_close(struct webm *w)
{
    if (w != NULL) {
        if (w->f != NULL) {
            fclose(w->f);
        }
        free(w->buf);
        free(w);
    }
}

const struct webm_info *webm_info(const struct webm *w)
{
    return &w->info;
}

/* ------------------------------------------------------------------ */
/* Blocks                                                              */

/* A Block's header and lacing: its frames are queued. Returns 0 when it
 * is damaged; a block of another track queues nothing. */
static int read_block(struct webm *w, const u8 *p, const u8 *end, int key)
{
    u64 track;
    int flags, lacing, count, i;
    s16 time;
    size_t total = 0;

    if (!mem_vint(&p, end, 0, &track) || end - p < 3) {
        return 0;
    }
    if (track != w->track) {
        return 1;
    }
    time = (s16)((p[0] << 8) | p[1]);
    flags = p[2];
    p += 3;
    if (key < 0) {
        key = (flags & BLOCK_KEY) != 0;
    }
    lacing = (flags & BLOCK_LACING) >> 1;
    count = 1;
    if (lacing != 0) {
        if (p >= end) {
            return 0;
        }
        count = *p++ + 1;
    }
    if (count > LACE_MAX) {
        return 0;
    }
    switch (lacing) {
    case LACING_XIPH:
        for (i = 0; i < count - 1; i++) {
            size_t n = 0;

            do {
                if (p >= end) {
                    return 0;
                }
                n += *p;
            } while (*p++ == 255);
            w->lace_sizes[i] = n;
            total += n;
        }
        break;
    case LACING_EBML:
        for (i = 0; i < count - 1; i++) {
            u64 v;
            int len = mem_vint(&p, end, 0, &v);

            if (len == 0 || v == UNKNOWN_SIZE) {
                return 0;
            }
            if (i == 0) {
                w->lace_sizes[0] = (size_t)v;
            } else {
                /* A signed difference from the size before. */
                long long delta = (long long)v - (((long long)1 << (7 * len - 1)) - 1);
                long long n = (long long)w->lace_sizes[i - 1] + delta;

                if (n < 0) {
                    return 0;
                }
                w->lace_sizes[i] = (size_t)n;
            }
            total += w->lace_sizes[i];
        }
        break;
    case LACING_FIXED:
        for (i = 0; i < count - 1; i++) {
            w->lace_sizes[i] = (size_t)(end - p) / (size_t)count;
            total += w->lace_sizes[i];
        }
        break;
    default:
        break;
    }
    if (total > (size_t)(end - p)) {
        return 0;
    }
    w->lace_sizes[count - 1] = (size_t)(end - p) - total;
    w->lace_data = p;
    w->lace_count = count;
    w->lace_at = 0;
    w->lace_key = key;
    w->lace_time = ((int64_t)w->cluster_time + time) * (int64_t)w->timecode_scale;
    return 1;
}

/* A BlockGroup: its Block, a key frame without a ReferenceBlock. */
static int read_block_group(struct webm *w, const u8 *p, const u8 *end)
{
    const u8 *data, *block = NULL, *block_end = NULL;
    u64 n;
    u32 id;
    int key = 1;

    while (mem_element(&p, end, &id, &data, &n)) {
        if (id == ID_BLOCK) {
            block = data;
            block_end = data + n;
        } else if (id == ID_REFERENCE_BLOCK) {
            key = 0;
        }
    }
    return block == NULL || read_block(w, block, block_end, key);
}

int webm_next(struct webm *w, const u8 **data, size_t *size, int64_t *time_ns, int *key)
{
    while (w->lace_at >= w->lace_count) {
        u64 n;
        u32 id;

        w->lace_count = w->lace_at = 0;
        if (!file_element(w, w->segment_end, &id, &n)) {
            return 0;
        }
        switch (id) {
        case ID_CLUSTER:
            /* Entered: its children follow. */
            break;
        case ID_TIMECODE:
            if (!file_read(w, n, 8)) {
                return 0;
            }
            w->cluster_time = (long long)mem_uint(w->buf, n);
            break;
        case ID_SIMPLE_BLOCK:
            if (!file_read(w, n, BLOCK_MAX) || !read_block(w, w->buf, w->buf + n, -1)) {
                return 0;
            }
            break;
        case ID_BLOCK_GROUP:
            if (!file_read(w, n, BLOCK_MAX) || !read_block_group(w, w->buf, w->buf + n)) {
                return 0;
            }
            break;
        default:
            if (!file_skip(w, n)) {
                return 0;
            }
            break;
        }
    }
    {
        size_t at = 0;
        int i;

        for (i = 0; i < w->lace_at; i++) {
            at += w->lace_sizes[i];
        }
        *data = w->lace_data + at;
        *size = w->lace_sizes[w->lace_at];
        *time_ns = w->lace_time + (int64_t)w->lace_at * (int64_t)w->info.frame_ns;
        *key = w->lace_key;
        w->lace_at++;
    }
    return 1;
}
