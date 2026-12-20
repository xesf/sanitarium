/*
 * hd.c - the HD frame: the layer records, the palette transforms and the
 * composition at twice the size (see hd.h). Not in the original.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#include "graphic.h"
#include "hd.h"
#include "platform.h"
#include "screen.h"

#define FRAME_WIDTH (SCREEN_MAX_WIDTH * HD_SCALE)
#define FRAME_HEIGHT (SCREEN_HEIGHT * HD_SCALE)
#define PIXELS ((size_t)SCREEN_MAX_WIDTH * SCREEN_HEIGHT)

/* The draws a record can name: u16, 0 for none. */
#define OPS_MAX 65535
#define OPS_HASH 131072     /* a power of 2, over twice OPS_MAX */

struct hd_layers g_hd_layers;

struct op {
    u8 kind;
    u8 mirror;
    s16 table;
    int entry;
    int ox, oy, fw;
    u32 mask;           /* hd_mask's handle, or 0 */
};

/* Masks at 2x made from processed 8 bit pixels (hd_mask): a few, each
 * named by a handle of its slot and a count, so that a record whose
 * mask was replaced falls back. */
#define MASKS 8
#define MASK_SLOT_BITS 8

static struct {
    int entry;
    u32 hash;
    u32 count;
    int width, height;  /* at 2x */
    u8 *alpha;
} s_masks[MASKS];
static int s_mask_next;
static u32 s_mask_count;

static const u8 *mask_of(u32 handle, int *width)
{
    int slot = (int)(handle & ((1u << MASK_SLOT_BITS) - 1)) - 1;

    if (handle == 0 || slot < 0 || slot >= MASKS || s_masks[slot].alpha == NULL
        || s_masks[slot].count != handle >> MASK_SLOT_BITS) {
        return NULL;
    }
    *width = s_masks[slot].width;
    return s_masks[slot].alpha;
}

u32 hd_mask(int entry, const u8 *pixels, int w, int h)
{
    u32 hash = 2166136261u;
    int i, j, slot;
    u8 *alpha;

    for (i = 0; i < w * h; i++) {
        hash = (hash ^ (pixels[i] != 0)) * 16777619u;
    }
    for (i = 0; i < MASKS; i++) {
        if (s_masks[i].alpha != NULL && s_masks[i].entry == entry && s_masks[i].hash == hash
            && s_masks[i].width == HD_SCALE * w && s_masks[i].height == HD_SCALE * h) {
            return (s_masks[i].count << MASK_SLOT_BITS) | (u32)(i + 1);
        }
    }
    slot = s_mask_next;
    s_mask_next = (s_mask_next + 1) % MASKS;
    alpha = malloc((size_t)(HD_SCALE * w) * (size_t)(HD_SCALE * h));
    if (alpha == NULL) {
        return 0;
    }
    free(s_masks[slot].alpha);
    s_masks[slot].alpha = alpha;
    s_masks[slot].entry = entry;
    s_masks[slot].hash = hash;
    s_masks[slot].width = HD_SCALE * w;
    s_masks[slot].height = HD_SCALE * h;
    s_masks[slot].count = ++s_mask_count & 0xFFFFFF;
    /* Each 2x pixel: the bilinear mix (9, 3, 3, 1) of its pixel and the
     * three nearest, outside the frame see-through: an edge of about one
     * pixel at 2x. */
    for (j = 0; j < HD_SCALE * h; j++) {
        int y = j / HD_SCALE, ny = y + (j & 1 ? 1 : -1);

        for (i = 0; i < HD_SCALE * w; i++) {
            int x = i / HD_SCALE, nx = x + (i & 1 ? 1 : -1);
#define ON(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < w && (yy) < h && pixels[(yy) * w + (xx)] != 0)
            int v = 9 * ON(x, y) + 3 * ON(nx, y) + 3 * ON(x, ny) + ON(nx, ny);
#undef ON
            alpha[(size_t)j * (size_t)(HD_SCALE * w) + (size_t)i] = (u8)(v * 255 / 16);
        }
    }
    return (s_masks[slot].count << MASK_SLOT_BITS) | (u32)(slot + 1);
}

static int s_on;
static u32 *s_frame;
static struct op s_ops[OPS_MAX + 1];
static int s_op_count;          /* used: 1 .. s_op_count */
static u16 s_op_hash[OPS_HASH];

/* ------------------------------------------------------------------ */

void hd_init(void)
{
    struct hd_layers *l = &g_hd_layers;

    l->shadow = calloc(PIXELS, 1);
    l->top = calloc(PIXELS, sizeof(u16));
    l->under = calloc(PIXELS, sizeof(u16));
    l->under_index = calloc(PIXELS, 1);
    l->src = calloc(PIXELS, 1);
    s_frame = calloc((size_t)FRAME_WIDTH * FRAME_HEIGHT, sizeof(u32));
    if (l->shadow == NULL || l->top == NULL || l->under == NULL || l->under_index == NULL
        || l->src == NULL || s_frame == NULL) {
        san_fatal("Out of memory for the HD frame");
    }
}

void hd_shutdown(void)
{
    struct hd_layers *l = &g_hd_layers;

    free(l->shadow);
    free(l->top);
    free(l->under);
    free(l->under_index);
    free(l->src);
    memset(l, 0, sizeof(*l));
    free(s_frame);
    s_frame = NULL;
    s_on = 0;
    {
        int i;

        for (i = 0; i < MASKS; i++) {
            free(s_masks[i].alpha);
            s_masks[i].alpha = NULL;
        }
    }
}

static void ops_clear(void)
{
    s_op_count = 0;
    memset(s_op_hash, 0, sizeof(s_op_hash));
}

void hd_reset(void)
{
    if (g_hd_layers.top != NULL) {
        memset(g_hd_layers.top, 0, PIXELS * sizeof(u16));
        memset(g_hd_layers.under, 0, PIXELS * sizeof(u16));
    }
    ops_clear();
}

