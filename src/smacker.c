/*
 * smacker.c - a Smacker 2 video decoder (smacker.h).
 *
 * The layout, all little endian:
 *   0x00  "SMK2"
 *   0x04  u32 width, u32 height, u32 frames
 *   0x10  s32 frame rate: > 0 ms a frame, < 0 in 10 us units, 0: 10 fps
 *   0x14  u32 flags: 1 an extra ring frame, 2 interlaced, 4 doubled
 *   0x18  u32 largest sound chunk per track [7]
 *   0x34  u32 size of the trees
 *   0x38  u32 sizes of the four trees once built: block maps, block
 *         colours, full blocks, block kinds
 *   0x48  u32 sound per track [7]: bit 31 compressed, 30 present, 29 16
 *         bit, 28 stereo, bits 0..23 the rate
 *   0x64  u32 unused
 *   0x68  u32 size of each frame [frames]; bit 0: a key frame
 *         u8 kind of each frame [frames]: bit 0 a palette, bit n + 1
 *         sound for track n
 *         the trees, then the frames.
 *
 * Bits are read from the low bit of each byte up. A tree of 8 bit values
 * is: 1 a node (then its 0 side, then its 1 side), 0 a leaf (then 8 bits).
 * A "big" tree of 16 bit values comes with two such trees for its low and
 * high bytes and three escape values; the leaves holding the escapes act
 * as a cache of the three values decoded last, cleared on each frame.
 */

#include "smacker.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TREE_MAX_DEPTH = 64 };

struct bits {
    const u8 *p;
    u32 size;       /* in bytes */
    u32 at;         /* in bits */
    int error;
};

static int bit(struct bits *b)
{
    int v;

    if (b->at >= 8 * b->size) {
        b->error = 1;
        return 0;
    }
    v = (b->p[b->at >> 3] >> (b->at & 7)) & 1;
    b->at++;
    return v;
}

static u32 bits_get(struct bits *b, int n)
{
    u32 v = 0;
    int i;

    for (i = 0; i < n; i++) {
        v |= (u32)bit(b) << i;
    }
    return v;
}

/* A tree as an array of nodes: a node's children, or a leaf's value. */
struct node {
    s32 zero, one;      /* children; -1 on a leaf */
    s32 value;
};

struct tree {
    struct node *nodes;
    int count, size;
    int last[3];        /* the escape leaves (big trees) */
};

static int tree_add(struct tree *t)
{
    if (t->count >= t->size) {
        int size = t->size ? 2 * t->size : 64;
        struct node *n = realloc(t->nodes, sizeof(*n) * (size_t)size);

        if (n == NULL) {
            return -1;
        }
        t->nodes = n;
        t->size = size;
    }
    t->nodes[t->count].zero = t->nodes[t->count].one = -1;
    t->nodes[t->count].value = 0;
    return t->count++;
}

static void tree_free(struct tree *t)
{
    free(t->nodes);
    memset(t, 0, sizeof(*t));
}

static int tree_read8(struct tree *t, struct bits *b, int depth)
{
    int n = tree_add(t);

    if (n < 0 || depth > TREE_MAX_DEPTH) {
        b->error = 1;
        return n;
    }
    if (bit(b)) {
        int zero = tree_read8(t, b, depth + 1);
        int one;

        if (b->error) {
            return n;
        }
        one = tree_read8(t, b, depth + 1);
        t->nodes[n].zero = zero;
        t->nodes[n].one = one;
    } else {
        t->nodes[n].value = (s32)bits_get(b, 8);
    }
    return n;
}

/* An 8 bit tree after its presence bit; empty when absent. */
static void tree_read8_opt(struct tree *t, struct bits *b)
{
    if (bit(b)) {
        tree_read8(t, b, 0);
        bit(b);
    }
}

static int tree_decode(const struct tree *t, struct bits *b)
{
    int n = 0;

    if (t->count == 0) {
        return 0;
    }
    while (t->nodes[n].zero >= 0) {
        n = bit(b) ? t->nodes[n].one : t->nodes[n].zero;
        if (b->error) {
            return 0;
        }
    }
    return t->nodes[n].value;
}

struct big_ctx {
    struct tree low, high;
    u32 escape[3];
};

