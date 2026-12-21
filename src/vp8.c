/*
 * vp8.c - a VP8 decoder (vp8.h). Not in the original.
 *
 * Written from RFC 6386's description of the format (sections 7 to 19).
 * The constant tables come from the RFC's text (vp8_tables.h); none of
 * its reference decoder (section 20) is used. Where the text leaves a
 * value to that code, the comment says so.
 *
 * A frame is decoded in three passes:
 *   1. the frame header (section 9, 19.2) from the first partition;
 *   2. each macroblock in raster order: its modes and motion vectors
 *      (first partition, sections 11, 16, 17), its tokens (the partition
 *      of its row, section 13), its prediction (12, 18) and the residue
 *      (14) added to it. Intra prediction reads the frame before the loop
 *      filter, which runs after the whole frame (section 15: "applied to
 *      the entire frame after the summation of predictor and residue");
 *   3. the loop filter, then the reference frames are updated (9.7, 9.8).
 *
 * The planes are whole macroblocks (the size rounded up to 16) without a
 * border. A motion vector may point outside the reference frame: its
 * pixels are then read with the coordinates clamped into the plane,
 * which is the same as extending the frame's edges without end (the
 * "frame borders" of section 18.1, however far the vector reaches).
 *
 * Motion vectors are kept in eighths of a luma pixel: the stream's
 * quarter pixels, doubled (section 18.1), so that luma and chroma share
 * the eight filters of section 18.3.
 */

#include "vp8.h"

#include <stdlib.h>
#include <string.h>

/* The filters and transforms shift negative numbers right, as the RFC's
 * code does ("the right shift is assumed to propagate the sign bit"):
 * every compiler the engine is built with does. */
SAN_STATIC_ASSERT((-1 >> 1) == -1, vp8_arithmetic_shift);

/* Macroblock modes (sections 8.1, 16.2): the intra modes, then the
 * inter modes, so that one field holds either. */
enum {
    DC_PRED, V_PRED, H_PRED, TM_PRED, B_PRED,
    NEARESTMV, NEARMV, ZEROMV, NEWMV, SPLITMV
};

/* Subblock intra modes (section 11.2). */
enum {
    B_DC_PRED, B_TM_PRED, B_VE_PRED, B_HE_PRED, B_LD_PRED,
    B_RD_PRED, B_VR_PRED, B_VL_PRED, B_HD_PRED, B_HU_PRED,
    B_MODES
};

/* Reference frames (section 16.2); also the order of the loop filter's
 * reference deltas (section 9.4). */
enum { REF_INTRA, REF_LAST, REF_GOLDEN, REF_ALTREF, REF_COUNT };

/* The SPLITMV partitions (section 16.4) and the subblock modes. */
enum { SPLIT_TOP_BOTTOM, SPLIT_LEFT_RIGHT, SPLIT_QUARTERS, SPLIT_16, SPLIT_COUNT };
enum { SUB_LEFT, SUB_ABOVE, SUB_ZERO, SUB_NEW };

/* Token probabilities (section 13): by block type, band, context. */
enum {
    BLOCK_Y_AFTER_Y2,   /* luma, its DC in the Y2 block: from coefficient 1 */
    BLOCK_Y2,
    BLOCK_UV,
    BLOCK_Y_WITH_DC,    /* luma of B_PRED and SPLITMV macroblocks */
    BLOCK_TYPES
};
#define COEFF_BANDS 8
#define COEFF_CONTEXTS 3
#define TOKEN_PROBS 11
#define QINDEX_COUNT 128

/* A motion vector component's probabilities (section 17.1). */
enum { MVP_IS_SHORT, MVP_SIGN, MVP_SHORT, MVP_BITS = MVP_SHORT + 7, MV_PROBS = MVP_BITS + 10 };
#define MV_LONG_BITS 10

#define MAX_PARTITIONS 8
#define LEVEL_MAX 63
#define FRAMES 5            /* last, golden, altref, the one shown, the new one */
#define FRAME_SIZE_MAX 16383

#include "vp8_tables.h"

/* Trees (sections 8.1, 11.2, 11.4, 9.3, 13.2, 16, 17): an even entry
 * is the index of a subtree, the others the negated leaf values. */
static const s8 s_ymode_tree[8] = { -DC_PRED, 2, 4, 6, -V_PRED, -H_PRED, -TM_PRED, -B_PRED };
static const s8 s_kf_ymode_tree[8] = { -B_PRED, 2, 4, 6, -DC_PRED, -V_PRED, -H_PRED, -TM_PRED };
static const s8 s_uv_mode_tree[6] = { -DC_PRED, 2, -V_PRED, 4, -H_PRED, -TM_PRED };
static const s8 s_bmode_tree[18] = {
    -B_DC_PRED, 2, -B_TM_PRED, 4, -B_VE_PRED, 6, 8, 12, -B_HE_PRED, 10,
    -B_RD_PRED, -B_VR_PRED, -B_LD_PRED, 14, -B_VL_PRED, 16, -B_HD_PRED, -B_HU_PRED
};
static const s8 s_segment_tree[6] = { 2, 4, -0, -1, -2, -3 };
static const s8 s_mv_ref_tree[8] = { -ZEROMV, 2, -NEARESTMV, 4, -NEARMV, 6, -NEWMV, -SPLITMV };
static const s8 s_split_tree[6] = { -SPLIT_16, 2, -SPLIT_QUARTERS, 4, -SPLIT_TOP_BOTTOM, -SPLIT_LEFT_RIGHT };
static const s8 s_sub_mv_tree[6] = { -SUB_LEFT, 2, -SUB_ABOVE, 4, -SUB_ZERO, -SUB_NEW };
static const s8 s_small_mv_tree[14] = { 2, 8, 4, 6, -0, -1, -2, -3, 10, 12, -4, -5, -6, -7 };

/* Fixed probabilities (sections 11.2, 11.4, 16.1, 16.4). */
static const u8 s_kf_ymode_prob[4] = { 145, 156, 163, 128 };
static const u8 s_kf_uv_mode_prob[3] = { 142, 114, 183 };
static const u8 s_ymode_prob[4] = { 112, 86, 140, 37 };
static const u8 s_uv_mode_prob[3] = { 162, 101, 204 };
static const u8 s_bmode_prob[B_MODES - 1] = { 120, 90, 79, 133, 87, 85, 80, 111, 151 };
static const u8 s_split_probs[3] = { 110, 111, 150 };
static const u8 s_sub_mv_ref_prob[5][3] = {
    { 147, 136, 18 }, { 106, 145, 1 }, { 179, 121, 1 }, { 223, 1, 34 }, { 208, 1, 1 }
};

/* The blocks of each SPLITMV partition (section 16.4). */
static const u8 s_split_map[SPLIT_COUNT][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1 },
    { 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1 },
    { 0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 3, 3, 2, 2, 3, 3 },
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }
};
static const u8 s_split_count[SPLIT_COUNT] = { 2, 2, 4, 16 };

/* Tokens (section 13): the coefficients' order, their bands, and the
 * extra bits of the categories DCT_CAT3 .. 6, 0-terminated. */
static const u8 s_zigzag[16] = { 0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15 };
static const u8 s_bands[17] = { 0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7, 0 };
static const u8 s_cat3[] = { 173, 148, 140, 0 };
static const u8 s_cat4[] = { 176, 155, 140, 135, 0 };
static const u8 s_cat5[] = { 180, 157, 141, 134, 130, 0 };
static const u8 s_cat6[] = { 254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0 };

/* ------------------------------------------------------------------ */
/* The boolean decoder (section 7)                                     */

struct bd {
    const u8 *p, *end;
    u32 value;          /* the bits read, the next 8 compared at the top */
    int count;          /* bits loaded below the top 8 */
    u32 range;
};

/* The shift that brings a range back to 128 .. 255. */
static u8 s_norm[256];

static void bd_fill(struct bd *b)
{
    while (b->count <= 16) {
        u32 byte = b->p < b->end ? *b->p++ : 0;     /* past the end: zeros */

        b->value |= byte << (16 - b->count);
        b->count += 8;
    }
}

static void bd_init(struct bd *b, const u8 *p, size_t size)
{
    b->p = p;
    b->end = p + size;
    b->value = 0;
    b->count = -8;
    b->range = 255;
    bd_fill(b);
}

static int bd_bool(struct bd *b, int prob)
{
    u32 split = 1 + (((b->range - 1) * (u32)prob) >> 8);
    u32 big = split << 24;
    int bit, shift;

    if (b->value >= big) {
        b->range -= split;
        b->value -= big;
        bit = 1;
    } else {
        b->range = split;
        bit = 0;
    }
    shift = s_norm[b->range];
    if (b->count < shift) {
        bd_fill(b);
    }
    b->range <<= shift;
    b->value <<= shift;
    b->count -= shift;
    return bit;
}

/* L(n): n bits, the highest first. */
static int bd_literal(struct bd *b, int n)
{
    int v = 0;

    while (n-- > 0) {
        v = (v << 1) | bd_bool(b, 128);
    }
    return v;
}

/* A magnitude of n bits, then its sign. */
static int bd_signed(struct bd *b, int n)
{
    int v = bd_literal(b, n);

    return bd_bool(b, 128) ? -v : v;
}

/* An optional value: a flag, then a signed magnitude of n bits. */
static int bd_delta(struct bd *b, int n)
{
    return bd_bool(b, 128) ? bd_signed(b, n) : 0;
}