void hd_set_enabled(int on)
{
    on = on != 0;
    if (on && s_frame == NULL) {
        hd_init();
    }
    if (on != s_on) {
        hd_reset();
        g_screen.palette_dirty = 1;
    }
    s_on = on;
}

int hd_enabled(void)
{
    return s_on;
}

/* ------------------------------------------------------------------ */
/* Draws                                                               */

static u32 op_hash(const struct op *o)
{
    u32 h = (u32)o->kind * 0x9E3779B1u;

    h ^= (u32)o->entry * 0x85EBCA77u;
    h ^= (u32)o->ox * 0xC2B2AE3Du + (u32)o->oy * 0x27D4EB2Fu;
    h ^= (u32)o->fw * 0x165667B1u + (u32)o->table * 0x9E3779B9u + o->mirror + o->mask * 0x27D4EB2Fu;
    h ^= h >> 15;
    return h & (OPS_HASH - 1);
}

static int op_same(const struct op *a, const struct op *b)
{
    return a->kind == b->kind && a->mirror == b->mirror && a->table == b->table
           && a->entry == b->entry && a->ox == b->ox && a->oy == b->oy && a->fw == b->fw
           && a->mask == b->mask;
}

static void hash_insert(int n)
{
    u32 h = op_hash(&s_ops[n]);

    while (s_op_hash[h] != 0) {
        h = (h + 1) & (OPS_HASH - 1);
    }
    s_op_hash[h] = (u16)n;
}

/* The table is full: keep the draws the records still name. */
static void ops_collect(void)
{
    static u16 remap[OPS_MAX + 1];
    struct hd_layers *l = &g_hd_layers;
    size_t i;
    int n, count = 0;

    memset(remap, 0, sizeof(remap));
    for (i = 0; i < PIXELS; i++) {
        remap[l->top[i]] = 1;
        remap[l->under[i]] = 1;
    }
    for (n = 1; n <= s_op_count; n++) {
        if (remap[n]) {
            s_ops[++count] = s_ops[n];
            remap[n] = (u16)count;
        }
    }
    remap[0] = 0;
    for (i = 0; i < PIXELS; i++) {
        l->top[i] = remap[l->top[i]];
        l->under[i] = remap[l->under[i]];
    }
    s_op_count = count;
    memset(s_op_hash, 0, sizeof(s_op_hash));
    for (n = 1; n <= count; n++) {
        hash_insert(n);
    }
}

static FILE *s_log;
static resource_id s_log_palette;

void hd_note_palette(resource_id id)
{
    s_log_palette = id;
}

/* SANITARIUM_HD_USAGE=<file>, a debug aid: the pixels of each graphic
 * drawn under each palette (the one loaded or faded to last), summed
 * over the run and written at its end, one line each: id palette pixels
 * (in hex but the pixels). tools/hd_pack.py usage makes from them the
 * palettes the pack's images are made under (docs/hd.md). */
#define USAGE_SLOTS 65536

static struct usage {
    resource_id id, palette;
    u64 pixels;
} *s_usage;
static const char *s_usage_path;

static void usage_write(void)
{
    FILE *f = fopen(s_usage_path, "w");
    int i;

    if (f == NULL) {
        fprintf(stderr, "%s: cannot be written\n", s_usage_path);
        return;
    }
    for (i = 0; i < USAGE_SLOTS; i++) {
        const struct usage *u = &s_usage[i];

        if (u->pixels != 0) {
            fprintf(f, "%08X %08X %llu\n", (unsigned)u->id, (unsigned)u->palette,
                    (unsigned long long)u->pixels);
        }
    }
    fclose(f);
}

static void usage_count(resource_id id, int pixels)
{
    static int opened;
    u32 h = (id * 0x9E3779B1u) ^ (s_log_palette * 0x85EBCA77u);
    int tries;

    if (!opened) {
        opened = 1;
        s_usage_path = getenv("SANITARIUM_HD_USAGE");
        if (s_usage_path != NULL && *s_usage_path != 0
            && (s_usage = calloc(USAGE_SLOTS, sizeof(*s_usage))) != NULL) {
            atexit(usage_write);
        }
    }
    if (s_usage == NULL || pixels <= 0) {
        return;
    }
    for (tries = 0; tries < USAGE_SLOTS; tries++, h++) {
        struct usage *u = &s_usage[h % USAGE_SLOTS];

        if (u->pixels == 0) {
            u->id = id;
            u->palette = s_log_palette;
        } else if (u->id != id || u->palette != s_log_palette) {
            continue;
        }
        u->pixels += (u64)pixels;
        return;
    }
}

/* SANITARIUM_HD_LOG: each graphic frame drawn, once, with its size and
 * the palette loaded last: the list an HD pack for what was played
 * needs (one line each: id frame width height palette, in hex but the
 * sizes). */
#define LOG_SEEN 16384

void hd_log_draw(resource_id id, int frame, int width, int height)
{
    static u32 seen[LOG_SEEN][2];
    static int opened;
    u32 h = (id * 0x9E3779B1u) ^ ((u32)frame * 0x85EBCA77u);
    int tries;

    usage_count(id, width * height);
    if (!opened) {
        const char *path = getenv("SANITARIUM_HD_LOG");

        opened = 1;
        if (path != NULL && *path != 0) {
            s_log = fopen(path, "a");
        }
    }
    if (s_log == NULL) {
        return;
    }
    for (tries = 0; tries < LOG_SEEN; tries++, h++) {
        u32 *e = seen[h % LOG_SEEN];

        if (e[0] == id + 1 && e[1] == (u32)frame) {
            return;
        }
        if (e[0] == 0) {
            e[0] = id + 1;
            e[1] = (u32)frame;
            fprintf(s_log, "%08X %d %d %d %08X\n", (unsigned)id, frame, width, height,
                    (unsigned)s_log_palette);
            fflush(s_log);
            return;
        }
    }
}

