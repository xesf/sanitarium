/*
 * jpeg.c - a baseline JPEG decoder (jpeg.h). Not in the original.
 *
 * Written from the standard (ITU-T T.81): the markers (Annex B), the
 * Huffman decoding (Annex F.2.2), then for each block the inverse DCT.
 * The IDCT, the chroma upsampling and the colour conversion follow what
 * libjpeg does by default (jidctint.c, jdsample.c's "fancy" upsampling,
 * jdcolor.c), so a file decodes to the same pixels as in Pillow.
 *
 * The whole picture is decoded into one plane per component (padded to
 * whole MCUs), then each output row is upsampled and converted.
 */

#include "jpeg.h"

#include <stdlib.h>
#include <string.h>

#define COMPS_MAX 3
#define TABLES 4
#define LOOKAHEAD 9         /* bits looked up at once in a Huffman table */

/* Markers (T.81 table B.1) */
enum {
    M_SOF0 = 0xC0, M_SOF1 = 0xC1, M_SOF2 = 0xC2, M_DHT = 0xC4, M_JPG = 0xC8, M_DAC = 0xCC,
    M_SOF15 = 0xCF, M_RST0 = 0xD0, M_RST7 = 0xD7, M_SOI = 0xD8, M_EOI = 0xD9, M_SOS = 0xDA,
    M_DQT = 0xDB, M_DRI = 0xDD
};

/* The order of the coefficients in the file: zigzag position to natural
 * (row * 8 + column). */
static const u8 s_zigzag[64 + 16] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
    /* past the end: damaged runs land here, harmlessly */
    63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63
};

struct huff {
    u16 lut[1 << LOOKAHEAD];    /* (length << 8) | value; 0: a longer code */
    s32 maxcode[18];            /* the largest code of each length, -1: none */
    s32 valptr[17];             /* value index minus first code, per length */
    u8 values[256];
    int present;
};

struct comp {
    int id, h, v, tq, td, ta;
    int bw, bh;                 /* blocks across and down the plane */
    int cw, ch;                 /* the component's own size in pixels */
    int stride;                 /* bw * 8 */
    u8 *plane;
    int pred;                   /* the DC prediction */
};

struct dec {
    const u8 *p, *end;
    u32 bits;                   /* MSB first */
    int nbits;
    int marker;                 /* a marker stopped the data: zeros follow */
    int error;
    u16 q[TABLES][64];          /* natural order */
    struct huff dc[TABLES], ac[TABLES];
    struct comp c[COMPS_MAX];
    int ncomp, width, height, hmax, vmax, mcux, mcuy;
    int restart;
    int frame;                  /* a SOF was read */
};

/* ------------------------------------------------------------------ */
/* Markers                                                             */

static int u16be(const u8 *p)
{
    return (p[0] << 8) | p[1];
}

static int read_dqt(struct dec *d, const u8 *p, int len)
{
    while (len > 0) {
        int pq = p[0] >> 4, tq = p[0] & 15, k;

        if (tq >= TABLES || len < 1 + 64 * (pq + 1)) {
            return 0;
        }
        for (k = 0; k < 64; k++) {
            d->q[tq][s_zigzag[k]] = (u16)(pq ? u16be(p + 1 + 2 * k) : p[1 + k]);
        }
        p += 1 + 64 * (pq + 1);
        len -= 1 + 64 * (pq + 1);
    }
    return 1;
}

/* T.81 Annex C: the codes from the counts of each length. */
static int build_huff(struct huff *t, const u8 *counts, const u8 *values, int n)
{
    int len, i, k = 0;
    s32 code = 0;

    memset(t, 0, sizeof(*t));
    memcpy(t->values, values, (size_t)n);
    for (len = 1; len <= 16; len++) {
        t->valptr[len] = k - code;
        for (i = 0; i < counts[len - 1]; i++, k++, code++) {
            if (len <= LOOKAHEAD) {
                int shift = LOOKAHEAD - len, j;

                for (j = 0; j < 1 << shift; j++) {
                    t->lut[(code << shift) | j] = (u16)((len << 8) | values[k]);
                }
            }
        }
        t->maxcode[len] = counts[len - 1] ? code - 1 : -1;
        if (code > (1 << len)) {
            return 0;
        }
        code <<= 1;
    }
    t->maxcode[17] = 0x7FFFFFFF;
    t->present = 1;
    return 1;
}