static int bd_tree(struct bd *b, const s8 *tree, const u8 *probs)
{
    int i = 0;

    while ((i = tree[i + bd_bool(b, probs[i >> 1])]) > 0) {
    }
    return -i;
}

/* ------------------------------------------------------------------ */
/* The decoder's state                                                 */

struct mv {
    s16 row, col;       /* eighths of a luma pixel */
};

struct mb_info {
    u8 mode;            /* DC_PRED .. SPLITMV */
    u8 uv_mode;
    u8 ref;             /* REF_INTRA .. REF_ALTREF */
    u8 segment;         /* kept between frames when the map is not updated */
    u8 skip;            /* mb_skip_coeff: no tokens */
    u8 coeffs;          /* a block had tokens */
    u8 level;           /* the loop filter's level */
    u8 bmodes[16];      /* the subblock modes, for the key frames' contexts */
    struct mv mv;       /* the macroblock's; block 15's with SPLITMV */
    struct mv bmv[16];  /* each block's, with SPLITMV */
};

/* The probabilities that persist from frame to frame (section 9.9). */
struct probs {
    u8 coeff[BLOCK_TYPES][COEFF_BANDS][COEFF_CONTEXTS][TOKEN_PROBS];
    u8 mv[2][MV_PROBS];
    u8 ymode[4];
    u8 uv_mode[3];
};

/* A block type's DC and AC factors. */
struct dequant {
    s16 y1[2], y2[2], uv[2];
};

struct frame {
    u8 *y, *u, *v;
};

struct vp8 {
    int width, height;          /* visible */
    int mbw, mbh, mb_stride;
    int y_stride, uv_stride;    /* also the planes' widths (whole macroblocks) */
    int key, version, show;
    int have_key;

    u8 *memory[FRAMES];
    struct frame frames[FRAMES];
    int last, golden, altref, shown, cur;

    struct mb_info *mb_memory;  /* (mbw + 1) x (mbh + 1): a border row and column of zeros */
    struct mb_info *mbs;        /* the first macroblock */
    u8 (*above_ctx)[9];         /* the tokens' contexts: Y 0..3, U 4..5, V 6..7, Y2 8 */
    u8 left_ctx[9];

    struct probs probs, saved;
    int refresh_probs;

    /* Segmentation (sections 9.3, 10) */
    int seg_enabled, seg_update_map, seg_absolute;
    int seg_quant[4], seg_level[4];
    u8 seg_probs[3];

    /* Loop filter (sections 9.4, 15) */
    int filter_simple, level, sharpness;
    int lf_deltas;
    int ref_delta[REF_COUNT], mode_delta[4];

    /* Quantizer (section 9.6) */
    int q, q_y1_dc, q_y2_dc, q_y2_ac, q_uv_dc, q_uv_ac;
    struct dequant dq[4];

    int sign_bias[REF_COUNT];
    int refresh_golden, refresh_altref, refresh_last;
    int copy_golden, copy_altref;      /* 1: from the last frame, 2: from the other one */
    int prob_skip, prob_intra, prob_last, prob_golden;

    struct bd header;
    struct bd parts[MAX_PARTITIONS];
    int part_count;
};

/* ------------------------------------------------------------------ */
/* Frame buffers                                                       */

static void free_frames(struct vp8 *d)
{
    int i;

    for (i = 0; i < FRAMES; i++) {
        free(d->memory[i]);
        d->memory[i] = NULL;
    }
    free(d->mb_memory);
    free(d->above_ctx);
    d->mb_memory = NULL;
    d->mbs = NULL;
    d->above_ctx = NULL;
}

static int alloc_frames(struct vp8 *d, int width, int height)
{
    size_t y_size, uv_size;
    int i;

    free_frames(d);
    d->width = width;
    d->height = height;
    d->mbw = (width + 15) / 16;
    d->mbh = (height + 15) / 16;
    d->mb_stride = d->mbw + 1;
    d->y_stride = d->mbw * 16;
    d->uv_stride = d->mbw * 8;
    y_size = (size_t)d->y_stride * (size_t)(d->mbh * 16);
    uv_size = (size_t)d->uv_stride * (size_t)(d->mbh * 8);
    for (i = 0; i < FRAMES; i++) {
        d->memory[i] = malloc(y_size + 2 * uv_size);
        if (d->memory[i] == NULL) {
            free_frames(d);
            return 0;
        }
        d->frames[i].y = d->memory[i];
        d->frames[i].u = d->memory[i] + y_size;
        d->frames[i].v = d->memory[i] + y_size + uv_size;
    }
    d->mb_memory = calloc((size_t)d->mb_stride * (size_t)(d->mbh + 1), sizeof(struct mb_info));
    d->above_ctx = malloc((size_t)d->mbw * sizeof(*d->above_ctx));
    if (d->mb_memory == NULL || d->above_ctx == NULL) {
        free_frames(d);
        return 0;
    }
    d->mbs = d->mb_memory + d->mb_stride + 1;
    d->last = d->golden = d->altref = d->shown = d->cur = -1;
    return 1;
}

/* A buffer no reference and not the frame shown holds. */
static int free_frame(const struct vp8 *d)
{
    int i;

    for (i = 0; i < FRAMES; i++) {
        if (i != d->last && i != d->golden && i != d->altref && i != d->shown) {
            return i;
        }
    }
    return 0;
}

struct vp8 *vp8_open(void)
{
    struct vp8 *d = calloc(1, sizeof(*d));
    int r;

    if (d == NULL) {
        return NULL;
    }
    for (r = 1; r < 256; r++) {
        int n = 0;

        while ((r << n) < 128) {
            n++;
        }
        s_norm[r] = (u8)n;
    }
    d->last = d->golden = d->altref = d->shown = d->cur = -1;
    return d;
}

void vp8_close(struct vp8 *d)
{
    if (d != NULL) {
        free_frames(d);
        free(d);
    }
}

/* ------------------------------------------------------------------ */
/* The frame header (sections 9, 19.2)                                 */

int vp8_frame_info(const u8 *data, size_t size, int *key, int *width, int *height)
{
    u32 tag;

    if (size < 3) {
        return 0;
    }
    tag = (u32)data[0] | ((u32)data[1] << 8) | ((u32)data[2] << 16);
    *key = !(tag & 1);
    *width = *height = 0;
    if (*key) {
        if (size < 10 || data[3] != 0x9D || data[4] != 0x01 || data[5] != 0x2A) {
            return 0;
        }
        /* The top two bits are an upscaling hint, for the player. */
        *width = rd_u16(data + 6) & 0x3FFF;
        *height = rd_u16(data + 8) & 0x3FFF;
    }
    return 1;
}

static int clamp_q(int q)
{
    return SAN_CLAMP(q, 0, QINDEX_COUNT - 1);
}

/* The six factors of each segment (section 14.1). The Y2 and chroma
 * scaling is not in the RFC's text; it is its reference decoder's
 * (section 20.4, dequant_init) and libvpx's: Y2 DC twice the table, Y2
 * AC 155/100 of it and at least 8, chroma DC at most 132. */
static void setup_dequant(struct vp8 *d)
{
    int s;

    for (s = 0; s < (d->seg_enabled ? 4 : 1); s++) {
        int q = d->q;
        struct dequant *f = &d->dq[s];

        if (d->seg_enabled) {
            q = d->seg_absolute ? d->seg_quant[s] : q + d->seg_quant[s];
        }
        q = clamp_q(q);
        f->y1[0] = s_dc_q[clamp_q(q + d->q_y1_dc)];
        f->y1[1] = s_ac_q[q];
        f->y2[0] = (s16)(s_dc_q[clamp_q(q + d->q_y2_dc)] * 2);
        f->y2[1] = (s16)SAN_MAX(s_ac_q[clamp_q(q + d->q_y2_ac)] * 155 / 100, 8);
        f->uv[0] = (s16)SAN_MIN(s_dc_q[clamp_q(q + d->q_uv_dc)], 132);
        f->uv[1] = s_ac_q[clamp_q(q + d->q_uv_ac)];
    }
}

/* Section 9.3 and 19.2's update_segmentation(). */
static void read_segmentation(struct vp8 *d, struct bd *b)
{
    int i;

    d->seg_enabled = bd_bool(b, 128);
    d->seg_update_map = 0;
    if (!d->seg_enabled) {
        return;
    }
    d->seg_update_map = bd_bool(b, 128);
    if (bd_bool(b, 128)) {      /* update_segment_feature_data */
        d->seg_absolute = bd_bool(b, 128);
        for (i = 0; i < 4; i++) {
            d->seg_quant[i] = bd_delta(b, 7);
        }
        for (i = 0; i < 4; i++) {
            d->seg_level[i] = bd_delta(b, 6);
        }
    }
    if (d->seg_update_map) {
        for (i = 0; i < 3; i++) {
            d->seg_probs[i] = (u8)(bd_bool(b, 128) ? bd_literal(b, 8) : 255);
        }
    }
}

/* Section 9.4 and 19.2's mb_lf_adjustments(): a delta not sent keeps
 * its value. */
static void read_lf_deltas(struct vp8 *d, struct bd *b)
{
    int i;

    d->lf_deltas = bd_bool(b, 128);
    if (d->lf_deltas && bd_bool(b, 128)) {
        for (i = 0; i < REF_COUNT; i++) {
            if (bd_bool(b, 128)) {
                d->ref_delta[i] = bd_signed(b, 6);
            }
        }
        for (i = 0; i < 4; i++) {
            if (bd_bool(b, 128)) {
                d->mode_delta[i] = bd_signed(b, 6);
            }
        }
    }
}