void hd_note_missing(resource_id id, int frame)
{
    static u32 seen[256];
    u32 key = (id * 0x9E3779B1u) ^ (u32)frame;

    if (seen[key % 256] == key + 1) {
        return;
    }
    seen[key % 256] = key + 1;
    san_log("HD: no image for %08X frame %d\n", (unsigned)id, frame);
}

u16 hd_op(enum hd_kind kind, int entry, int ox, int oy, int fw, int mirror, int table, u32 mask)
{
    struct op o;
    u32 h;

    memset(&o, 0, sizeof(o));
    o.kind = (u8)kind;
    o.entry = kind == HD_IMAGE ? entry : -1;
    o.ox = kind == HD_IMAGE ? ox : 0;
    o.oy = kind == HD_IMAGE ? oy : 0;
    o.fw = kind == HD_IMAGE ? fw : 0;
    o.mirror = (u8)(kind == HD_IMAGE && mirror);
    o.table = (s16)(kind == HD_IMAGE || kind == HD_FLAT_TRANS ? table : -1);
    o.mask = kind == HD_IMAGE ? mask : 0;
    h = op_hash(&o);
    while (s_op_hash[h] != 0) {
        if (op_same(&s_ops[s_op_hash[h]], &o)) {
            return s_op_hash[h];
        }
        h = (h + 1) & (OPS_HASH - 1);
    }
    if (s_op_count >= OPS_MAX) {
        ops_collect();
        if (s_op_count >= OPS_MAX) {
            hd_reset();
        }
    }
    s_ops[++s_op_count] = o;
    hash_insert(s_op_count);
    return (u16)s_op_count;
}

static int pick(int entry);

int hd_op_alpha(u16 op)
{
    struct hd_image img;

    return s_ops[op].kind == HD_IMAGE && hd_pack_image(pick(s_ops[op].entry), &img)
           && (img.alpha || s_ops[op].mask != 0);
}