static int tree_read_big(struct tree *t, struct big_ctx *c, struct bits *b, int depth)
{
    int n = tree_add(t);

    if (n < 0 || depth > TREE_MAX_DEPTH) {
        b->error = 1;
        return n;
    }
    if (bit(b)) {
        int zero = tree_read_big(t, c, b, depth + 1);
        int one;

        if (b->error) {
            return n;
        }
        one = tree_read_big(t, c, b, depth + 1);
        t->nodes[n].zero = zero;
        t->nodes[n].one = one;
    } else {
        u32 v = (u32)tree_decode(&c->low, b) | ((u32)tree_decode(&c->high, b) << 8);

        if (v == c->escape[0]) {
            t->last[0] = n;
            v = 0;
        } else if (v == c->escape[1]) {
            t->last[1] = n;
            v = 0;
        } else if (v == c->escape[2]) {
            t->last[2] = n;
            v = 0;
        }
        t->nodes[n].value = (s32)v;
    }
    return n;
}

/* A big tree after its presence bit. An escape no leaf holds gets a leaf
 * of its own, out of reach, so the cache still works. */
static void tree_read_big_opt(struct tree *t, struct bits *b)
{
    struct big_ctx c;
    int i;

    t->last[0] = t->last[1] = t->last[2] = -1;
    if (!bit(b)) {
        return;
    }
    memset(&c, 0, sizeof(c));
    tree_read8_opt(&c.low, b);
    tree_read8_opt(&c.high, b);
    for (i = 0; i < 3; i++) {
        c.escape[i] = bits_get(b, 16);
    }
    tree_read_big(t, &c, b, 0);
    bit(b);
    for (i = 0; i < 3; i++) {
        if (t->last[i] < 0) {
            t->last[i] = tree_add(t);
        }
    }
    tree_free(&c.low);
    tree_free(&c.high);
}

static void tree_reset(struct tree *t)
{
    int i;

    for (i = 0; i < 3; i++) {
        if (t->last[i] >= 0) {
            t->nodes[t->last[i]].value = 0;
        }
    }
}

static int big_decode(struct tree *t, struct bits *b)
{
    int n = 0, v;

    if (t->count == 0) {
        return 0;
    }
    while (t->nodes[n].zero >= 0) {
        n = bit(b) ? t->nodes[n].one : t->nodes[n].zero;
        if (b->error) {
            return 0;
        }
    }
    v = t->nodes[n].value;
    if (v != t->nodes[t->last[0]].value) {
        t->nodes[t->last[2]].value = t->nodes[t->last[1]].value;
        t->nodes[t->last[1]].value = t->nodes[t->last[0]].value;
        t->nodes[t->last[0]].value = v;
    }
    return v;
}

/* ------------------------------------------------------------------ */

enum { TREE_MAP, TREE_COLOUR, TREE_FULL, TREE_KIND };

/* The header's fields (see the layout above). */
enum {
    SMK_WIDTH = 0x04,
    SMK_HEIGHT = 0x08,
    SMK_FRAMES = 0x0C,
    SMK_RATE = 0x10,
    SMK_FLAGS = 0x14,
    SMK_TREE_SIZE = 0x34,
    SMK_AUDIO = 0x48,
    SMK_HEADER_SIZE = 0x68
};

enum { SMK_RING_FRAME = 1, SMK_INTERLACED = 2, SMK_DOUBLED = 4 };

/* A track's sound flags. */
#define SMK_AUDIO_COMPRESSED 0x80000000u
#define SMK_AUDIO_PRESENT 0x40000000u
#define SMK_AUDIO_16BIT 0x20000000u
#define SMK_AUDIO_STEREO 0x10000000u
#define SMK_AUDIO_RATE 0xFFFFFFu

struct smk {
    FILE *file;
    int width, height, frames;
    u32 frame_us;
    u32 flags;
    u32 audio_flags;
    u32 *sizes;
    u8 *kinds;
    long *offsets;
    struct tree trees[4];
    int frame;              /* decoded last; -1 before the first */
    u8 *pixels;
    u8 palette[768];
    int palette_changed;
    u8 *chunk;              /* the frame's bytes */
    u32 chunk_size;
    s16 *audio;
    int audio_count, audio_size;
};

static u32 rd32(const u8 *p)
{
    return rd_u32(p);
}