/* The token partitions (section 9.5): their sizes in 3 bytes each after
 * the first partition, the last one taking the rest. */
static int setup_partitions(struct vp8 *d, const u8 *data, size_t size)
{
    size_t sizes = 3 * (size_t)(d->part_count - 1), at;
    int i;

    if (size < sizes) {
        return 0;
    }
    at = sizes;
    for (i = 0; i < d->part_count; i++) {
        size_t n = size - at;

        if (i < d->part_count - 1) {
            n = (size_t)data[3 * i] | ((size_t)data[3 * i + 1] << 8) | ((size_t)data[3 * i + 2] << 16);
            if (n > size - at) {
                return 0;
            }
        }
        bd_init(&d->parts[i], data + at, n);
        at += n;
    }
    return 1;
}

static void read_header(struct vp8 *d, struct bd *b)
{
    int i, j, k, l, copy_golden = 0, copy_altref = 0;
    int refresh_golden = 1, refresh_altref = 1, refresh_last = 1;

    if (d->key) {
        bd_literal(b, 2);       /* color_space, clamping_type: we always clamp */
    }
    read_segmentation(d, b);
    d->filter_simple = bd_bool(b, 128);
    d->level = bd_literal(b, 6);
    d->sharpness = bd_literal(b, 3);
    read_lf_deltas(d, b);
    d->part_count = 1 << bd_literal(b, 2);
    d->q = bd_literal(b, 7);
    d->q_y1_dc = bd_delta(b, 4);
    d->q_y2_dc = bd_delta(b, 4);
    d->q_y2_ac = bd_delta(b, 4);
    d->q_uv_dc = bd_delta(b, 4);
    d->q_uv_ac = bd_delta(b, 4);
    if (!d->key) {
        refresh_golden = bd_bool(b, 128);
        refresh_altref = bd_bool(b, 128);
        if (!refresh_golden) {
            copy_golden = bd_literal(b, 2);
        }
        if (!refresh_altref) {
            copy_altref = bd_literal(b, 2);
        }
        d->sign_bias[REF_GOLDEN] = bd_bool(b, 128);
        d->sign_bias[REF_ALTREF] = bd_bool(b, 128);
    }
    d->refresh_probs = bd_bool(b, 128);
    if (!d->key) {
        refresh_last = bd_bool(b, 128);
    }
    /* Updates without refresh_entropy_probs last one frame: the
     * probabilities are put back after it. */
    if (!d->refresh_probs) {
        d->saved = d->probs;
    }
    for (i = 0; i < BLOCK_TYPES; i++) {
        for (j = 0; j < COEFF_BANDS; j++) {
            for (k = 0; k < COEFF_CONTEXTS; k++) {
                for (l = 0; l < TOKEN_PROBS; l++) {
                    if (bd_bool(b, s_coeff_update_probs[i][j][k][l])) {
                        d->probs.coeff[i][j][k][l] = (u8)bd_literal(b, 8);
                    }
                }
            }
        }
    }
    d->prob_skip = bd_bool(b, 128) ? bd_literal(b, 8) : -1;
    if (!d->key) {
        d->prob_intra = bd_literal(b, 8);
        d->prob_last = bd_literal(b, 8);
        d->prob_golden = bd_literal(b, 8);
        if (bd_bool(b, 128)) {
            for (i = 0; i < 4; i++) {
                d->probs.ymode[i] = (u8)bd_literal(b, 8);
            }
        }
        if (bd_bool(b, 128)) {
            for (i = 0; i < 3; i++) {
                d->probs.uv_mode[i] = (u8)bd_literal(b, 8);
            }
        }
        for (i = 0; i < 2; i++) {
            for (j = 0; j < MV_PROBS; j++) {
                if (bd_bool(b, s_mv_update_probs[i][j])) {
                    int x = bd_literal(b, 7);

                    d->probs.mv[i][j] = (u8)(x ? x << 1 : 1);
                }
            }
        }
    }
    d->refresh_golden = refresh_golden;
    d->refresh_altref = refresh_altref;
    d->refresh_last = refresh_last;
    d->copy_golden = copy_golden;
    d->copy_altref = copy_altref;
}

/* ------------------------------------------------------------------ */
/* Modes and motion vectors (sections 11, 16, 17)                      */

static int mv_equal(struct mv a, struct mv b)
{
    return a.row == b.row && a.col == b.col;
}

static int mv_is_zero(struct mv a)
{
    return a.row == 0 && a.col == 0;
}

/* The 16 x 16 mode's subblock mode, for the key frames' contexts. */
static u8 implied_bmode(int mode)
{
    switch (mode) {
    case V_PRED:
        return B_VE_PRED;
    case H_PRED:
        return B_HE_PRED;
    case TM_PRED:
        return B_TM_PRED;
    default:
        return B_DC_PRED;
    }
}

/* Section 17.1: a component, in quarter pixels. */
static int read_mv_component(struct bd *b, const u8 *p)
{
    int a = 0, i;

    if (bd_bool(b, p[MVP_IS_SHORT])) {
        for (i = 0; i < 3; i++) {
            a += bd_bool(b, p[MVP_BITS + i]) << i;
        }
        for (i = MV_LONG_BITS - 1; i > 3; i--) {
            a += bd_bool(b, p[MVP_BITS + i]) << i;
        }
        /* At least 8 when coded long: bit 3 is implicit below 16. */
        if (!(a & 0xFFF0) || bd_bool(b, p[MVP_BITS + 3])) {
            a += 8;
        }
    } else {
        a = bd_tree(b, s_small_mv_tree, p + MVP_SHORT);
    }
    return a && bd_bool(b, p[MVP_SIGN]) ? -a : a;
}

/* A vector, row first, in eighths of a pixel. */
static struct mv read_mv(struct vp8 *d, struct bd *b)
{
    struct mv v;
    int row = read_mv_component(b, d->probs.mv[0]);
    int col = read_mv_component(b, d->probs.mv[1]);

    v.row = (s16)(row * 2);
    v.col = (s16)(col * 2);
    return v;
}

static struct mv mv_add(struct mv a, struct mv b)
{
    struct mv v;

    v.row = (s16)(a.row + b.row);
    v.col = (s16)(a.col + b.col);
    return v;
}

/* Section 16.3's vp8_clamp_mv: within 16 pixels beyond the frame's
 * edges (in eighths of a pixel). */
static struct mv clamp_mv(const struct vp8 *d, struct mv v, int mx, int my)
{
    int left = -(mx * 16 + 16) * 8, right = (d->mbw - mx) * 16 * 8;
    int top = -(my * 16 + 16) * 8, bottom = (d->mbh - my) * 16 * 8;

    v.col = (s16)SAN_CLAMP(v.col, left, right);
    v.row = (s16)SAN_CLAMP(v.row, top, bottom);
    return v;
}

/* Section 16.3's mv_bias: a neighbour's vector, its sign turned when
 * its reference's sign bias is not ours. */
static struct mv mv_bias(const struct vp8 *d, const struct mb_info *n, int ref)
{
    struct mv v = n->mv;

    if (d->sign_bias[n->ref] != d->sign_bias[ref]) {
        v.row = (s16)-v.row;
        v.col = (s16)-v.col;
    }
    return v;
}

enum { CNT_ZERO, CNT_NEAREST, CNT_NEAR, CNT_SPLIT };

/* Section 16.3's vp8_find_near_mvs: the census of the macroblocks
 * above, left and above left (the border's are intra). out[0] is the
 * best vector, out[1] the nearest, out[2] the near one, clamped. */
static void find_near_mvs(const struct vp8 *d, const struct mb_info *mb, int mx, int my, int ref,
                          struct mv out[3], int cnt[4])
{
    const struct mb_info *above = mb - d->mb_stride, *left = mb - 1, *above_left = above - 1;
    const struct mb_info *n[3];
    static const int weight[3] = { 2, 2, 1 };
    struct mv mvs[4];
    int at = 0, i;

    n[0] = above;
    n[1] = left;
    n[2] = above_left;
    memset(mvs, 0, sizeof(mvs));
    cnt[0] = cnt[1] = cnt[2] = cnt[3] = 0;
    for (i = 0; i < 3; i++) {
        if (n[i]->ref == REF_INTRA) {
            continue;
        }
        if (mv_is_zero(n[i]->mv)) {
            cnt[CNT_ZERO] += weight[i];
        } else {
            struct mv v = mv_bias(d, n[i], ref);

            if (at == 0 || !mv_equal(v, mvs[at])) {
                mvs[++at] = v;
            }
            cnt[at] += weight[i];
        }
    }
    /* Three different vectors: the third may join the nearest. */
    if (cnt[CNT_SPLIT] && mv_equal(mvs[at], mvs[CNT_NEAREST])) {
        cnt[CNT_NEAREST] += 1;
    }
    cnt[CNT_SPLIT] = (above->mode == SPLITMV) * 2 + (left->mode == SPLITMV) * 2
                     + (above_left->mode == SPLITMV);
    if (cnt[CNT_NEAR] > cnt[CNT_NEAREST]) {
        struct mv t = mvs[CNT_NEAREST];
        int c = cnt[CNT_NEAREST];

        cnt[CNT_NEAREST] = cnt[CNT_NEAR];
        cnt[CNT_NEAR] = c;
        mvs[CNT_NEAREST] = mvs[CNT_NEAR];
        mvs[CNT_NEAR] = t;
    }
    if (cnt[CNT_NEAREST] >= cnt[CNT_ZERO]) {
        mvs[CNT_ZERO] = mvs[CNT_NEAREST];
    }
    for (i = 0; i < 3; i++) {
        out[i] = clamp_mv(d, mvs[i], mx, my);
    }
}