static int read_dht(struct dec *d, const u8 *p, int len)
{
    while (len > 17) {
        int tc = p[0] >> 4, th = p[0] & 15, n = 0, i;

        for (i = 0; i < 16; i++) {
            n += p[1 + i];
        }
        if (tc > 1 || th >= TABLES || n > 256 || len < 17 + n) {
            return 0;
        }
        if (!build_huff(tc ? &d->ac[th] : &d->dc[th], p + 1, p + 17, n)) {
            return 0;
        }
        p += 17 + n;
        len -= 17 + n;
    }
    return 1;
}

static int read_sof(struct dec *d, const u8 *p, int len)
{
    int i;

    if (len < 6 || p[0] != 8) {
        return 0;
    }
    d->height = u16be(p + 1);
    d->width = u16be(p + 3);
    d->ncomp = p[5];
    if (d->width <= 0 || d->height <= 0 || (d->ncomp != 1 && d->ncomp != 3)
        || len < 6 + 3 * d->ncomp) {
        return 0;
    }
    d->hmax = d->vmax = 1;
    for (i = 0; i < d->ncomp; i++) {
        struct comp *c = &d->c[i];

        c->id = p[6 + 3 * i];
        c->h = p[7 + 3 * i] >> 4;
        c->v = p[7 + 3 * i] & 15;
        c->tq = p[8 + 3 * i];
        if (d->ncomp == 1) {
            c->h = c->v = 1;    /* one component: one block an MCU */
        }
        if (c->h < 1 || c->h > 2 || c->v < 1 || c->v > 2 || c->tq >= TABLES) {
            return 0;
        }
        d->hmax = SAN_MAX(d->hmax, c->h);
        d->vmax = SAN_MAX(d->vmax, c->v);
    }
    d->mcux = (d->width + 8 * d->hmax - 1) / (8 * d->hmax);
    d->mcuy = (d->height + 8 * d->vmax - 1) / (8 * d->vmax);
    for (i = 0; i < d->ncomp; i++) {
        struct comp *c = &d->c[i];

        c->bw = d->mcux * c->h;
        c->bh = d->mcuy * c->v;
        c->stride = 8 * c->bw;
        c->cw = (d->width * c->h + d->hmax - 1) / d->hmax;
        c->ch = (d->height * c->v + d->vmax - 1) / d->vmax;
    }
    d->frame = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Entropy-coded data                                                  */

/* At least 25 bits in the buffer. Past a marker (or the end) zeros. */
static void fill(struct dec *d)
{
    while (d->nbits <= 24) {
        u32 b = 0;

        if (!d->marker && d->p < d->end) {
            b = *d->p;
            if (b == 0xFF) {
                int next = d->p + 1 < d->end ? d->p[1] : M_EOI;

                if (next == 0) {
                    d->p += 2;      /* a stuffed 0xFF */
                } else {
                    d->marker = 1;  /* stays at the marker */
                    b = 0;
                }
            } else {
                d->p++;
            }
        }
        d->bits |= b << (24 - d->nbits);
        d->nbits += 8;
    }
}

static int huff_decode(struct dec *d, const struct huff *t)
{
    u32 e;
    int len;

    fill(d);
    e = t->lut[d->bits >> (32 - LOOKAHEAD)];
    if (e != 0) {
        len = (int)(e >> 8);
        d->bits <<= len;
        d->nbits -= len;
        return (int)(e & 0xFF);
    }
    for (len = LOOKAHEAD + 1; len <= 16; len++) {
        s32 code = (s32)(d->bits >> (32 - len));

        if (code <= t->maxcode[len]) {
            d->bits <<= len;
            d->nbits -= len;
            return t->values[(code + t->valptr[len]) & 0xFF];
        }
    }
    d->error = 1;
    return 0;
}

/* `s` bits as a signed value (T.81 F.12, EXTEND). */
static int receive(struct dec *d, int s)
{
    int v;

    if (s == 0) {
        return 0;
    }
    if (s > 16) {
        d->error = 1;
        return 0;
    }
    fill(d);
    v = (int)(d->bits >> (32 - s));
    d->bits <<= s;
    d->nbits -= s;
    return v < (1 << (s - 1)) ? v - (1 << s) + 1 : v;
}

/* ------------------------------------------------------------------ */
/* IDCT: libjpeg's jidctint.c (the LL&M algorithm, integer, 13 bit     */
/* constants, 2 extra bits in the first pass)                          */

#define CONST_BITS 13
#define PASS1_BITS 2
#define FIX_0_298631336 2446
#define FIX_0_390180644 3196
#define FIX_0_541196100 4433
#define FIX_0_765366865 6270
#define FIX_0_899976223 7373
#define FIX_1_175875602 9633
#define FIX_1_501321110 12299
#define FIX_1_847759065 15137
#define FIX_1_961570560 16069
#define FIX_2_053119869 16819
#define FIX_2_562915447 20995
#define FIX_3_072711026 25172
#define DESCALE(x, n) (((x) + (1 << ((n) - 1))) >> (n))

static u8 clamp_sample(s32 v)
{
    v += 128;
    return (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* The even and odd halves of one 1-D pass; in[] at step `step`. */
#define IDCT_1D(i0, i1, i2, i3, i4, i5, i6, i7)                           \
    do {                                                                  \
        s32 z1, z2, z3, z4, z5;                                           \
        z2 = (i2);                                                        \
        z3 = (i6);                                                        \
        z1 = (z2 + z3) * FIX_0_541196100;                                 \
        tmp2 = z1 + z3 * -FIX_1_847759065;                                \
        tmp3 = z1 + z2 * FIX_0_765366865;                                 \
        tmp0 = (s32)((u32)((i0) + (i4)) << CONST_BITS);                   \
        tmp1 = (s32)((u32)((i0) - (i4)) << CONST_BITS);                   \
        tmp10 = tmp0 + tmp3;                                              \
        tmp13 = tmp0 - tmp3;                                              \
        tmp11 = tmp1 + tmp2;                                              \
        tmp12 = tmp1 - tmp2;                                              \
        tmp0 = (i7);                                                      \
        tmp1 = (i5);                                                      \
        tmp2 = (i3);                                                      \
        tmp3 = (i1);                                                      \
        z1 = tmp0 + tmp3;                                                 \
        z2 = tmp1 + tmp2;                                                 \
        z3 = tmp0 + tmp2;                                                 \
        z4 = tmp1 + tmp3;                                                 \
        z5 = (z3 + z4) * FIX_1_175875602;                                 \
        tmp0 *= FIX_0_298631336;                                          \
        tmp1 *= FIX_2_053119869;                                          \
        tmp2 *= FIX_3_072711026;                                          \
        tmp3 *= FIX_1_501321110;                                          \
        z1 *= -FIX_0_899976223;                                           \
        z2 *= -FIX_2_562915447;                                           \
        z3 = z3 * -FIX_1_961570560 + z5;                                  \
        z4 = z4 * -FIX_0_390180644 + z5;                                  \
        tmp0 += z1 + z3;                                                  \
        tmp1 += z2 + z4;                                                  \
        tmp2 += z2 + z3;                                                  \
        tmp3 += z1 + z4;                                                  \
    } while (0)

/* Dequantized coefficients (natural order) to 8 x 8 samples. */
static void idct(const s32 *in, u8 *out, int stride)
{
    s32 ws[64];
    s32 tmp0, tmp1, tmp2, tmp3, tmp10, tmp11, tmp12, tmp13;
    int i;

    for (i = 0; i < 8; i++) {
        const s32 *c = in + i;
        s32 *w = ws + i;

        if (c[8] == 0 && c[16] == 0 && c[24] == 0 && c[32] == 0 && c[40] == 0 && c[48] == 0
            && c[56] == 0) {
            s32 dc = (s32)((u32)c[0] << PASS1_BITS);

            w[0] = w[8] = w[16] = w[24] = w[32] = w[40] = w[48] = w[56] = dc;
            continue;
        }
        IDCT_1D(c[0], c[8], c[16], c[24], c[32], c[40], c[48], c[56]);
        w[0] = DESCALE(tmp10 + tmp3, CONST_BITS - PASS1_BITS);
        w[56] = DESCALE(tmp10 - tmp3, CONST_BITS - PASS1_BITS);
        w[8] = DESCALE(tmp11 + tmp2, CONST_BITS - PASS1_BITS);
        w[48] = DESCALE(tmp11 - tmp2, CONST_BITS - PASS1_BITS);
        w[16] = DESCALE(tmp12 + tmp1, CONST_BITS - PASS1_BITS);
        w[40] = DESCALE(tmp12 - tmp1, CONST_BITS - PASS1_BITS);
        w[24] = DESCALE(tmp13 + tmp0, CONST_BITS - PASS1_BITS);
        w[32] = DESCALE(tmp13 - tmp0, CONST_BITS - PASS1_BITS);
    }
    for (i = 0; i < 8; i++) {
        const s32 *w = ws + 8 * i;
        u8 *o = out + (size_t)i * (size_t)stride;

        if (w[1] == 0 && w[2] == 0 && w[3] == 0 && w[4] == 0 && w[5] == 0 && w[6] == 0
            && w[7] == 0) {
            u8 v = clamp_sample(DESCALE(w[0], PASS1_BITS + 3));

            memset(o, v, 8);
            continue;
        }
        IDCT_1D(w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
        o[0] = clamp_sample(DESCALE(tmp10 + tmp3, CONST_BITS + PASS1_BITS + 3));
        o[7] = clamp_sample(DESCALE(tmp10 - tmp3, CONST_BITS + PASS1_BITS + 3));
        o[1] = clamp_sample(DESCALE(tmp11 + tmp2, CONST_BITS + PASS1_BITS + 3));
        o[6] = clamp_sample(DESCALE(tmp11 - tmp2, CONST_BITS + PASS1_BITS + 3));
        o[2] = clamp_sample(DESCALE(tmp12 + tmp1, CONST_BITS + PASS1_BITS + 3));
        o[5] = clamp_sample(DESCALE(tmp12 - tmp1, CONST_BITS + PASS1_BITS + 3));
        o[3] = clamp_sample(DESCALE(tmp13 + tmp0, CONST_BITS + PASS1_BITS + 3));
        o[4] = clamp_sample(DESCALE(tmp13 - tmp0, CONST_BITS + PASS1_BITS + 3));
    }
}

/* One block of component `c` at block (bx, by) of its plane. */
static void decode_block(struct dec *d, struct comp *c, int bx, int by)
{
    s32 coef[64];
    const u16 *q = d->q[c->tq];
    const struct huff *ac = &d->ac[c->ta];
    int k, only_dc = 1;

    memset(coef, 0, sizeof(coef));
    c->pred += receive(d, huff_decode(d, &d->dc[c->td]));
    coef[0] = c->pred * q[0];
    for (k = 1; k < 64; k++) {
        int rs = huff_decode(d, ac), r = rs >> 4, s = rs & 15;

        if (s == 0) {
            if (r != 15) {
                break;          /* end of block */
            }
            k += 15;            /* sixteen zeros */
            continue;
        }
        k += r;
        if (k > 63) {
            d->error = 1;
            break;
        }
        coef[s_zigzag[k]] = receive(d, s) * q[s_zigzag[k]];
        only_dc = 0;
    }
    if (bx >= c->bw || by >= c->bh) {
        return;
    }
    {
        u8 *out = c->plane + (size_t)(8 * by) * (size_t)c->stride + (size_t)(8 * bx);

        if (only_dc) {
            u8 v = clamp_sample(DESCALE(coef[0] * (1 << PASS1_BITS), PASS1_BITS + 3));

            for (k = 0; k < 8; k++) {
                memset(out + (size_t)k * (size_t)c->stride, v, 8);
            }
        } else {
            idct(coef, out, c->stride);
        }
    }
}

/* After `restart` MCUs: the RSTn marker, the predictions back to 0. */
static void next_restart(struct dec *d, struct comp **scomp, int ns)
{
    int i;

    d->bits = 0;
    d->nbits = 0;
    d->marker = 0;
    while (d->p + 1 < d->end && !(d->p[0] == 0xFF && d->p[1] >= M_RST0 && d->p[1] <= M_RST7)) {
        d->p++;
    }
    if (d->p + 1 < d->end) {
        d->p += 2;
    }
    for (i = 0; i < ns; i++) {
        scomp[i]->pred = 0;
    }
}

static int read_scan(struct dec *d, const u8 *p, int len)
{
    struct comp *scomp[COMPS_MAX];
    int ns, i, mx, my, left;

    if (!d->frame || len < 1) {
        return 0;
    }
    ns = p[0];
    if (ns < 1 || ns > d->ncomp || len < 4 + 2 * ns) {
        return 0;
    }
    for (i = 0; i < ns; i++) {
        int id = p[1 + 2 * i], k;

        scomp[i] = NULL;
        for (k = 0; k < d->ncomp; k++) {
            if (d->c[k].id == id) {
                scomp[i] = &d->c[k];
            }
        }
        if (scomp[i] == NULL) {
            return 0;
        }
        scomp[i]->td = p[2 + 2 * i] >> 4;
        scomp[i]->ta = p[2 + 2 * i] & 15;
        if (scomp[i]->td >= TABLES || scomp[i]->ta >= TABLES || !d->dc[scomp[i]->td].present
            || !d->ac[scomp[i]->ta].present) {
            return 0;
        }
        scomp[i]->pred = 0;
    }
    /* Ss 0, Se 63, Ah Al 0: sequential */
    if (p[1 + 2 * ns] != 0 || p[2 + 2 * ns] != 63 || p[3 + 2 * ns] != 0) {
        return 0;
    }
    d->p = p + len;
    d->bits = 0;
    d->nbits = 0;
    d->marker = 0;
    left = d->restart;
    if (ns == 1) {
        /* Not interleaved: one block an MCU, over the component's size. */
        struct comp *c = scomp[0];
        int bw = (c->cw + 7) / 8, bh = (c->ch + 7) / 8;

        for (my = 0; my < bh && !d->error; my++) {
            for (mx = 0; mx < bw; mx++) {
                if (d->restart && left-- == 0) {
                    next_restart(d, scomp, ns);
                    left = d->restart - 1;
                }
                decode_block(d, c, mx, my);
            }
        }
    } else {
        for (my = 0; my < d->mcuy && !d->error; my++) {
            for (mx = 0; mx < d->mcux; mx++) {
                if (d->restart && left-- == 0) {
                    next_restart(d, scomp, ns);
                    left = d->restart - 1;
                }
                for (i = 0; i < ns; i++) {
                    struct comp *c = scomp[i];
                    int bx, by;

                    for (by = 0; by < c->v; by++) {
                        for (bx = 0; bx < c->h; bx++) {
                            decode_block(d, c, mx * c->h + bx, my * c->v + by);
                        }
                    }
                }
            }
        }
    }
    return !d->error;
}

/* ------------------------------------------------------------------ */
/* Upsampling and colour (jdsample.c, jdcolor.c)                       */

/* Output row `y` of component `c`, at the picture's width, into `out`. */
static void upsample_row(const struct dec *d, const struct comp *c, int y, u8 *out)
{
    int fx = d->hmax / c->h, fy = d->vmax / c->v, w = c->cw, x;

    if (fy == 1) {
        const u8 *in = c->plane + (size_t)y * (size_t)c->stride;

        if (fx == 1) {
            memcpy(out, in, (size_t)d->width);
            return;
        }
        /* h2v1_fancy_upsample */
        if (w == 1) {
            out[0] = out[1] = in[0];
            return;
        }
        out[0] = in[0];
        out[1] = (u8)((in[0] * 3 + in[1] + 2) >> 2);
        for (x = 1; x < w - 1; x++) {
            int v = in[x] * 3;

            out[2 * x] = (u8)((v + in[x - 1] + 1) >> 2);
            out[2 * x + 1] = (u8)((v + in[x + 1] + 2) >> 2);
        }
        out[2 * x] = (u8)((in[x] * 3 + in[x - 1] + 1) >> 2);
        out[2 * x + 1] = in[x];
        return;
    }
    {
        /* Two output rows a sample row: the nearer row 3, the other 1
         * (the row above for the first, below for the second; the edge
         * rows repeat). */
        int r = y / 2, far = y & 1 ? r + 1 : r - 1;
        const u8 *in0, *in1;

        r = SAN_MIN(r, c->ch - 1);
        far = SAN_CLAMP(far, 0, c->ch - 1);
        in0 = c->plane + (size_t)r * (size_t)c->stride;
        in1 = c->plane + (size_t)far * (size_t)c->stride;
        if (fx == 1) {
            /* h1v2_fancy_upsample */
            int bias = y & 1 ? 2 : 1;

            for (x = 0; x < d->width; x++) {
                out[x] = (u8)((in0[x] * 3 + in1[x] + bias) >> 2);
            }
            return;
        }
        /* h2v2_fancy_upsample */
        {
            int this_sum = in0[0] * 3 + in1[0], last_sum, next_sum;

            if (w == 1) {
                out[0] = (u8)((this_sum * 4 + 8) >> 4);
                out[1] = (u8)((this_sum * 4 + 7) >> 4);
                return;
            }
            next_sum = in0[1] * 3 + in1[1];
            out[0] = (u8)((this_sum * 4 + 8) >> 4);
            out[1] = (u8)((this_sum * 3 + next_sum + 7) >> 4);
            last_sum = this_sum;
            this_sum = next_sum;
            for (x = 1; x < w - 1; x++) {
                next_sum = in0[x + 1] * 3 + in1[x + 1];
                out[2 * x] = (u8)((this_sum * 3 + last_sum + 8) >> 4);
                out[2 * x + 1] = (u8)((this_sum * 3 + next_sum + 7) >> 4);
                last_sum = this_sum;
                this_sum = next_sum;
            }
            out[2 * x] = (u8)((this_sum * 3 + last_sum + 8) >> 4);
            out[2 * x + 1] = (u8)((this_sum * 4 + 7) >> 4);
        }
    }
}

/* jdcolor.c's tables: 16 bit fixed point. */
#define SCALEBITS 16
#define ONE_HALF ((s32)1 << (SCALEBITS - 1))
#define FIX(x) ((s32)((x) * (1L << SCALEBITS) + 0.5))

static int s_cr_r[256], s_cb_b[256];
static s32 s_cr_g[256], s_cb_g[256];
static int s_tables_ready;

static void make_tables(void)
{
    int i;

    for (i = 0; i < 256; i++) {
        s32 x = i - 128;

        s_cr_r[i] = (int)((FIX(1.40200) * x + ONE_HALF) >> SCALEBITS);
        s_cb_b[i] = (int)((FIX(1.77200) * x + ONE_HALF) >> SCALEBITS);
        s_cr_g[i] = -FIX(0.71414) * x;
        s_cb_g[i] = -FIX(0.34414) * x + ONE_HALF;
    }
    s_tables_ready = 1;
}

static u32 clamp_channel(int v)
{
    return (u32)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* ------------------------------------------------------------------ */

static int parse(struct dec *d, const u8 *data, size_t size, int headers_only)
{
    const u8 *p = data, *end = data + size;

    if (size < 4 || p[0] != 0xFF || p[1] != M_SOI) {
        return 0;
    }
    d->end = end;
    p += 2;
    for (;;) {
        int m, len;

        while (p < end && *p != 0xFF) {
            p++;            /* data left after a scan */
        }
        while (p < end && *p == 0xFF) {
            p++;            /* fill bytes */
        }
        if (p >= end) {
            return d->frame && !headers_only;
        }
        m = *p++;
        if (m == M_EOI) {
            return d->frame;
        }
        if (m == 0 || (m >= M_RST0 && m <= M_RST7) || m == 0x01) {
            continue;
        }
        if (end - p < 2) {
            return 0;
        }
        len = u16be(p) - 2;
        if (len < 0 || end - p - 2 < len) {
            return 0;
        }
        p += 2;
        switch (m) {
        case M_SOF0:
        case M_SOF1:
            if (!read_sof(d, p, len)) {
                return 0;
            }
            if (headers_only) {
                return 1;
            }
            break;
        case M_DHT:
            if (!read_dht(d, p, len)) {
                return 0;
            }
            break;
        case M_DQT:
            if (!read_dqt(d, p, len)) {
                return 0;
            }
            break;
        case M_DRI:
            if (len < 2) {
                return 0;
            }
            d->restart = u16be(p);
            break;
        case M_SOS:
            if (headers_only || !read_scan(d, p, len)) {
                return 0;
            }
            p = d->p;
            continue;
        default:
            /* Other frame types (progressive, arithmetic, lossless) */
            if (m >= M_SOF2 && m <= M_SOF15 && m != M_DHT && m != M_JPG && m != M_DAC) {
                return 0;
            }
            break;      /* APPn, COM, DNL...: skipped */
        }
        p += len;
    }
}

int jpeg_size(const u8 *data, size_t size, int *width, int *height)
{
    struct dec *d = calloc(1, sizeof(*d));
    int ok;

    if (d == NULL) {
        return 0;
    }
    ok = parse(d, data, size, 1);
    *width = d->width;
    *height = d->height;
    free(d);
    return ok;
}

int jpeg_decode(const u8 *data, size_t size, struct jpeg_image *img)
{
    struct dec d;
    size_t need = 0, at = 0;
    u8 *rows;
    int i, x, y, w, h;

    if (!s_tables_ready) {
        make_tables();
    }
    memset(&d, 0, sizeof(d));
    if (!parse(&d, data, size, 1)) {
        return 0;
    }
    w = d.width;
    h = d.height;
    for (i = 0; i < d.ncomp; i++) {
        need += (size_t)d.c[i].stride * (size_t)(8 * d.c[i].bh);
    }
    need += 3 * (size_t)(w + 16);     /* the upsampled rows */
    if (need > img->planes_size) {
        free(img->planes);
        img->planes = malloc(need);
        img->planes_size = img->planes ? need : 0;
        if (img->planes == NULL) {
            return 0;
        }
    }
    if ((size_t)w * (size_t)h > img->pixels_size) {
        free(img->pixels);
        img->pixels = malloc((size_t)w * (size_t)h * sizeof(u32));
        img->pixels_size = img->pixels ? (size_t)w * (size_t)h : 0;
        if (img->pixels == NULL) {
            return 0;
        }
    }
    for (i = 0; i < d.ncomp; i++) {
        d.c[i].plane = img->planes + at;
        at += (size_t)d.c[i].stride * (size_t)(8 * d.c[i].bh);
    }
    rows = img->planes + at;
    /* Again from the start, decoding this time: the SOF is read again,
     * which leaves the planes. */
    d.frame = 0;
    if (!parse(&d, data, size, 0) || d.width != w || d.height != h) {
        return 0;
    }
    img->width = w;
    img->height = h;
    for (y = 0; y < h; y++) {
        u32 *out = img->pixels + (size_t)y * (size_t)w;
        u8 *r0 = rows, *r1 = rows + w + 16, *r2 = rows + 2 * (w + 16);

        upsample_row(&d, &d.c[0], y, r0);
        if (d.ncomp == 1) {
            for (x = 0; x < w; x++) {
                out[x] = (u32)r0[x] * 0x010101u;
            }
            continue;
        }
        upsample_row(&d, &d.c[1], y, r1);
        upsample_row(&d, &d.c[2], y, r2);
        for (x = 0; x < w; x++) {
            int yy = r0[x], cb = r1[x], cr = r2[x];

            out[x] = clamp_channel(yy + s_cr_r[cr]) << 16
                     | clamp_channel(yy + (int)((s_cb_g[cb] + s_cr_g[cr]) >> SCALEBITS)) << 8
                     | clamp_channel(yy + s_cb_b[cb]);
        }
    }
    return 1;
}

void jpeg_image_free(struct jpeg_image *img)
{
    free(img->pixels);
    free(img->planes);
    memset(img, 0, sizeof(*img));
}