struct smk *smk_open(const char *path)
{
    struct smk *s;
    u8 h[SMK_HEADER_SIZE];
    u8 *table, *trees;
    u32 tree_size, count, i;
    long at;
    struct bits b;
    s32 rate;

    s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->file = fopen(path, "rb");
    if (s->file == NULL || fread(h, sizeof(h), 1, s->file) != 1 || memcmp(h, "SMK2", 4) != 0) {
        smk_close(s);
        return NULL;
    }
    s->width = (int)rd32(h + SMK_WIDTH);
    s->height = (int)rd32(h + SMK_HEIGHT);
    s->frames = (int)rd32(h + SMK_FRAMES);
    rate = (s32)rd32(h + SMK_RATE);
    s->frame_us = rate > 0 ? (u32)rate * 1000u : rate < 0 ? (u32)-rate * 10u : 100000u;
    s->flags = rd32(h + SMK_FLAGS);
    tree_size = rd32(h + SMK_TREE_SIZE);
    s->audio_flags = rd32(h + SMK_AUDIO);
    if (s->width <= 0 || s->width > 4096 || s->height <= 0 || s->height > 4096 || s->frames <= 0
        || s->frames > 100000 || (s->width & 3) || (s->height & 3) || tree_size > (1u << 24)) {
        smk_close(s);
        return NULL;
    }
    count = (u32)s->frames + (s->flags & SMK_RING_FRAME);
    table = malloc(5 * (size_t)count);
    trees = malloc((size_t)tree_size + 4);
    s->sizes = malloc(4 * (size_t)count);
    s->kinds = malloc(count);
    s->offsets = malloc(sizeof(long) * count);
    s->pixels = calloc((size_t)s->width * (size_t)s->height, 1);
    if (table == NULL || trees == NULL || s->sizes == NULL || s->kinds == NULL || s->offsets == NULL
        || s->pixels == NULL || fread(table, 5, count, s->file) != count
        || fread(trees, 1, tree_size, s->file) != tree_size) {
        free(table);
        free(trees);
        smk_close(s);
        return NULL;
    }
    at = (long)sizeof(h) + 5 * (long)count + (long)tree_size;
    for (i = 0; i < count; i++) {
        s->sizes[i] = rd32(table + 4 * i) & ~3u;
        s->kinds[i] = table[4 * count + i];
        s->offsets[i] = at;
        at += (long)s->sizes[i];
    }
    free(table);

    memset(&b, 0, sizeof(b));
    b.p = trees;
    b.size = tree_size;
    for (i = 0; i < 4; i++) {
        tree_read_big_opt(&s->trees[i], &b);
    }
    free(trees);
    if (b.error) {
        smk_close(s);
        return NULL;
    }
    s->frame = -1;
    return s;
}

void smk_close(struct smk *s)
{
    int i;

    if (s == NULL) {
        return;
    }
    if (s->file != NULL) {
        fclose(s->file);
    }
    for (i = 0; i < 4; i++) {
        tree_free(&s->trees[i]);
    }
    free(s->sizes);
    free(s->kinds);
    free(s->offsets);
    free(s->pixels);
    free(s->chunk);
    free(s->audio);
    free(s);
}

int smk_width(const struct smk *s) { return s->width; }
int smk_height(const struct smk *s) { return s->height; }
int smk_frame_count(const struct smk *s) { return s->frames; }
u32 smk_frame_us(const struct smk *s) { return s->frame_us; }
int smk_interlaced(const struct smk *s) { return (s->flags & SMK_INTERLACED) != 0; }
int smk_doubled(const struct smk *s) { return (s->flags & SMK_DOUBLED) != 0; }
int smk_frame(const struct smk *s) { return s->frame; }
const u8 *smk_pixels(const struct smk *s) { return s->pixels; }
const u8 *smk_palette(const struct smk *s) { return s->palette; }
int smk_palette_changed(const struct smk *s) { return s->palette_changed; }

void smk_audio_format(const struct smk *s, int *rate, int *channels, int *bits)
{
    int on = (s->audio_flags & SMK_AUDIO_PRESENT) != 0;

    *rate = on ? (int)(s->audio_flags & SMK_AUDIO_RATE) : 0;
    *channels = s->audio_flags & SMK_AUDIO_STEREO ? 2 : 1;
    *bits = s->audio_flags & SMK_AUDIO_16BIT ? 16 : 8;
}