/* Section 16.4's vp8_mvCont. */
static int sub_mv_context(struct mv left, struct mv above)
{
    int lez = mv_is_zero(left), aez = mv_is_zero(above), lea = mv_equal(left, above);

    if (lea && lez) {
        return 4;
    }
    if (lea) {
        return 3;
    }
    if (aez) {
        return 2;
    }
    if (lez) {
        return 1;
    }
    return 0;
}

/* Section 16.4: the partition, then a mode for each part, its vector
 * given to the part's blocks. The vectors are not clamped. */
static void read_split(struct vp8 *d, struct bd *b, struct mb_info *mb, struct mv best)
{
    const struct mb_info *above = mb - d->mb_stride, *left = mb - 1;
    int part = bd_tree(b, s_split_tree, s_split_probs), j, k;

    for (j = 0; j < s_split_count[part]; j++) {
        struct mv lv, av, v;

        for (k = 0; s_split_map[part][k] != j; k++) {
        }
        if (k & 3) {
            lv = mb->bmv[k - 1];
        } else {
            lv = left->mode == SPLITMV ? left->bmv[k + 3] : left->mv;
        }
        if (k >= 4) {
            av = mb->bmv[k - 4];
        } else {
            av = above->mode == SPLITMV ? above->bmv[k + 12] : above->mv;
        }
        switch (bd_tree(b, s_sub_mv_tree, s_sub_mv_ref_prob[sub_mv_context(lv, av)])) {
        case SUB_LEFT:
            v = lv;
            break;
        case SUB_ABOVE:
            v = av;
            break;
        case SUB_ZERO:
            v.row = v.col = 0;
            break;
        default:
            v = mv_add(read_mv(d, b), best);
            break;
        }
        for (k = 0; k < 16; k++) {
            if (s_split_map[part][k] == j) {
                mb->bmv[k] = v;
            }
        }
    }
    mb->mv = mb->bmv[15];
}

static void read_intra_modes(struct vp8 *d, struct bd *b, struct mb_info *mb)
{
    const struct mb_info *above = mb - d->mb_stride, *left = mb - 1;
    int i;

    mb->ref = REF_INTRA;
    mb->mv.row = mb->mv.col = 0;
    if (d->key) {
        mb->mode = (u8)bd_tree(b, s_kf_ymode_tree, s_kf_ymode_prob);
    } else {
        mb->mode = (u8)bd_tree(b, s_ymode_tree, d->probs.ymode);
    }
    if (mb->mode == B_PRED) {
        for (i = 0; i < 16; i++) {
            if (d->key) {
                /* Section 11.3: by the modes above and left. */
                int a = i < 4 ? above->bmodes[i + 12] : mb->bmodes[i - 4];
                int l = (i & 3) ? mb->bmodes[i - 1] : left->bmodes[i + 3];

                mb->bmodes[i] = (u8)bd_tree(b, s_bmode_tree, s_kf_bmode_prob[a][l]);
            } else {
                mb->bmodes[i] = (u8)bd_tree(b, s_bmode_tree, s_bmode_prob);
            }
        }
    } else {
        memset(mb->bmodes, implied_bmode(mb->mode), sizeof(mb->bmodes));
    }
    mb->uv_mode = (u8)bd_tree(b, s_uv_mode_tree, d->key ? s_kf_uv_mode_prob : d->probs.uv_mode);
}