int hd_op_covers(u16 op, int x, int y)
{
    const struct op *o = &s_ops[op];
    struct hd_image img;
    int ix, iy, i, j;

    if (o->kind != HD_IMAGE || !hd_pack_image(pick(o->entry), &img)) {
        return 0;
    }
    ix = HD_SCALE * (x - o->ox);
    iy = HD_SCALE * (y - o->oy);
    if (o->mirror) {
        ix = HD_SCALE * o->fw - HD_SCALE - ix;
    }
    if (ix < 0 || iy < 0 || ix + HD_SCALE > img.width || iy + HD_SCALE > img.height) {
        return 0;
    }
    for (j = 0; j < HD_SCALE; j++) {
        for (i = 0; i < HD_SCALE; i++) {
            size_t at = (size_t)(iy + j) * (size_t)img.width + (size_t)(ix + i);

            if (o->mask != 0) {
                int mw;
                const u8 *m = mask_of(o->mask, &mw);

                if (m != NULL && m[at] != 0 && (img.pixels[at] >> 24) != 0) {
                    return 1;
                }
            } else if (img.pixels[at] >> 24) {
                return 1;
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Palette transforms                                                  */

/* How the colours of an image made under one palette look under the
 * palette now. The HD pixel P stands where the frame has index c, made
 * from the entry's colour base[c]: it becomes
 *
 *   shown[c] + M (P - base[c])
 *
 * the colour the game shows there now, with the HD detail mapped by M,
 * the linear part of the affine map (least squares over the entries the
 * palette sets) that takes the image's palette to the one shown. That is
 * exact on every pixel's own colour whatever the palette now (fades,
 * the matte's grey, gamma, flashes, a palette that replaced some
 * entries), and M carries the detail through the game's effects, which
 * are affine in RGB but the gamma. When the map fits badly (the shown
 * palette is not one of those effects of the image's), M is the
 * identity. A pixel without its index (a soft edge past the frame) takes
 * the whole affine map. */
enum xform_kind {
    XFORM_NONE,         /* not made under this palette: not used */
    XFORM_IDENTITY,
    XFORM_LUT,          /* M diagonal: each channel on its own */
    XFORM_MATRIX
};

struct xform {
    enum xform_kind kind;
    s16 lut[3][256];    /* XFORM_LUT: M's diagonal times each value */
    s32 m[3][3];        /* XFORM_MATRIX: 16.16 */
    s16 offset[3];      /* the map's offset, for pixels without an index */
    s16 target[256][3]; /* shown[c] - M base[c] */
    double rms;         /* of the affine fit, of 255 */
};

#define XFORM_SLOTS 16
#define FIT_GOOD 8.0        /* RMS of 255: past this M is the identity */
#define FIT_REJECT 12.0     /* past this the image's palette is not one the
                             * palette shown was made from: not used */
#define FIT_CROSS_MAX 0.004 /* off-diagonal terms below this: per channel */

static struct {
    resource_id palette;
    u32 generation;
    struct xform x;
} s_xforms[XFORM_SLOTS];
static int s_xform_next;
static u32 s_generation = 1;    /* changes with the palette shown */
static u8 s_shown[256 * 3];
static u32 s_pal[256];          /* the palette shown, 0x00RRGGBB */

/* Solves the n x n system a x = b (n <= 4) in place; returns 0 when it
 * is singular. */
static int solve(double a[4][4], double b[4], int n)
{
    int i, j, k;

    for (i = 0; i < n; i++) {
        int p = i;
        double t;

        for (j = i + 1; j < n; j++) {
            if ((a[j][i] < 0 ? -a[j][i] : a[j][i]) > (a[p][i] < 0 ? -a[p][i] : a[p][i])) {
                p = j;
            }
        }
        if (a[p][i] > -1e-12 && a[p][i] < 1e-12) {
            return 0;
        }
        if (p != i) {
            for (k = 0; k < n; k++) {
                t = a[i][k];
                a[i][k] = a[p][k];
                a[p][k] = t;
            }
            t = b[i];
            b[i] = b[p];
            b[p] = t;
        }
        for (j = 0; j < n; j++) {
            double f;

            if (j == i) {
                continue;
            }
            f = a[j][i] / a[i][i];
            for (k = i; k < n; k++) {
                a[j][k] -= f * a[i][k];
            }
            b[j] -= f * b[i];
        }
    }
    for (i = 0; i < n; i++) {
        b[i] /= a[i][i];
    }
    return 1;
}

static void fit_xform(resource_id palette, struct xform *x)
{
    u8 base[256 * 3];
    u8 used[256];
    int count, first, i, c, k, j, same = 1, cross = 0;
    double ata[4][4], m[3][4], err = 0;
    int n = 0, fitted = 1;

    x->kind = XFORM_IDENTITY;
    x->rms = FIT_REJECT;        /* unknown: any palette that fits goes first */
    if (palette == 0 || graphic_palette_data(palette, &count, &first) == NULL) {
        return;
    }
    memset(base, 0, sizeof(base));
    graphic_palette(palette, base);
    memset(used, 0, sizeof(used));
    for (i = first; i < first + count; i++) {
        used[i] = 1;
    }
    used[0] = used[255] = 1;
    for (i = 0; i < 256; i++) {
        if (used[i] && memcmp(base + 3 * i, s_shown + 3 * i, 3) != 0) {
            same = 0;
        }
    }
    if (same) {
        x->rms = 0;
        return;
    }
    memset(ata, 0, sizeof(ata));
    for (i = 0; i < 256; i++) {
        double v[4];

        if (!used[i]) {
            continue;
        }
        n++;
        v[0] = base[3 * i];
        v[1] = base[3 * i + 1];
        v[2] = base[3 * i + 2];
        v[3] = 1;
        for (j = 0; j < 4; j++) {
            for (k = 0; k < 4; k++) {
                ata[j][k] += v[j] * v[k];
            }
        }
    }
    for (j = 0; j < 3; j++) {
        ata[j][j] += 1e-3;      /* steadies a palette with few colours */
    }
    for (c = 0; c < 3 && fitted; c++) {
        double a[4][4], b[4] = { 0, 0, 0, 0 };

        memcpy(a, ata, sizeof(a));
        for (i = 0; i < 256; i++) {
            if (used[i]) {
                double t = s_shown[3 * i + c];

                b[0] += base[3 * i] * t;
                b[1] += base[3 * i + 1] * t;
                b[2] += base[3 * i + 2] * t;
                b[3] += t;
            }
        }
        fitted = solve(a, b, 4);
        for (k = 0; k < 4; k++) {
            m[c][k] = b[k];
        }
    }
    if (fitted) {
        for (i = 0; i < 256; i++) {
            if (used[i]) {
                for (c = 0; c < 3; c++) {
                    double d = m[c][0] * base[3 * i] + m[c][1] * base[3 * i + 1]
                               + m[c][2] * base[3 * i + 2] + m[c][3] - s_shown[3 * i + c];

                    err += d * d;
                }
            }
        }
    }
    x->rms = fitted && n > 0 ? sqrt(err / (3.0 * n)) : FIT_REJECT;
    if (fitted && n > 0 && err / (3.0 * n) > FIT_REJECT * FIT_REJECT) {
        /* Another palette than the image's (a scene's area palette over
         * its main one): the pixels' colours change unrelatedly, and the
         * frame's dithering turns the per index terms into noise (tried:
         * the change averaged over the neighbours still shifted hues).
         * The image is left out and the frame filtered. */
        san_log("HD: palette %08X is not the one shown (rms %.1f): filtered\n", (unsigned)palette,
                sqrt(err / (3.0 * n)));
        x->kind = XFORM_NONE;
        return;
    }
    if (!fitted || n == 0 || err / (3.0 * n) > FIT_GOOD * FIT_GOOD) {
        memset(m, 0, sizeof(m));
        m[0][0] = m[1][1] = m[2][2] = 1;
    }
    san_log("HD: palette %08X onto the palette shown: rms %.1f%s\n", (unsigned)palette,
            n > 0 ? sqrt(err / (3.0 * n)) : 0.0, m[0][3] == 0 && m[0][0] == 1 ? " (identity)" : "");
    for (c = 0; c < 3; c++) {
        for (k = 0; k < 3; k++) {
            if (k != c && (m[c][k] > FIT_CROSS_MAX || m[c][k] < -FIT_CROSS_MAX)) {
                cross = 1;
            }
        }
        x->offset[c] = (s16)(m[c][3] < 0 ? m[c][3] - 0.5 : m[c][3] + 0.5);
    }
    if (!cross) {
        x->kind = XFORM_LUT;
        for (c = 0; c < 3; c++) {
            for (i = 0; i < 256; i++) {
                double v = m[c][c] * i;

                x->lut[c][i] = (s16)(v < 0 ? v - 0.5 : v + 0.5);
            }
        }
    } else {
        x->kind = XFORM_MATRIX;
        for (c = 0; c < 3; c++) {
            for (k = 0; k < 3; k++) {
                x->m[c][k] = (s32)(m[c][k] * 65536.0 + (m[c][k] < 0 ? -0.5 : 0.5));
            }
        }
    }
    for (i = 0; i < 256; i++) {
        for (c = 0; c < 3; c++) {
            double v = m[c][0] * base[3 * i] + m[c][1] * base[3 * i + 1] + m[c][2] * base[3 * i + 2];

            v = used[i] ? s_shown[3 * i + c] - v : m[c][3];
            x->target[i][c] = (s16)(v < 0 ? v - 0.5 : v + 0.5);
        }
    }
}

static const struct xform *xform_of(resource_id palette)
{
    int i;

    for (i = 0; i < XFORM_SLOTS; i++) {
        if (s_xforms[i].palette == palette && s_xforms[i].generation == s_generation) {
            return &s_xforms[i].x;
        }
    }
    i = s_xform_next;
    s_xform_next = (s_xform_next + 1) % XFORM_SLOTS;
    s_xforms[i].palette = palette;
    s_xforms[i].generation = s_generation;
    fit_xform(palette, &s_xforms[i].x);
    return &s_xforms[i].x;
}

/* Of a frame's entries (hd_pack_find), the one made under the palette
 * that fits the palette shown best: the least RMS, within FIT_REJECT. A
 * graphic shown under palettes that are no effect of one another (scene
 * 13's three players, scene 12's cave and village) has an entry for
 * each. The choice is kept until the palette shown changes. */
#define PICK_SLOTS 256

static int pick(int entry)
{
    static struct {
        int entry, chosen;
        u32 generation;
    } picks[PICK_SLOTS];
    int slot, e, best;
    double best_rms = 0;

    if (entry < 0 || hd_pack_next(entry) < 0) {
        return entry;
    }
    slot = (int)(((u32)entry * 0x9E3779B1u) >> 24) % PICK_SLOTS;
    if (picks[slot].entry == entry + 1 && picks[slot].generation == s_generation) {
        return picks[slot].chosen;
    }
    best = -1;
    for (e = entry; e >= 0; e = hd_pack_next(e)) {
        const struct xform *x = xform_of(hd_pack_palette(e));

        if (x->kind != XFORM_NONE && (best < 0 || x->rms < best_rms)) {
            best = e;
            best_rms = x->rms;
        }
    }
    if (best < 0) {
        best = entry;   /* none fits: filtered (ready_op) */
    }
    picks[slot].entry = entry + 1;
    picks[slot].generation = s_generation;
    picks[slot].chosen = best;
    return best;
}

/* HD pixel `c` (0xAARRGGBB) where the frame has index `index`, -1 for
 * none. */
static u32 xform_apply(const struct xform *x, u32 c, int index)
{
    int r = (int)((c >> 16) & 0xFF), g = (int)((c >> 8) & 0xFF), b = (int)(c & 0xFF);
    const s16 *add = index >= 0 ? x->target[index] : x->offset;
    s32 o[3];
    int k;

    if (x->kind == XFORM_IDENTITY || x->kind == XFORM_NONE) {
        return c;
    }
    if (x->kind == XFORM_LUT) {
        o[0] = x->lut[0][r];
        o[1] = x->lut[1][g];
        o[2] = x->lut[2][b];
    } else {
        for (k = 0; k < 3; k++) {
            o[k] = (x->m[k][0] * r + x->m[k][1] * g + x->m[k][2] * b + 32768) >> 16;
        }
    }
    for (k = 0; k < 3; k++) {
        o[k] += add[k];
        o[k] = o[k] < 0 ? 0 : o[k] > 255 ? 255 : o[k];
    }
    return (c & 0xFF000000u) | ((u32)o[0] << 16) | ((u32)o[1] << 8) | (u32)o[2];
}

/* ------------------------------------------------------------------ */
/* Translucency                                                        */

/* A table maps (source, under) to a colour; in true colour the blend
 * that best fits it, by least squares over the palette shown:
 * out = a * source + b * under + k, per channel, in 1/256. */
struct blend {
    u32 generation;
    int ok;
    s32 a[3], b[3], k[3];
};

#define BLENDS 8
static struct blend s_blends[BLENDS];

static const struct blend *blend_of(int table)
{
    struct blend *bl;
    const u8 *t;
    int c;

    if (table < 0 || table >= BLENDS || (t = screen_trans_table(table)) == NULL) {
        return NULL;
    }
    bl = &s_blends[table];
    if (bl->generation == s_generation) {
        return bl->ok ? bl : NULL;
    }
    bl->generation = s_generation;
    bl->ok = 0;
    for (c = 0; c < 3; c++) {
        double a[4][4], v[4] = { 0, 0, 0, 0 };
        int s, d;

        memset(a, 0, sizeof(a));
        for (s = 1; s < 256; s++) {
            double xs = s_shown[3 * s + c];

            for (d = 0; d < 256; d++) {
                double xd = s_shown[3 * d + c];
                double y = s_shown[3 * t[(s << 8) | d] + c];

                a[0][0] += xs * xs;
                a[0][1] += xs * xd;
                a[0][2] += xs;
                a[1][1] += xd * xd;
                a[1][2] += xd;
                a[2][2] += 1;
                v[0] += xs * y;
                v[1] += xd * y;
                v[2] += y;
            }
        }
        a[1][0] = a[0][1];
        a[2][0] = a[0][2];
        a[2][1] = a[1][2];
        a[0][0] += 1e-3;
        a[1][1] += 1e-3;
        if (!solve(a, v, 3)) {
            return NULL;
        }
        bl->a[c] = (s32)(v[0] * 256.0);
        bl->b[c] = (s32)(v[1] * 256.0);
        bl->k[c] = (s32)(v[2] * 256.0);
    }
    bl->ok = 1;
    return bl;
}

static u32 blend_apply(const struct blend *bl, u32 top, u32 under)
{
    u32 out = 0;
    int c;

    for (c = 0; c < 3; c++) {
        int sh = 16 - 8 * c;
        s32 v = (bl->a[c] * (s32)((top >> sh) & 0xFF) + bl->b[c] * (s32)((under >> sh) & 0xFF)
                 + bl->k[c]) >> 8;

        out |= (u32)(v < 0 ? 0 : v > 255 ? 255 : v) << sh;
    }
    return out;
}

/* `top` over `under` by top's alpha. */
static u32 over(u32 top, u32 under)
{
    u32 a = top >> 24, na = 255 - a;
    u32 rb, g;

    if (a == 255) {
        return top & 0xFFFFFFu;
    }
    if (a == 0) {
        return under & 0xFFFFFFu;
    }
    rb = ((top & 0xFF00FFu) * a + (under & 0xFF00FFu) * na + 0x800080u) >> 8;
    g = ((top & 0x00FF00u) * a + (under & 0x00FF00u) * na + 0x008000u) >> 8;
    return (rb & 0xFF00FFu) | (g & 0x00FF00u);
}

/* ------------------------------------------------------------------ */
/* The filter                                                          */

/* The 8 bit frame at twice the size, for the pixels no record covers:
 * each output pixel is the bilinear mix of its source pixel and the
 * three nearest neighbours, each neighbour weighed down by how much its
 * colour differs (none past EDGE), so that smooth areas blend and edges
 * stay sharp; then a light sharpening against the similar neighbours. */
#define EDGE 96
#define SHARPEN 3   /* in 1/16 */

static int diff(u32 a, u32 b)
{
    int dr = (int)((a >> 16) & 0xFF) - (int)((b >> 16) & 0xFF);
    int dg = (int)((a >> 8) & 0xFF) - (int)((b >> 8) & 0xFF);
    int db = (int)(a & 0xFF) - (int)(b & 0xFF);

    return (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db);
}

static int like(u32 a, u32 b)
{
    int d = diff(a, b);

    return d >= EDGE ? 0 : EDGE - d;
}

static u32 mix(u32 p, u32 h, u32 v, u32 d, int wh, int wv, int wd, const int sharp[3])
{
    int wp = 9 * EDGE, sum, c;
    u32 out = 0;

    wh *= 3;
    wv *= 3;
    sum = wp + wh + wv + wd;
    for (c = 16; c >= 0; c -= 8) {
        int x = ((int)((p >> c) & 0xFF) * wp + (int)((h >> c) & 0xFF) * wh + (int)((v >> c) & 0xFF) * wv
                 + (int)((d >> c) & 0xFF) * wd) / sum;

        x += sharp[c >> 3];
        out |= (u32)(x < 0 ? 0 : x > 255 ? 255 : x) << c;
    }
    return out;
}

static void filter(int bx, int by, u32 *o0, u32 *o1)
{
    const u8 *base = g_screen.base;
    int pitch = g_screen.pitch, w = g_screen.out_width;
    int xl = bx > 0 ? bx - 1 : bx, xr = bx < w - 1 ? bx + 1 : bx;
    const u8 *rm = base + (size_t)by * pitch;
    const u8 *ru = by > 0 ? rm - pitch : rm;
    const u8 *rd = by < SCREEN_HEIGHT - 1 ? rm + pitch : rm;
    u8 ci = rm[bx];
    u32 p, l, r, u, d;
    int wl, wr, wu, wd, sharp[3], c, n;

    if (rm[xl] == ci && rm[xr] == ci && ru[bx] == ci && rd[bx] == ci && ru[xl] == ci && ru[xr] == ci
        && rd[xl] == ci && rd[xr] == ci) {
        o0[0] = o0[1] = o1[0] = o1[1] = s_pal[ci];
        return;
    }
    p = s_pal[ci];
    l = s_pal[rm[xl]];
    r = s_pal[rm[xr]];
    u = s_pal[ru[bx]];
    d = s_pal[rd[bx]];
    wl = like(p, l);
    wr = like(p, r);
    wu = like(p, u);
    wd = like(p, d);
    /* Sharpening: the pixel against the mean of its similar neighbours. */
    n = wl + wr + wu + wd;
    for (c = 0; c < 3; c++) {
        int sh = 8 * c, pc = (int)((p >> sh) & 0xFF);

        if (n == 0) {
            sharp[c] = 0;
            continue;
        }
        sharp[c] = (pc - ((int)((l >> sh) & 0xFF) * wl + (int)((r >> sh) & 0xFF) * wr
                          + (int)((u >> sh) & 0xFF) * wu + (int)((d >> sh) & 0xFF) * wd) / n)
                   * SHARPEN / 16;
    }
    {
        u32 ul = s_pal[ru[xl]], ur = s_pal[ru[xr]], dl = s_pal[rd[xl]], dr = s_pal[rd[xr]];

        o0[0] = mix(p, l, u, ul, wl, wu, like(p, ul), sharp);
        o0[1] = mix(p, r, u, ur, wr, wu, like(p, ur), sharp);
        o1[0] = mix(p, l, d, dl, wl, wd, like(p, dl), sharp);
        o1[1] = mix(p, r, d, dr, wr, wd, like(p, dr), sharp);
    }
}

/* ------------------------------------------------------------------ */
/* The movie's picture                                                 */

/* A true colour picture over a rectangle of the view (hd_set_picture):
 * the pixels there that no draw holds take it, scaled bilinearly to
 * twice the rectangle. */
#define PICTURE_MAX (2 * 2048)  /* twice the widest or tallest rectangle */

static struct {
    const u32 *pixels;
    int width, height;
    int x, y, w, h;             /* in the view */
    int lines;                  /* odd rows of the rectangle black */
    int dim_x, dim_y, dim_w, dim_h, dim;    /* a darker box, dim in percent */
    s32 col[PICTURE_MAX], row[PICTURE_MAX]; /* source in 1/256, per HD pixel */
} s_pic;

/* The source position of HD pixel `i` of `n`, of a picture `size` wide:
 * pixel centres matched, in 1/256. */
static s32 picture_map(int i, int n, int size)
{
    s32 v = ((s32)((u64)(2 * i + 1) * (u64)size * 256u / (u64)n) - 256) / 2;

    return SAN_CLAMP(v, 0, (s32)(size - 1) * 256);
}

void hd_set_picture(const u32 *pixels, int width, int height, int x, int y, int w, int h, int lines)
{
    int i;

    if (pixels == NULL || w <= 0 || h <= 0 || 2 * w > PICTURE_MAX || 2 * h > PICTURE_MAX) {
        s_pic.pixels = NULL;
        return;
    }
    if (s_pic.width != width || s_pic.height != height || s_pic.w != w || s_pic.h != h) {
        for (i = 0; i < 2 * w; i++) {
            s_pic.col[i] = picture_map(i, 2 * w, width);
        }
        for (i = 0; i < 2 * h; i++) {
            s_pic.row[i] = picture_map(i, 2 * h, height);
        }
    }
    s_pic.pixels = pixels;
    s_pic.width = width;
    s_pic.height = height;
    s_pic.x = x;
    s_pic.y = y;
    s_pic.w = w;
    s_pic.h = h;
    s_pic.lines = lines;
}

void hd_dim_picture(int x, int y, int w, int h, int percent)
{
    s_pic.dim_x = x;
    s_pic.dim_y = y;
    s_pic.dim_w = w;
    s_pic.dim_h = h;
    s_pic.dim = percent;
}

void hd_forget(int x, int y, int w, int h)
{
    int j;

    if (g_hd_layers.top == NULL) {
        return;
    }
    x = SAN_MAX(x, 0);
    w = SAN_MIN(x + w, g_screen.width) - x;
    for (j = SAN_MAX(y, 0); j < SAN_MIN(y + h, g_screen.height) && w > 0; j++) {
        size_t at = (size_t)j * (size_t)g_screen.pitch + (size_t)(g_screen.view_x + x);

        memset(g_hd_layers.top + at, 0, (size_t)w * sizeof(u16));
        memset(g_hd_layers.under + at, 0, (size_t)w * sizeof(u16));
    }
}

/* a to b by f of 256, per channel. */
static u32 lerp(u32 a, u32 b, u32 f)
{
    u32 rb = (((a & 0xFF00FFu) * (256 - f) + (b & 0xFF00FFu) * f) >> 8) & 0xFF00FFu;
    u32 g = (((a & 0x00FF00u) * (256 - f) + (b & 0x00FF00u) * f) >> 8) & 0x00FF00u;

    return rb | g;
}

/* The picture's 2 x 2 for view pixel (x, y); 0 outside it. */
static int picture(int x, int y, u32 *o0, u32 *o1)
{
    int lx = x - s_pic.x, ly = y - s_pic.y, i, j, dim;

    if (lx < 0 || ly < 0 || lx >= s_pic.w || ly >= s_pic.h) {
        return 0;
    }
    if (s_pic.lines && (ly & 1)) {
        o0[0] = o0[1] = o1[0] = o1[1] = 0;
        return 1;
    }
    dim = s_pic.dim > 0 && x >= s_pic.dim_x && x < s_pic.dim_x + s_pic.dim_w && y >= s_pic.dim_y
          && y < s_pic.dim_y + s_pic.dim_h;
    for (j = 0; j < 2; j++) {
        s32 sy = s_pic.row[2 * ly + j];
        const u32 *r0 = s_pic.pixels + (size_t)(sy >> 8) * (size_t)s_pic.width;
        const u32 *r1 = (sy >> 8) + 1 < s_pic.height ? r0 + s_pic.width : r0;
        u32 *o = j ? o1 : o0;

        for (i = 0; i < 2; i++) {
            s32 sx = s_pic.col[2 * lx + i];
            int x0 = sx >> 8, x1 = x0 + 1 < s_pic.width ? x0 + 1 : x0;
            u32 fx = (u32)sx & 0xFF, fy = (u32)sy & 0xFF, c;

            if (fx == 0 && fy == 0) {
                c = r0[x0];
            } else {
                c = lerp(lerp(r0[x0], r0[x1], fx), lerp(r1[x0], r1[x1], fx), fy);
            }
            if (dim) {
                c = lerp(0, c, (u32)(s_pic.dim * 256 / 100));
            }
            o[i] = c;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Composition                                                         */

/* A draw's image ready for the pixels: looked up once per run of pixels
 * of the same draw. */
struct ready {
    u16 op;
    int ok;
    const u8 *mask;     /* its alpha at 2x, or NULL */
    struct hd_image img;
    const struct xform *x;
    const struct blend *bl;
};

static void ready_op(struct ready *r, u16 op)
{
    const struct op *o = &s_ops[op];

    r->op = op;
    r->ok = 0;
    r->bl = NULL;
    r->mask = NULL;
    if (o->kind == HD_IMAGE) {
        int mw;

        if (!hd_pack_image(pick(o->entry), &r->img)) {
            return;
        }
        if (o->mask != 0 && ((r->mask = mask_of(o->mask, &mw)) == NULL || mw != r->img.width)) {
            return;
        }
        r->x = xform_of(r->img.palette);
        if (r->x->kind == XFORM_NONE) {
            return;
        }

    }
    if (o->table >= 0) {
        r->bl = blend_of(o->table);
        if (r->bl == NULL && o->kind == HD_FLAT_TRANS) {
            return;
        }
    }
    r->ok = 1;
}

/* The image's pixel for sub-pixel (i, j) of view pixel (x, y), or 0 with
 * alpha 0 outside it. */
static u32 sample(const struct ready *r, int x, int y, int i, int j, int index)
{
    const struct op *o = &s_ops[r->op];
    int ix = HD_SCALE * (x - o->ox) + i, iy = HD_SCALE * (y - o->oy) + j;

    if (o->mirror) {
        ix = HD_SCALE * o->fw - 1 - ix;
    }
    if (ix < 0 || iy < 0 || ix >= r->img.width || iy >= r->img.height) {
        return 0;
    }
    {
        size_t at = (size_t)iy * (size_t)r->img.width + (size_t)ix;
        u32 c;

        /* Colour 0 of an image with a colour key is no colour of its:
         * the soft edge past the frame (hd_op_covers). */
        if (index == 0 && (r->img.alpha || r->mask != NULL)) {
            index = -1;
        }
        c = xform_apply(r->x, r->img.pixels[at], index);

        if (r->mask != NULL) {
            c = (c & 0xFFFFFFu) | ((((c >> 24) * r->mask[at] + 127) / 255) << 24);
        }
        return c;
    }
}

static int s_time_us, s_time_count;

/* SANITARIUM_HD_TINT=1: the filtered pixels tinted red, the blocks green,
 * to see what the pack covers. */
static void tint(u32 *o0, u32 *o1, u32 mask)
{
    o0[0] = (o0[0] >> 1 & 0x7F7F7Fu) | mask;
    o0[1] = (o0[1] >> 1 & 0x7F7F7Fu) | mask;
    o1[0] = (o1[0] >> 1 & 0x7F7F7Fu) | mask;
    o1[1] = (o1[1] >> 1 & 0x7F7F7Fu) | mask;
}

void hd_compose(void)
{
    struct hd_layers *l = &g_hd_layers;
    struct ready top, under;
    int pitch = g_screen.pitch, w = g_screen.out_width, view_x = g_screen.view_x;
    int bx, by, i;
    clock_t start = clock();
    static int tinted = -1;

    if (s_frame == NULL) {
        return;
    }
    if (tinted < 0) {
        const char *env = getenv("SANITARIUM_HD_TINT");

        tinted = env != NULL && env[0] == '1';
    }
    if (memcmp(s_shown, g_screen.palette, sizeof(s_shown)) != 0) {
        memcpy(s_shown, g_screen.palette, sizeof(s_shown));
        s_generation++;
    }
    for (i = 0; i < 256; i++) {
        s_pal[i] = ((u32)s_shown[3 * i] << 16) | ((u32)s_shown[3 * i + 1] << 8) | s_shown[3 * i + 2];
    }
    top.op = under.op = 0;
    top.ok = under.ok = 0;
    for (by = 0; by < SCREEN_HEIGHT; by++) {
        const u8 *row = g_screen.base + (size_t)by * pitch;
        u32 *o0 = s_frame + (size_t)(HD_SCALE * by) * FRAME_WIDTH;
        u32 *o1 = o0 + FRAME_WIDTH;

        for (bx = 0; bx < w; bx++, o0 += HD_SCALE, o1 += HD_SCALE) {
            size_t at = (size_t)by * pitch + bx;
            u8 c = row[bx];
            u16 t = l->top[at];
            const struct op *o;
            int x = bx - view_x, j;

            if (t == 0 || l->shadow[at] != c) {
                if (s_pic.pixels != NULL && picture(x, by, o0, o1)) {
                    continue;
                }
                filter(bx, by, o0, o1);
                if (tinted) {
                    tint(o0, o1, 0x800000u);
                }
                continue;
            }
            o = &s_ops[t];
            if (o->kind == HD_BLOCK) {
                o0[0] = o0[1] = o1[0] = o1[1] = s_pal[c];
                if (tinted) {
                    tint(o0, o1, 0x008000u);
                }
                continue;
            }
            if (t != top.op) {
                ready_op(&top, t);
            }
            if (!top.ok) {
                filter(bx, by, o0, o1);
                if (tinted) {
                    tint(o0, o1, 0x800000u);
                }
                continue;
            }
            if (o->kind == HD_IMAGE && top.bl == NULL && !top.img.alpha && top.mask == NULL) {
                /* The usual case: an opaque image. */
                o0[0] = sample(&top, x, by, 0, 0, l->src[at]) & 0xFFFFFFu;
                o0[1] = sample(&top, x, by, 1, 0, l->src[at]) & 0xFFFFFFu;
                o1[0] = sample(&top, x, by, 0, 1, l->src[at]) & 0xFFFFFFu;
                o1[1] = sample(&top, x, by, 1, 1, l->src[at]) & 0xFFFFFFu;
                continue;
            }
            {
                u16 u = l->under[at];
                u32 flat_under = s_pal[l->under_index[at]];
                u32 *outs[4];

                outs[0] = &o0[0];
                outs[1] = &o0[1];
                outs[2] = &o1[0];
                outs[3] = &o1[1];
                if (u != 0 && u != under.op) {
                    ready_op(&under, u);
                }
                for (j = 0; j < 4; j++) {
                    int si = j & 1, sj = j >> 1;
                    u32 below = flat_under, above;

                    if (u != 0 && under.ok && s_ops[u].kind == HD_IMAGE) {
                        below = over(sample(&under, x, by, si, sj, l->under_index[at]), flat_under);
                    }
                    if (o->kind == HD_FLAT_TRANS) {
                        above = s_pal[l->src[at]] | 0xFF000000u;
                    } else {
                        above = sample(&top, x, by, si, sj, l->src[at]);
                    }
                    if (top.bl != NULL) {
                        above = (above & 0xFF000000u) | blend_apply(top.bl, above, below);
                    }
                    *outs[j] = over(above, below);
                }
            }
        }
    }
    hd_pack_tick();
    s_time_us += (int)((clock() - start) * 1000000.0 / CLOCKS_PER_SEC);
    s_time_count++;
}

int hd_compose_time_us(void)
{
    int t = s_time_count ? s_time_us / s_time_count : 0;

    s_time_us = s_time_count = 0;
    return t;
}

const u32 *hd_frame(int *width, int *height, int *pitch)
{
    *width = g_screen.out_width * HD_SCALE;
    *height = SCREEN_HEIGHT * HD_SCALE;
    *pitch = FRAME_WIDTH;
    return s_frame;
}

int hd_write_ppm(const char *path)
{
    FILE *f;
    int w, h, pitch, x, y;
    const u32 *px;

    {
        /* SANITARIUM_HD_BENCH=n: compose n times first and say how long
         * one took, for the measures in docs/hd.md. */
        const char *bench = getenv("SANITARIUM_HD_BENCH");
        int i, n = bench != NULL ? atoi(bench) : 0;

        if (n > 0) {
            hd_compose_time_us();
            for (i = 0; i < n; i++) {
                hd_compose();
            }
            printf("HD frame: %d us a composition (%d)\n", hd_compose_time_us(), n);
        }
    }
    hd_compose();
    px = hd_frame(&w, &h, &pitch);
    f = fopen(path, "wb");
    if (f == NULL || px == NULL) {
        if (f != NULL) {
            fclose(f);
        }
        return 0;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            u32 c = px[(size_t)y * pitch + x];
            u8 rgb[3];

            rgb[0] = (u8)(c >> 16);
            rgb[1] = (u8)(c >> 8);
            rgb[2] = (u8)c;
            fwrite(rgb, 3, 1, f);
        }
    }
    return fclose(f) == 0;
}