int smk_audio(const struct smk *s, const s16 **samples)
{
    *samples = s->audio;
    return s->audio_count;
}

/* A palette change: from the previous palette, runs kept (bit 7), runs
 * copied from elsewhere in it (bit 6), or new 6 bit colours. */
static int read_palette(struct smk *s, const u8 *p, u32 size)
{
    u8 old[768];
    u32 at = 0;
    int i = 0;

    memcpy(old, s->palette, sizeof(old));
    while (i < 256 && at < size) {
        u8 c = p[at++];

        if (c & 0x80) {
            int n = (c & 0x7F) + 1;

            if (i + n > 256) {
                return 0;
            }
            memcpy(s->palette + 3 * i, old + 3 * i, 3 * (size_t)n);
            i += n;
        } else if (c & 0x40) {
            int n = (c & 0x3F) + 1, from;

            if (at >= size) {
                return 0;
            }
            from = p[at++];
            if (i + n > 256 || from + n > 256) {
                return 0;
            }
            memcpy(s->palette + 3 * i, old + 3 * from, 3 * (size_t)n);
            i += n;
        } else {
            int k;

            if (at + 2 > size) {
                return 0;
            }
            for (k = 0; k < 3; k++) {
                u8 v = (u8)((k == 0 ? c : p[at++]) & 0x3F);

                s->palette[3 * i + k] = (u8)((v << 2) | (v >> 4));
            }
            i++;
        }
    }
    return 1;
}

static int audio_room(struct smk *s, int n)
{
    if (n > s->audio_size) {
        s16 *a = realloc(s->audio, sizeof(*a) * (size_t)n);

        if (a == NULL) {
            return 0;
        }
        s->audio = a;
        s->audio_size = n;
    }
    return 1;
}

/* A sound chunk: u32 bytes once unpacked, then a bit (1: data), stereo,
 * 16 bit, one 8 bit tree per channel and byte, the first samples, then
 * the differences. */
static int read_audio(struct smk *s, const u8 *p, u32 size)
{
    int stereo = (s->audio_flags & SMK_AUDIO_STEREO) != 0;
    int wide = (s->audio_flags & SMK_AUDIO_16BIT) != 0;
    struct tree t[4];
    struct bits b;
    u32 bytes, n, i;
    int pred[2] = { 0, 0 }, k, ok = 1;

    s->audio_count = 0;
    if (!(s->audio_flags & SMK_AUDIO_COMPRESSED)) {
        /* Not compressed: the samples as they are. */
        n = wide ? size / 2 : size;
        if (!audio_room(s, (int)n)) {
            return 0;
        }
        for (i = 0; i < n; i++) {
            s->audio[i] = wide ? rd_s16(p + 2 * i) : (s16)(((int)p[i] - 128) << 8);
        }
        s->audio_count = (int)n;
        return 1;
    }
    if (size < 4) {
        return 0;
    }
    bytes = rd32(p);
    memset(&b, 0, sizeof(b));
    b.p = p + 4;
    b.size = size - 4;
    if (!bit(&b)) {
        return 1;   /* silence */
    }
    if (bit(&b) != stereo || bit(&b) != wide) {
        return 0;
    }
    memset(t, 0, sizeof(t));
    for (k = 0; k < (1 << (stereo + wide)); k++) {
        tree_read8_opt(&t[k], &b);
    }
    n = wide ? bytes / 2 : bytes;
    if (n > (1u << 22) || !audio_room(s, (int)n)) {
        ok = 0;
    }
    if (ok && wide) {
        for (k = stereo; k >= 0; k--) {
            u32 v = bits_get(&b, 16);

            pred[k] = (s16)(u16)(((v & 0xFF) << 8) | (v >> 8));
        }
        for (i = 0; i <= (u32)stereo && i < n; i++) {
            s->audio[i] = (s16)pred[i];
        }
        for (; i < n; i++) {
            int c = (int)(i & (u32)stereo);
            int lo = tree_decode(&t[2 * c], &b), hi = tree_decode(&t[2 * c + 1], &b);

            pred[c] = (s16)(u16)(pred[c] + (s16)(u16)(lo | (hi << 8)));
            s->audio[i] = (s16)pred[c];
        }
    } else if (ok) {
        for (k = stereo; k >= 0; k--) {
            pred[k] = (int)bits_get(&b, 8);
        }
        for (i = 0; i <= (u32)stereo && i < n; i++) {
            s->audio[i] = (s16)((pred[i] - 128) << 8);
        }
        for (; i < n; i++) {
            int c = (int)(i & (u32)stereo);

            pred[c] = (pred[c] + (s8)tree_decode(&t[c], &b)) & 0xFF;
            s->audio[i] = (s16)((pred[c] - 128) << 8);
        }
    }
    for (k = 0; k < 4; k++) {
        tree_free(&t[k]);
    }
    if (ok && !b.error) {
        s->audio_count = (int)n;
    }
    return ok;
}