/* Section 19.3's macroblock_header(). */
static void read_modes(struct vp8 *d, struct mb_info *mb, int mx, int my)
{
    struct bd *b = &d->header;

    if (d->seg_update_map) {
        mb->segment = (u8)bd_tree(b, s_segment_tree, d->seg_probs);
    } else if (d->key) {
        mb->segment = 0;
    }
    mb->skip = (u8)(d->prob_skip >= 0 ? bd_bool(b, d->prob_skip) : 0);
    if (d->key || !bd_bool(b, d->prob_intra)) {
        read_intra_modes(d, b, mb);
        return;
    }
    mb->ref = (u8)(bd_bool(b, d->prob_last) ? bd_bool(b, d->prob_golden) ? REF_ALTREF : REF_GOLDEN
                                             : REF_LAST);
    mb->uv_mode = DC_PRED;
    {
        struct mv near[3];
        int cnt[4], i;
        u8 p[4];

        find_near_mvs(d, mb, mx, my, mb->ref, near, cnt);
        for (i = 0; i < 4; i++) {
            p[i] = s_mode_contexts[cnt[i]][i];
        }
        mb->mode = (u8)bd_tree(b, s_mv_ref_tree, p);
        switch (mb->mode) {
        case NEARESTMV:
            mb->mv = near[CNT_NEAREST];
            break;
        case NEARMV:
            mb->mv = near[CNT_NEAR];
            break;
        case ZEROMV:
            mb->mv.row = mb->mv.col = 0;
            break;
        case NEWMV:
            /* Section 18.1: clamped again (a no-op for libvpx's
             * streams, whose search stays within the same bounds). */
            mb->mv = clamp_mv(d, mv_add(read_mv(d, b), near[CNT_ZERO]), mx, my);
            break;
        default:
            read_split(d, b, mb, near[CNT_ZERO]);
            break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Tokens (section 13)                                                 */

/* A block's tokens, dequantized into `out` (natural order). Returns 0
 * when it has none, else the position after the last one (16 at most). */
static int read_block(struct bd *b, const u8 (*probs)[COEFF_CONTEXTS][TOKEN_PROBS], int i, int ctx,
                      const s16 *dq, s16 *out)
{
    const u8 *p = probs[s_bands[i]][ctx];

    if (!bd_bool(b, p[0])) {
        return 0;               /* dct_eob at once */
    }
    for (;;) {
        int v;

        while (!bd_bool(b, p[1])) {         /* DCT_0: no dct_eob after it */
            if (++i == 16) {
                return 16;
            }
            p = probs[s_bands[i]][0];
        }
        if (!bd_bool(b, p[2])) {
            v = 1;
            ctx = 1;
        } else {
            if (!bd_bool(b, p[3])) {
                if (!bd_bool(b, p[4])) {
                    v = 2;
                } else {
                    v = 3 + bd_bool(b, p[5]);
                }
            } else if (!bd_bool(b, p[6])) {
                if (!bd_bool(b, p[7])) {
                    v = 5 + bd_bool(b, 159);                /* DCT_CAT1 */
                } else {
                    v = 7 + 2 * bd_bool(b, 165);            /* DCT_CAT2 */
                    v += bd_bool(b, 145);
                }
            } else {
                const u8 *cat;
                int base, k;

                if (!bd_bool(b, p[8])) {
                    if (!bd_bool(b, p[9])) {
                        cat = s_cat3;
                        base = 11;
                    } else {
                        cat = s_cat4;
                        base = 19;
                    }
                } else if (!bd_bool(b, p[10])) {
                    cat = s_cat5;
                    base = 35;
                } else {
                    cat = s_cat6;
                    base = 67;
                }
                v = 0;
                for (k = 0; cat[k] != 0; k++) {
                    v = 2 * v + bd_bool(b, cat[k]);
                }
                v += base;
            }
            ctx = 2;
        }
        if (bd_bool(b, 128)) {
            v = -v;
        }
        /* Stored as 16 bit, as section 14.1 says. */
        out[s_zigzag[i]] = (s16)(v * dq[i > 0]);
        if (++i == 16) {
            return 16;
        }
        p = probs[s_bands[i]][ctx];
        if (!bd_bool(b, p[0])) {
            return i;
        }
    }
}

/* Section 19.3's residual_data(): blocks 0..15 Y, 16..19 U, 20..23 V,
 * 24 Y2. Sets mb->coeffs. */
static void read_tokens(struct vp8 *d, struct bd *b, struct mb_info *mb, int mx, s16 (*coeffs)[16],
                        int *nz)
{
    u8 *above = d->above_ctx[mx], *left = d->left_ctx;
    int y2 = mb->mode != B_PRED && mb->mode != SPLITMV;
    const struct dequant *q = &d->dq[d->seg_enabled ? mb->segment : 0];
    int i, first = 0, type = BLOCK_Y_WITH_DC, any = 0;

    if (mb->skip) {
        memset(above, 0, 8);
        memset(left, 0, 8);
        if (y2) {
            above[8] = left[8] = 0;
        }
        mb->coeffs = 0;
        return;
    }
    if (y2) {
        nz[24] = read_block(b, d->probs.coeff[BLOCK_Y2], 0, above[8] + left[8], q->y2, coeffs[24]);
        above[8] = left[8] = nz[24] > 0;
        any |= nz[24];
        first = 1;
        type = BLOCK_Y_AFTER_Y2;
    }
    for (i = 0; i < 16; i++) {
        int x = i & 3, y = i >> 2;

        nz[i] = read_block(b, d->probs.coeff[type], first, above[x] + left[y], q->y1, coeffs[i]);
        above[x] = left[y] = nz[i] > 0;
        any |= nz[i];
    }
    for (i = 16; i < 24; i++) {
        int k = i - 16, plane = k >> 2, x = 4 + 2 * plane + (k & 1), y = 4 + 2 * plane + ((k >> 1) & 1);

        nz[i] = read_block(b, d->probs.coeff[BLOCK_UV], 0, above[x] + left[y], q->uv, coeffs[i]);
        above[x] = left[y] = nz[i] > 0;
        any |= nz[i];
    }
    mb->coeffs = any != 0;
}

/* ------------------------------------------------------------------ */
/* Inverse transforms (section 14)                                     */

static u8 clamp255(int v)
{
    return (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* Section 14.3: the WHT; out[i] is block i's DC. */
static void inverse_wht(const s16 *in, s16 *out)
{
    s16 t[16];
    int i;

    for (i = 0; i < 4; i++) {
        int a1 = in[i] + in[12 + i], b1 = in[4 + i] + in[8 + i];
        int c1 = in[4 + i] - in[8 + i], d1 = in[i] - in[12 + i];

        t[i] = (s16)(a1 + b1);
        t[4 + i] = (s16)(c1 + d1);
        t[8 + i] = (s16)(a1 - b1);
        t[12 + i] = (s16)(d1 - c1);
    }
    for (i = 0; i < 4; i++) {
        const s16 *r = t + 4 * i;
        int a1 = r[0] + r[3], b1 = r[1] + r[2], c1 = r[1] - r[2], d1 = r[0] - r[3];

        out[4 * i] = (s16)((a1 + b1 + 3) >> 3);
        out[4 * i + 1] = (s16)((c1 + d1 + 3) >> 3);
        out[4 * i + 2] = (s16)((a1 - b1 + 3) >> 3);
        out[4 * i + 3] = (s16)((d1 - c1 + 3) >> 3);
    }
}

#define COS_MINUS_1 20091   /* sqrt(2) * cos(pi / 8) - 1, in 1/65536 */
#define SIN_SQRT2 35468     /* sqrt(2) * sin(pi / 8), in 1/65536 */

/* Section 14.4: the DCT, its residue added to the prediction. */
static void inverse_dct_add(const s16 *in, u8 *dst, int stride)
{
    s16 t[16];
    int i;

    for (i = 0; i < 4; i++) {
        int a1 = in[i] + in[8 + i], b1 = in[i] - in[8 + i];
        int c1 = ((in[4 + i] * SIN_SQRT2) >> 16) - (in[12 + i] + ((in[12 + i] * COS_MINUS_1) >> 16));
        int d1 = (in[4 + i] + ((in[4 + i] * COS_MINUS_1) >> 16)) + ((in[12 + i] * SIN_SQRT2) >> 16);

        t[i] = (s16)(a1 + d1);
        t[12 + i] = (s16)(a1 - d1);
        t[4 + i] = (s16)(b1 + c1);
        t[8 + i] = (s16)(b1 - c1);
    }
    for (i = 0; i < 4; i++) {
        const s16 *r = t + 4 * i;
        u8 *o = dst + (size_t)i * (size_t)stride;
        int a1 = r[0] + r[2], b1 = r[0] - r[2];
        int c1 = ((r[1] * SIN_SQRT2) >> 16) - (r[3] + ((r[3] * COS_MINUS_1) >> 16));
        int d1 = (r[1] + ((r[1] * COS_MINUS_1) >> 16)) + ((r[3] * SIN_SQRT2) >> 16);

        o[0] = clamp255(o[0] + (s16)((a1 + d1 + 4) >> 3));
        o[3] = clamp255(o[3] + (s16)((a1 - d1 + 4) >> 3));
        o[1] = clamp255(o[1] + (s16)((b1 + c1 + 4) >> 3));
        o[2] = clamp255(o[2] + (s16)((b1 - c1 + 4) >> 3));
    }
}

/* A block with only its DC: the same as the whole transform. */
static void inverse_dc_add(int dc, u8 *dst, int stride)
{
    int v = (s16)((dc + 4) >> 3), i, j;

    for (j = 0; j < 4; j++) {
        u8 *o = dst + (size_t)j * (size_t)stride;

        for (i = 0; i < 4; i++) {
            o[i] = clamp255(o[i] + v);
        }
    }
}

/* A block's residue: none, its DC only, or the whole transform. */
static void add_residue(const s16 *c, int coded, u8 *dst, int stride)
{
    if (coded) {
        inverse_dct_add(c, dst, stride);
    } else if (c[0] != 0) {
        inverse_dc_add(c[0], dst, stride);
    }
}

/* ------------------------------------------------------------------ */
/* Intra prediction (section 12)                                       */

/* The edges round a block, in a buffer of EDGE_STRIDE: row 0 the row
 * above (from column 1; column 0 the pixel above left), column 0 the
 * column left (from row 1). The block is predicted and rebuilt inside
 * it, from (1, 1). Outside the frame, the row above is 127 and the
 * column left 129 (sections 12.2, 12.3). */
#define EDGE_STRIDE 32

static void load_edges(const u8 *plane, int stride, int x, int y, int size, int right, int last_col,
                       u8 *e)
{
    int i;

    if (y == 0) {
        memset(e, 127, (size_t)(1 + size + right));
    } else {
        const u8 *above = plane + (size_t)(y - 1) * (size_t)stride + x;

        e[0] = x > 0 ? above[-1] : 129;
        memcpy(e + 1, above, (size_t)size);
        for (i = 0; i < right; i++) {
            /* Right of the frame: the last pixel of the row above. */
            e[1 + size + i] = last_col ? above[size - 1] : above[size + i];
        }
    }
    for (i = 0; i < size; i++) {
        e[(i + 1) * EDGE_STRIDE] = x > 0 ? plane[(size_t)(y + i) * (size_t)stride + x - 1] : 129;
    }
}

/* DC_PRED, V_PRED, H_PRED, TM_PRED of a 16 x 16 or 8 x 8 block. DC_PRED
 * averages the edges inside the frame, else is 128. */
static void predict_block(u8 *e, int size, int mode, int have_above, int have_left)
{
    const u8 *a = e + 1;
    int i, j, dc = 128;

    if (mode == DC_PRED && (have_above || have_left)) {
        int sum = 0, shift = size == 16 ? 3 : 2;

        if (have_above) {
            for (i = 0; i < size; i++) {
                sum += a[i];
            }
            shift++;
        }
        if (have_left) {
            for (i = 0; i < size; i++) {
                sum += e[(i + 1) * EDGE_STRIDE];
            }
            shift++;
        }
        dc = (sum + (1 << (shift - 1))) >> shift;
    }
    for (j = 0; j < size; j++) {
        u8 *row = e + (j + 1) * EDGE_STRIDE + 1;
        int l = row[-1];

        switch (mode) {
        case V_PRED:
            memcpy(row, a, (size_t)size);
            break;
        case H_PRED:
            memset(row, l, (size_t)size);
            break;
        case TM_PRED:
            for (i = 0; i < size; i++) {
                row[i] = clamp255(l + a[i] - e[0]);
            }
            break;
        default:
            memset(row, dc, (size_t)size);
            break;
        }
    }
}

static int avg2(int x, int y)
{
    return (x + y + 1) >> 1;
}

static int avg3(int x, int y, int z)
{
    return (x + y + y + z + 2) >> 2;
}

/* Section 12.3's subblock_intra_predict: b at (1, 1) of its edges, `a`
 * the row above it (a[-1] above left, a[4..7] above right), `l` the
 * column left, `s` the buffer's stride. */
static void predict_subblock(u8 *b, int s, int mode)
{
    const u8 *a = b - s;
    int l[4], e[9], i, j;
    u8 p[4][4];

    for (i = 0; i < 4; i++) {
        l[i] = b[i * s - 1];
    }
    /* The edge, from the bottom of the column left to the right of the
     * row above. */
    e[0] = l[3];
    e[1] = l[2];
    e[2] = l[1];
    e[3] = l[0];
    e[4] = a[-1];
    e[5] = a[0];
    e[6] = a[1];
    e[7] = a[2];
    e[8] = a[3];
    switch (mode) {
    case B_DC_PRED: {
        int v = 4;

        for (i = 0; i < 4; i++) {
            v += a[i] + l[i];
        }
        memset(p, v >> 3, sizeof(p));
        break;
    }
    case B_TM_PRED:
        for (j = 0; j < 4; j++) {
            for (i = 0; i < 4; i++) {
                p[j][i] = clamp255(l[j] + a[i] - a[-1]);
            }
        }
        break;
    case B_VE_PRED:
        for (i = 0; i < 4; i++) {
            p[0][i] = p[1][i] = p[2][i] = p[3][i] = (u8)avg3(a[i - 1], a[i], a[i + 1]);
        }
        break;
    case B_HE_PRED:
        memset(p[0], avg3(a[-1], l[0], l[1]), 4);
        memset(p[1], avg3(l[0], l[1], l[2]), 4);
        memset(p[2], avg3(l[1], l[2], l[3]), 4);
        memset(p[3], avg3(l[2], l[3], l[3]), 4);
        break;
    case B_LD_PRED:
        for (j = 0; j < 4; j++) {
            for (i = 0; i < 4; i++) {
                int k = i + j;

                p[j][i] = (u8)(k < 6 ? avg3(a[k], a[k + 1], a[k + 2]) : avg3(a[6], a[7], a[7]));
            }
        }
        break;
    case B_RD_PRED:
        for (j = 0; j < 4; j++) {
            for (i = 0; i < 4; i++) {
                int k = 4 - j + i;     /* e[k] is on the pixel's diagonal */

                p[j][i] = (u8)avg3(e[k - 1], e[k], e[k + 1]);
            }
        }
        break;
    case B_VR_PRED:
        p[3][0] = (u8)avg3(e[1], e[2], e[3]);
        p[2][0] = (u8)avg3(e[2], e[3], e[4]);
        p[3][1] = p[1][0] = (u8)avg3(e[3], e[4], e[5]);
        p[2][1] = p[0][0] = (u8)avg2(e[4], e[5]);
        p[3][2] = p[1][1] = (u8)avg3(e[4], e[5], e[6]);
        p[2][2] = p[0][1] = (u8)avg2(e[5], e[6]);
        p[3][3] = p[1][2] = (u8)avg3(e[5], e[6], e[7]);
        p[2][3] = p[0][2] = (u8)avg2(e[6], e[7]);
        p[1][3] = (u8)avg3(e[6], e[7], e[8]);
        p[0][3] = (u8)avg2(e[7], e[8]);
        break;
    case B_VL_PRED:
        p[0][0] = (u8)avg2(a[0], a[1]);
        p[1][0] = (u8)avg3(a[0], a[1], a[2]);
        p[2][0] = p[0][1] = (u8)avg2(a[1], a[2]);
        p[1][1] = p[3][0] = (u8)avg3(a[1], a[2], a[3]);
        p[2][1] = p[0][2] = (u8)avg2(a[2], a[3]);
        p[3][1] = p[1][2] = (u8)avg3(a[2], a[3], a[4]);
        p[2][2] = p[0][3] = (u8)avg2(a[3], a[4]);
        p[3][2] = p[1][3] = (u8)avg3(a[3], a[4], a[5]);
        p[2][3] = (u8)avg3(a[4], a[5], a[6]);
        p[3][3] = (u8)avg3(a[5], a[6], a[7]);
        break;
    case B_HD_PRED:
        p[3][0] = (u8)avg2(e[0], e[1]);
        p[3][1] = (u8)avg3(e[0], e[1], e[2]);
        p[2][0] = p[3][2] = (u8)avg2(e[1], e[2]);
        p[2][1] = p[3][3] = (u8)avg3(e[1], e[2], e[3]);
        p[2][2] = p[1][0] = (u8)avg2(e[2], e[3]);
        p[2][3] = p[1][1] = (u8)avg3(e[2], e[3], e[4]);
        p[1][2] = p[0][0] = (u8)avg2(e[3], e[4]);
        p[1][3] = p[0][1] = (u8)avg3(e[3], e[4], e[5]);
        p[0][2] = (u8)avg3(e[4], e[5], e[6]);
        p[0][3] = (u8)avg3(e[5], e[6], e[7]);
        break;
    default:    /* B_HU_PRED */
        p[0][0] = (u8)avg2(l[0], l[1]);
        p[0][1] = (u8)avg3(l[0], l[1], l[2]);
        p[0][2] = p[1][0] = (u8)avg2(l[1], l[2]);
        p[0][3] = p[1][1] = (u8)avg3(l[1], l[2], l[3]);
        p[1][2] = p[2][0] = (u8)avg2(l[2], l[3]);
        p[1][3] = p[2][1] = (u8)avg3(l[2], l[3], l[3]);
        p[2][2] = p[2][3] = p[3][0] = p[3][1] = p[3][2] = p[3][3] = (u8)l[3];
        break;
    }
    for (j = 0; j < 4; j++) {
        memcpy(b + j * s, p[j], 4);
    }
}

static void store_block(const u8 *e, u8 *dst, int stride, int size)
{
    int j;

    for (j = 0; j < size; j++) {
        memcpy(dst + (size_t)j * (size_t)stride, e + (j + 1) * EDGE_STRIDE + 1, (size_t)size);
    }
}

static void intra_mb(struct vp8 *d, const struct mb_info *mb, int mx, int my, s16 (*coeffs)[16],
                     const int *nz)
{
    struct frame *f = &d->frames[d->cur];
    int x = mx * 16, y = my * 16, last_col = mx == d->mbw - 1, i, p;
    u8 e[17 * EDGE_STRIDE];
    u8 *dst = f->y + (size_t)y * (size_t)d->y_stride + x;

    load_edges(f->y, d->y_stride, x, y, 16, 4, last_col, e);
    if (mb->mode == B_PRED) {
        /* Subblocks 7, 11 and 15 take subblock 3's pixels above right. */
        for (i = 1; i < 4; i++) {
            memcpy(e + 4 * i * EDGE_STRIDE + 17, e + 17, 4);
        }
        for (i = 0; i < 16; i++) {
            u8 *b = e + (4 * (i >> 2) + 1) * EDGE_STRIDE + 4 * (i & 3) + 1;

            predict_subblock(b, EDGE_STRIDE, mb->bmodes[i]);
            add_residue(coeffs[i], nz[i], b, EDGE_STRIDE);
        }
    } else {
        predict_block(e, 16, mb->mode, my > 0, mx > 0);
        for (i = 0; i < 16; i++) {
            add_residue(coeffs[i], nz[i], e + (4 * (i >> 2) + 1) * EDGE_STRIDE + 4 * (i & 3) + 1,
                        EDGE_STRIDE);
        }
    }
    store_block(e, dst, d->y_stride, 16);
    for (p = 0; p < 2; p++) {
        u8 *plane = p ? f->v : f->u;

        load_edges(plane, d->uv_stride, x / 2, y / 2, 8, 0, last_col, e);
        predict_block(e, 8, mb->uv_mode, my > 0, mx > 0);
        for (i = 0; i < 4; i++) {
            int k = 16 + 4 * p + i;

            add_residue(coeffs[k], nz[k], e + (4 * (i >> 1) + 1) * EDGE_STRIDE + 4 * (i & 1) + 1,
                        EDGE_STRIDE);
        }
        store_block(e, plane + (size_t)(y / 2) * (size_t)d->uv_stride + x / 2, d->uv_stride, 8);
    }
}

/* ------------------------------------------------------------------ */
/* Inter prediction (section 18)                                       */

#define MC_MAX 16
#define MC_STRIDE (MC_MAX + 5)

/* A w x h block at (x, y) of a plane (pw x ph), moved by v (eighths of
 * a pixel), filtered as section 18.3 says: the six-tap filters (version
 * 0) or the bilinear ones, horizontally on the rows needed, then
 * vertically. A pass whose fraction is 0 is the identity, and is left
 * out. */
static void predict_inter(const struct vp8 *d, const u8 *plane, int stride, int pw, int ph, u8 *dst,
                          int dst_stride, int w, int h, int x, int y, struct mv v)
{
    int fx = v.col & 7, fy = v.row & 7, sx = x + (v.col >> 3), sy = y + (v.row >> 3), i, j;
    u8 near_edge[MC_STRIDE * MC_STRIDE], pass[MC_STRIDE * MC_STRIDE];
    const u8 *src;
    int s;

    if (sx - 2 < 0 || sy - 2 < 0 || sx + w + 3 > pw || sy + h + 3 > ph) {
        /* Partly outside: the edges extended, by clamping. */
        for (j = 0; j < h + 5; j++) {
            const u8 *row = plane + (size_t)SAN_CLAMP(sy - 2 + j, 0, ph - 1) * (size_t)stride;

            for (i = 0; i < w + 5; i++) {
                near_edge[j * MC_STRIDE + i] = row[SAN_CLAMP(sx - 2 + i, 0, pw - 1)];
            }
        }
        src = near_edge + 2 * MC_STRIDE + 2;
        s = MC_STRIDE;
    } else {
        src = plane + (size_t)sy * (size_t)stride + sx;
        s = stride;
    }
    if (fx == 0 && fy == 0) {
        for (j = 0; j < h; j++) {
            memcpy(dst + (size_t)j * (size_t)dst_stride, src + j * s, (size_t)w);
        }
        return;
    }
    if (d->version == 0) {
        const s16 *hf = s_sixtap[fx], *vf = s_sixtap[fy];

        if (fx) {
            /* Rows -2 .. h + 2 when a vertical pass follows. */
            int top = fy ? -2 : 0, rows = fy ? h + 5 : h;
            u8 *out = fy ? pass : dst;
            int os = fy ? MC_STRIDE : dst_stride;

            for (j = 0; j < rows; j++) {
                const u8 *r = src + (j + top) * s;
                u8 *o = out + (size_t)j * (size_t)os;

                for (i = 0; i < w; i++) {
                    o[i] = clamp255((r[i - 2] * hf[0] + r[i - 1] * hf[1] + r[i] * hf[2] + r[i + 1] * hf[3]
                                     + r[i + 2] * hf[4] + r[i + 3] * hf[5] + 64) >> 7);
                }
            }
            if (!fy) {
                return;
            }
            src = pass + 2 * MC_STRIDE;
            s = MC_STRIDE;
        }
        for (j = 0; j < h; j++) {
            const u8 *r = src + j * s;
            u8 *o = dst + (size_t)j * (size_t)dst_stride;

            for (i = 0; i < w; i++) {
                o[i] = clamp255((r[i - 2 * s] * vf[0] + r[i - s] * vf[1] + r[i] * vf[2] + r[i + s] * vf[3]
                                 + r[i + 2 * s] * vf[4] + r[i + 3 * s] * vf[5] + 64) >> 7);
            }
        }
    } else {
        /* Bilinear: taps 2 and 3 of the table. */
        const s16 *hf = s_bilinear[fx], *vf = s_bilinear[fy];

        for (j = 0; j < h + 1; j++) {
            const u8 *r = src + j * s;

            for (i = 0; i < w; i++) {
                pass[j * MC_STRIDE + i] = (u8)((r[i] * hf[2] + r[i + 1] * hf[3] + 64) >> 7);
            }
        }
        for (j = 0; j < h; j++) {
            const u8 *r = pass + j * MC_STRIDE;
            u8 *o = dst + (size_t)j * (size_t)dst_stride;

            for (i = 0; i < w; i++) {
                o[i] = (u8)((r[i] * vf[2] + r[i + MC_STRIDE] * vf[3] + 64) >> 7);
            }
        }
    }
}

/* Section 18.1: a chroma vector, the average of four luma vectors' (in
 * eighths of a chroma pixel); full pixels only in version 3. */
static struct mv chroma_mv(const struct vp8 *d, struct mv a, struct mv b, struct mv c, struct mv e)
{
    int sr = a.row + b.row + c.row + e.row, sc = a.col + b.col + c.col + e.col;
    struct mv v;

    v.row = (s16)(sr >= 0 ? (sr + 4) >> 3 : -((-sr + 4) >> 3));
    v.col = (s16)(sc >= 0 ? (sc + 4) >> 3 : -((-sc + 4) >> 3));
    if (d->version == 3) {
        v.row = (s16)(v.row & ~7);
        v.col = (s16)(v.col & ~7);
    }
    return v;
}

static void inter_mb(struct vp8 *d, const struct mb_info *mb, int mx, int my, s16 (*coeffs)[16],
                     const int *nz)
{
    const struct frame *ref = &d->frames[mb->ref == REF_LAST     ? d->last
                                         : mb->ref == REF_GOLDEN ? d->golden
                                                                 : d->altref];
    struct frame *f = &d->frames[d->cur];
    int x = mx * 16, y = my * 16, pw = d->y_stride, ph = d->mbh * 16, i, p;
    u8 *dst = f->y + (size_t)y * (size_t)d->y_stride + x;

    if (mb->mode == SPLITMV) {
        for (i = 0; i < 16; i++) {
            int bx = 4 * (i & 3), by = 4 * (i >> 2);

            predict_inter(d, ref->y, d->y_stride, pw, ph, dst + (size_t)by * (size_t)d->y_stride + bx,
                          d->y_stride, 4, 4, x + bx, y + by, mb->bmv[i]);
        }
    } else {
        predict_inter(d, ref->y, d->y_stride, pw, ph, dst, d->y_stride, 16, 16, x, y, mb->mv);
    }
    for (i = 0; i < 16; i++) {
        add_residue(coeffs[i], nz[i], dst + (size_t)(4 * (i >> 2)) * (size_t)d->y_stride + 4 * (i & 3),
                    d->y_stride);
    }
    for (p = 0; p < 2; p++) {
        const u8 *src = p ? ref->v : ref->u;
        u8 *cd = (p ? f->v : f->u) + (size_t)(y / 2) * (size_t)d->uv_stride + x / 2;

        if (mb->mode == SPLITMV) {
            for (i = 0; i < 4; i++) {
                int bx = 4 * (i & 1), by = 4 * (i >> 1), k = 8 * (i >> 1) + 2 * (i & 1);
                struct mv v = chroma_mv(d, mb->bmv[k], mb->bmv[k + 1], mb->bmv[k + 4], mb->bmv[k + 5]);

                predict_inter(d, src, d->uv_stride, pw / 2, ph / 2,
                              cd + (size_t)by * (size_t)d->uv_stride + bx, d->uv_stride, 4, 4,
                              x / 2 + bx, y / 2 + by, v);
            }
        } else {
            predict_inter(d, src, d->uv_stride, pw / 2, ph / 2, cd, d->uv_stride, 8, 8, x / 2, y / 2,
                          chroma_mv(d, mb->mv, mb->mv, mb->mv, mb->mv));
        }
        for (i = 0; i < 4; i++) {
            int k = 16 + 4 * p + i;

            add_residue(coeffs[k], nz[k], cd + (size_t)(4 * (i >> 1)) * (size_t)d->uv_stride + 4 * (i & 1),
                        d->uv_stride);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The loop filter (section 15)                                        */

static int s8c(int v)
{
    return v < -128 ? -128 : v > 127 ? 127 : v;
}

/* The filters work on signed values, the pixels minus 128. */
#define U2S(p) ((int)(p) - 128)
#define S2U(v) ((u8)(s8c(v) + 128))

/* Section 15.2's common_adjust: p0 and q0 moved; returns a. */
static int common_adjust(int outer, u8 *p1, u8 *p0, u8 *q0, const u8 *q1)
{
    int sp1 = U2S(*p1), sp0 = U2S(*p0), sq0 = U2S(*q0), sq1 = U2S(*q1);
    int a = s8c((outer ? s8c(sp1 - sq1) : 0) + 3 * (sq0 - sp0));
    int b = s8c(a + 3) >> 3;

    a = s8c(a + 4) >> 3;
    *q0 = S2U(sq0 - a);
    *p0 = S2U(sp0 + b);
    return a;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* One line across an edge: px[k * step] for k = -4 .. 3. */
static int filter_yes(const u8 *px, int step, int interior, int edge)
{
    int p3 = px[-4 * step], p2 = px[-3 * step], p1 = px[-2 * step], p0 = px[-step];
    int q0 = px[0], q1 = px[step], q2 = px[2 * step], q3 = px[3 * step];

    return iabs(p0 - q0) * 2 + (iabs(p1 - q1) >> 1) <= edge && iabs(p3 - p2) <= interior
           && iabs(p2 - p1) <= interior && iabs(p1 - p0) <= interior && iabs(q1 - q0) <= interior
           && iabs(q2 - q1) <= interior && iabs(q3 - q2) <= interior;
}

static int hev(const u8 *px, int step, int threshold)
{
    return iabs(px[-2 * step] - px[-step]) > threshold || iabs(px[step] - px[0]) > threshold;
}

/* `count` lines across an edge; `step` crosses it, `along` follows it. */
static void filter_simple(u8 *px, int step, int along, int count, int edge)
{
    int i;

    for (i = 0; i < count; i++, px += along) {
        if (iabs(px[-step] - px[0]) * 2 + (iabs(px[-2 * step] - px[step]) >> 1) <= edge) {
            common_adjust(1, px - 2 * step, px - step, px, px + step);
        }
    }
}

static void filter_subblock(u8 *px, int step, int along, int count, int edge, int interior, int thresh)
{
    int i;

    for (i = 0; i < count; i++, px += along) {
        if (filter_yes(px, step, interior, edge)) {
            int hv = hev(px, step, thresh);
            int p1 = U2S(px[-2 * step]), q1 = U2S(px[step]);
            int a = (common_adjust(hv, px - 2 * step, px - step, px, px + step) + 1) >> 1;

            if (!hv) {
                px[step] = S2U(q1 - a);
                px[-2 * step] = S2U(p1 + a);
            }
        }
    }
}

static void filter_mb_edge(u8 *px, int step, int along, int count, int edge, int interior, int thresh)
{
    int i;

    for (i = 0; i < count; i++, px += along) {
        if (!filter_yes(px, step, interior, edge)) {
            continue;
        }
        if (hev(px, step, thresh)) {
            common_adjust(1, px - 2 * step, px - step, px, px + step);
        } else {
            int p2 = U2S(px[-3 * step]), p1 = U2S(px[-2 * step]), p0 = U2S(px[-step]);
            int q0 = U2S(px[0]), q1 = U2S(px[step]), q2 = U2S(px[2 * step]);
            int w = s8c(s8c(p1 - q1) + 3 * (q0 - p0));
            int a = s8c((27 * w + 63) >> 7);

            px[0] = S2U(q0 - a);
            px[-step] = S2U(p0 + a);
            a = s8c((18 * w + 63) >> 7);
            px[step] = S2U(q1 - a);
            px[-2 * step] = S2U(p1 + a);
            a = s8c((9 * w + 63) >> 7);
            px[2 * step] = S2U(q2 - a);
            px[-3 * step] = S2U(p2 + a);
        }
    }
}

/* A macroblock's level (sections 9.3, 9.4, 10): its segment's, then the
 * deltas of its reference and mode. */
static int mb_level(const struct vp8 *d, const struct mb_info *mb)
{
    int level = d->level;

    if (d->seg_enabled) {
        level = d->seg_absolute ? d->seg_level[mb->segment] : level + d->seg_level[mb->segment];
        level = SAN_CLAMP(level, 0, LEVEL_MAX);
    }
    if (d->lf_deltas) {
        level += d->ref_delta[mb->ref];
        if (mb->ref == REF_INTRA) {
            if (mb->mode == B_PRED) {
                level += d->mode_delta[0];
            }
        } else if (mb->mode == ZEROMV) {
            level += d->mode_delta[1];
        } else if (mb->mode == SPLITMV) {
            level += d->mode_delta[3];
        } else {
            level += d->mode_delta[2];
        }
        level = SAN_CLAMP(level, 0, LEVEL_MAX);
    }
    return level;
}

/* Section 15.1: each macroblock in raster order, its left edge, its
 * inner vertical edges, its top edge, its inner horizontal edges. The
 * inner edges are left alone in a macroblock predicted whole without
 * tokens. The simple filter does only luma. */
static void loop_filter(struct vp8 *d)
{
    struct frame *f = &d->frames[d->cur];
    int mx, my;

    if (d->level == 0) {
        return;
    }
    for (my = 0; my < d->mbh; my++) {
        for (mx = 0; mx < d->mbw; mx++) {
            const struct mb_info *mb = &d->mbs[my * d->mb_stride + mx];
            int level = mb->level, interior = level, thresh = 0, mb_edge, sub_edge, inner, p, k;
            u8 *y = f->y + (size_t)(my * 16) * (size_t)d->y_stride + mx * 16;
            int ys = d->y_stride, cs = d->uv_stride;

            if (level == 0) {
                continue;
            }
            /* Section 15.4 */
            if (d->sharpness) {
                interior >>= d->sharpness > 4 ? 2 : 1;
                interior = SAN_MIN(interior, 9 - d->sharpness);
            }
            interior = SAN_MAX(interior, 1);
            if (level >= 40) {
                thresh = d->key ? 2 : 3;
            } else if (level >= 20) {
                thresh = d->key ? 1 : 2;
            } else if (level >= 15) {
                thresh = 1;
            }
            mb_edge = (level + 2) * 2 + interior;
            sub_edge = level * 2 + interior;
            inner = mb->mode == B_PRED || mb->mode == SPLITMV || mb->coeffs;
            if (d->filter_simple) {
                if (mx > 0) {
                    filter_simple(y, 1, ys, 16, mb_edge);
                }
                if (inner) {
                    for (k = 4; k < 16; k += 4) {
                        filter_simple(y + k, 1, ys, 16, sub_edge);
                    }
                }
                if (my > 0) {
                    filter_simple(y, ys, 1, 16, mb_edge);
                }
                if (inner) {
                    for (k = 4; k < 16; k += 4) {
                        filter_simple(y + k * ys, ys, 1, 16, sub_edge);
                    }
                }
                continue;
            }
            if (mx > 0) {
                filter_mb_edge(y, 1, ys, 16, mb_edge, interior, thresh);
            }
            if (inner) {
                for (k = 4; k < 16; k += 4) {
                    filter_subblock(y + k, 1, ys, 16, sub_edge, interior, thresh);
                }
            }
            for (p = 0; p < 2; p++) {
                u8 *c = (p ? f->v : f->u) + (size_t)(my * 8) * (size_t)cs + mx * 8;

                if (mx > 0) {
                    filter_mb_edge(c, 1, cs, 8, mb_edge, interior, thresh);
                }
                if (inner) {
                    filter_subblock(c + 4, 1, cs, 8, sub_edge, interior, thresh);
                }
            }
            if (my > 0) {
                filter_mb_edge(y, ys, 1, 16, mb_edge, interior, thresh);
            }
            if (inner) {
                for (k = 4; k < 16; k += 4) {
                    filter_subblock(y + k * ys, ys, 1, 16, sub_edge, interior, thresh);
                }
            }
            for (p = 0; p < 2; p++) {
                u8 *c = (p ? f->v : f->u) + (size_t)(my * 8) * (size_t)cs + mx * 8;

                if (my > 0) {
                    filter_mb_edge(c, cs, 1, 8, mb_edge, interior, thresh);
                }
                if (inner) {
                    filter_subblock(c + 4 * cs, cs, 1, 8, sub_edge, interior, thresh);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* A frame                                                             */

/* Key frames start from the defaults (sections 9.3, 9.4, 9.7, 13.5,
 * 16.1, 17.2). */
static void reset_for_key_frame(struct vp8 *d)
{
    memcpy(d->probs.coeff, s_default_coeff_probs, sizeof(d->probs.coeff));
    memcpy(d->probs.mv, s_default_mv_probs, sizeof(d->probs.mv));
    memcpy(d->probs.ymode, s_ymode_prob, sizeof(d->probs.ymode));
    memcpy(d->probs.uv_mode, s_uv_mode_prob, sizeof(d->probs.uv_mode));
    d->seg_absolute = 0;
    memset(d->seg_quant, 0, sizeof(d->seg_quant));
    memset(d->seg_level, 0, sizeof(d->seg_level));
    memset(d->ref_delta, 0, sizeof(d->ref_delta));
    memset(d->mode_delta, 0, sizeof(d->mode_delta));
    memset(d->sign_bias, 0, sizeof(d->sign_bias));
}

int vp8_decode(struct vp8 *d, const u8 *data, size_t size)
{
    size_t first;
    u32 tag;
    int mx, my, key, width, height;

    if (!vp8_frame_info(data, size, &key, &width, &height)) {
        return 0;
    }
    tag = (u32)data[0] | ((u32)data[1] << 8) | ((u32)data[2] << 16);
    d->key = key;
    d->version = (int)((tag >> 1) & 7);
    d->show = (int)((tag >> 4) & 1);
    first = tag >> 5;
    data += 3;
    size -= 3;
    if (key) {
        if (width == 0 || height == 0) {
            return 0;
        }
        if ((width != d->width || height != d->height || d->mbs == NULL) && !alloc_frames(d, width, height)) {
            d->have_key = 0;
            return 0;
        }
        data += 7;
        size -= 7;
        reset_for_key_frame(d);
        d->have_key = 1;
    } else if (!d->have_key) {
        return 0;
    }
    if (first > size) {
        d->have_key = 0;
        return 0;
    }
    bd_init(&d->header, data, first);
    read_header(d, &d->header);
    if (!setup_partitions(d, data + first, size - first)) {
        d->have_key = 0;
        return 0;
    }
    setup_dequant(d);
    d->cur = free_frame(d);
    memset(d->above_ctx, 0, (size_t)d->mbw * sizeof(*d->above_ctx));
    for (my = 0; my < d->mbh; my++) {
        struct bd *tokens = &d->parts[my % d->part_count];

        memset(d->left_ctx, 0, sizeof(d->left_ctx));
        for (mx = 0; mx < d->mbw; mx++) {
            struct mb_info *mb = &d->mbs[my * d->mb_stride + mx];
            s16 coeffs[25][16];
            int nz[25];

            memset(coeffs, 0, sizeof(coeffs));
            memset(nz, 0, sizeof(nz));
            read_modes(d, mb, mx, my);
            read_tokens(d, tokens, mb, mx, coeffs, nz);
            if (mb->mode != B_PRED && mb->mode != SPLITMV && !mb->skip) {
                s16 dc[16];
                int i;

                inverse_wht(coeffs[24], dc);
                for (i = 0; i < 16; i++) {
                    coeffs[i][0] = dc[i];
                }
            }
            if (mb->ref == REF_INTRA) {
                intra_mb(d, mb, mx, my, coeffs, nz);
            } else {
                inter_mb(d, mb, mx, my, coeffs, nz);
            }
            mb->level = (u8)mb_level(d, mb);
        }
    }
    loop_filter(d);
    /* Sections 9.7, 9.8: the copies take the buffers as they were. */
    if (key) {
        d->last = d->golden = d->altref = d->cur;
    } else {
        int last = d->last, golden = d->golden, altref = d->altref;

        if (d->copy_golden == 1) {
            d->golden = last;
        } else if (d->copy_golden == 2) {
            d->golden = altref;
        }
        if (d->copy_altref == 1) {
            d->altref = last;
        } else if (d->copy_altref == 2) {
            d->altref = golden;
        }
        if (d->refresh_golden) {
            d->golden = d->cur;
        }
        if (d->refresh_altref) {
            d->altref = d->cur;
        }
        if (d->refresh_last) {
            d->last = d->cur;
        }
    }
    if (d->show) {
        d->shown = d->cur;
    }
    if (!d->refresh_probs) {
        d->probs = d->saved;
    }
    return 1;
}

int vp8_shown(const struct vp8 *d)
{
    return d->show;
}

int vp8_picture(const struct vp8 *d, struct vp8_picture *pic)
{
    const struct frame *f;

    if (d->shown < 0 || d->mbs == NULL) {
        return 0;
    }
    f = &d->frames[d->shown];
    pic->width = d->width;
    pic->height = d->height;
    pic->y = f->y;
    pic->u = f->u;
    pic->v = f->v;
    pic->y_stride = d->y_stride;
    pic->uv_stride = d->uv_stride;
    return 1;
}

/* BT.601 with video levels, in 1/65536: 255/219 for Y, and the chroma
 * factors scaled by 255/224. */
#define RGB_Y 76309
#define RGB_RV 104597
#define RGB_GU 25675
#define RGB_GV 53279
#define RGB_BU 132201

void vp8_to_rgb(const struct vp8_picture *pic, u32 *out, int pitch)
{
    int x, y;

    for (y = 0; y < pic->height; y++) {
        const u8 *py = pic->y + (size_t)y * (size_t)pic->y_stride;
        const u8 *pu = pic->u + (size_t)(y / 2) * (size_t)pic->uv_stride;
        const u8 *pv = pic->v + (size_t)(y / 2) * (size_t)pic->uv_stride;
        u32 *o = out + (size_t)y * (size_t)pitch;

        for (x = 0; x < pic->width; x++) {
            int l = (py[x] - 16) * RGB_Y + 32768, u = pu[x / 2] - 128, v = pv[x / 2] - 128;
            int r = (l + RGB_RV * v) >> 16, g = (l - RGB_GU * u - RGB_GV * v) >> 16, b = (l + RGB_BU * u) >> 16;

            o[x] = ((u32)clamp255(r) << 16) | ((u32)clamp255(g) << 8) | clamp255(b);
        }
    }
}