/* The picture: runs of 4 x 4 blocks, each run of one kind: two colours
 * with a bit map, full (16 pixels), kept as they were, or one colour. */
static int read_video(struct smk *s, const u8 *p, u32 size)
{
    static const int runs[64] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
        33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48,
        49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 128, 256, 512, 1024, 2048
    };
    int across = s->width / 4, blocks = across * (s->height / 4), blk = 0, k;
    struct bits b;

    memset(&b, 0, sizeof(b));
    b.p = p;
    b.size = size;
    for (k = 0; k < 4; k++) {
        tree_reset(&s->trees[k]);
    }
    while (blk < blocks && !b.error) {
        int kind = big_decode(&s->trees[TREE_KIND], &b);
        int run = runs[(kind >> 2) & 0x3F];

        while (run-- > 0 && blk < blocks) {
            u8 *out = s->pixels + (size_t)(blk / across) * 4 * (size_t)s->width + (size_t)(blk % across) * 4;
            int row, col;

            switch (kind & 3) {
            case 0: {   /* two colours */
                int colours = big_decode(&s->trees[TREE_COLOUR], &b);
                int map = big_decode(&s->trees[TREE_MAP], &b);
                u8 hi = (u8)(colours >> 8), lo = (u8)colours;

                for (row = 0; row < 4; row++) {
                    for (col = 0; col < 4; col++) {
                        out[col] = map & 1 ? hi : lo;
                        map >>= 1;
                    }
                    out += s->width;
                }
                break;
            }
            case 1:     /* full */
                for (row = 0; row < 4; row++) {
                    int v = big_decode(&s->trees[TREE_FULL], &b);

                    out[2] = (u8)v;
                    out[3] = (u8)(v >> 8);
                    v = big_decode(&s->trees[TREE_FULL], &b);
                    out[0] = (u8)v;
                    out[1] = (u8)(v >> 8);
                    out += s->width;
                }
                break;
            case 2:     /* kept */
                break;
            default:    /* one colour */
                for (row = 0; row < 4; row++) {
                    memset(out, kind >> 8, 4);
                    out += s->width;
                }
                break;
            }
            blk++;
        }
    }
    return !b.error;
}

int smk_next(struct smk *s)
{
    u32 size, at = 0;
    int f = s->frame + 1, track;

    if (f >= s->frames) {
        return 0;
    }
    size = s->sizes[f];
    if (size > s->chunk_size) {
        u8 *c = realloc(s->chunk, size);

        if (c == NULL) {
            return 0;
        }
        s->chunk = c;
        s->chunk_size = size;
    }
    if (fseek(s->file, s->offsets[f], SEEK_SET) != 0 || (size > 0 && fread(s->chunk, size, 1, s->file) != 1)) {
        return 0;
    }
    s->frame = f;
    s->palette_changed = 0;
    s->audio_count = 0;
    if (s->kinds[f] & 1) {
        u32 len;

        if (size < 1) {
            return 0;
        }
        len = 4u * s->chunk[0];
        if (len == 0 || len > size || !read_palette(s, s->chunk + 1, len - 1)) {
            return 0;
        }
        s->palette_changed = 1;
        at = len;
    }
    for (track = 0; track < 7; track++) {
        u32 len;

        if (!(s->kinds[f] & (2 << track))) {
            continue;
        }
        if (at + 4 > size) {
            return 0;
        }
        len = rd32(s->chunk + at);
        if (len < 4 || at + len > size) {
            return 0;
        }
        if (track == 0 && !read_audio(s, s->chunk + at + 4, len - 4)) {
            s->audio_count = 0;
        }
        at += len;
    }
    return read_video(s, s->chunk + at, size - at);
}
