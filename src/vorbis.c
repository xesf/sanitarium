/*
 * vorbis.c - a Vorbis I decoder (vorbis.h). Not in the original.
 *
 * Written from the text of the Vorbis I specification; the section
 * numbers below are its own. A packet is decoded in the order of section
 * 4.3: the mode and window, each channel's floor, the residues, the
 * inverse coupling, the floor curve times the residue, the inverse MDCT,
 * then the window and the overlap with the block before.
 *
 * Every index that a packet can produce is checked when the setup header
 * is read, so a damaged packet gives wrong samples at worst. Reading past
 * a packet's end gives zeros and sets a flag; the specification calls
 * that a normal end of packet (the residue decoded so far is used).
 */

#include "vorbis.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846

#define CHANNELS_MAX 8
#define BLOCK_MIN 64
#define BLOCK_MAX 8192
#define CODEWORD_MAX 32             /* bits */
#define CODEBOOK_SYNC 0x564342u     /* "BCV" */
#define UNUSED_ENTRY 0              /* a codeword length: no codeword */
#define FAST_BITS 10                /* codewords decoded by table */
#define FLOOR_1 1
#define FLOOR_PARTITIONS_MAX 31
#define FLOOR_CLASSES_MAX 16
#define FLOOR_CLASS_DIM_MAX 8
#define FLOOR_POINTS_MAX 65         /* section 7.2.2: at most 65 elements */
#define RESIDUE_CLASSES_MAX 64
#define RESIDUE_PASSES 8
#define SUBMAPS_MAX 16
#define NO_BOOK (-1)
#define BOOK_VALUES_MAX (1u << 24)  /* floats in one codebook's vectors */

struct bits {
    const u8 *p;
    size_t size, at;        /* bytes; `at` is the next to load */
    u64 hold;               /* the bits loaded, the next one lowest */
    int count;
    int end;                /* read past the end */
};

struct codebook {
    int dimensions;
    u32 entries;
    u8 *lengths;            /* a codeword's bits, 0 for none */
    /* The codewords of up to FAST_BITS bits by the next bits of the
     * packet: entry << 8 | length, 0 for a longer one. */
    u32 *fast;
    /* All codewords, sorted, first bit highest and aligned to bit 31. */
    u32 *codes;
    u32 *code_entries;
    u32 code_count;
    float *vectors;         /* entries * dimensions; NULL without a lookup */
};

struct floor1 {
    int partitions;
    u8 partition_class[FLOOR_PARTITIONS_MAX];
    u8 class_dim[FLOOR_CLASSES_MAX];
    u8 class_bits[FLOOR_CLASSES_MAX];
    s16 class_master[FLOOR_CLASSES_MAX];
    s16 class_books[FLOOR_CLASSES_MAX][8];
    int multiplier;
    int points;
    u16 x[FLOOR_POINTS_MAX];
    u8 order[FLOOR_POINTS_MAX];             /* the points by rising x */
    u8 low[FLOOR_POINTS_MAX], high[FLOOR_POINTS_MAX];   /* the neighbours */
};

struct residue {
    int type;
    u32 begin, end;
    u32 partition_size;
    int classes;
    int class_book;
    u8 *class_values;       /* each class_book entry's classes, one a partition */
    s16 books[RESIDUE_CLASSES_MAX][RESIDUE_PASSES];
};

struct mapping {
    int submaps;
    int couplings;
    u8 *magnitude, *angle;                  /* the coupled channels */
    u8 mux[CHANNELS_MAX];
    u8 floor[SUBMAPS_MAX], residue[SUBMAPS_MAX];
};

struct mode {
    int long_block;
    int mapping;
};

/* An inverse MDCT of n samples from n / 2 values. */
struct mdct {
    int n;
    float *twiddle;         /* n / 4 complex: exp(-i pi (8k + 1) / 4n) */
    float *roots;           /* the FFT's: exp(-2 i pi k / (n / 4)) */
    u16 *reversed;
    float *window;          /* n / 2: the window's rising half */
};

struct vorbis_setup {
    int channels;
    int block[2];
    int codebook_count, floor_count, residue_count, mapping_count, mode_count;
    int mode_bits;
    struct codebook *codebooks;
    struct floor1 *floors;
    struct residue *residues;
    struct mapping *mappings;
    struct mode *modes;
    struct mdct mdct[2];
    float decibels[256];    /* section 10.1: the floor's table */
};

struct vorbis {
    const struct vorbis_setup *setup;
    int previous;           /* the last block's size, 0 for none */
    float *spectrum[CHANNELS_MAX];      /* n / 2 */
    float *tail[CHANNELS_MAX];          /* the last block's right half */
    float *block;                       /* one channel's n samples */
    float *work;                        /* the FFT's, n / 2 */
    float *interleaved;                 /* residue 2's vector */
    u8 *classes;                        /* residue classes, a channel after another */
    int class_stride;
    s16 *out;
};

/* ------------------------------------------------------------------ */
/* The bits of a packet, lowest first (section 2)                      */

static void bits_start(struct bits *b, const u8 *data, size_t size)
{
    memset(b, 0, sizeof(*b));
    b->p = data;
    b->size = size;
}

/* At least 32 bits in `hold`, zeros after the packet's end. */
static void bits_fill(struct bits *b)
{
    while (b->count <= 56 && b->at < b->size) {
        b->hold |= (u64)b->p[b->at++] << b->count;
        b->count += 8;
    }
}

static void bits_skip(struct bits *b, int n)
{
    if (n > b->count) {
        b->end = 1;
        b->hold = 0;
        b->count = 0;
        return;
    }
    b->hold >>= n;
    b->count -= n;
}

/* 0 .. 32 bits; 0 past the end. */
static u32 bits_read(struct bits *b, int n)
{
    u32 v;

    if (n == 0) {
        return 0;
    }
    if (b->count < n) {
        bits_fill(b);
    }
    v = (u32)(b->hold & (((u64)1 << n) - 1));
    if (n > b->count) {
        v = 0;
    }
    bits_skip(b, n);
    return v;
}

/* Section 9.2.1: the bits that the value needs, 0 for 0. */
static int ilog(u32 v)
{
    int n = 0;

    while (v != 0) {
        n++;
        v >>= 1;
    }
    return n;
}

static u32 reverse32(u32 v)
{
    v = ((v >> 1) & 0x55555555u) | ((v & 0x55555555u) << 1);
    v = ((v >> 2) & 0x33333333u) | ((v & 0x33333333u) << 2);
    v = ((v >> 4) & 0x0F0F0F0Fu) | ((v & 0x0F0F0F0Fu) << 4);
    v = ((v >> 8) & 0x00FF00FFu) | ((v & 0x00FF00FFu) << 8);
    return (v >> 16) | (v << 16);
}

/* ------------------------------------------------------------------ */
/* Codebooks (section 3)                                               */

/* Section 9.2.2: a sign, a 10 bit exponent and a 21 bit mantissa. */
static float float32_unpack(u32 v)
{
    double mantissa = (double)(v & 0x1FFFFFu);
    int exponent = (int)((v & 0x7FE00000u) >> 21);

    return (float)ldexp(v & 0x80000000u ? -mantissa : mantissa, exponent - 788);
}

/* Section 9.2.3: the largest r with r ^ dimensions <= entries. */
static u32 lookup1_values(u32 entries, int dimensions)
{
    u32 r = 0;

    for (;;) {
        u64 power = 1;
        int i;

        for (i = 0; i < dimensions && power <= entries; i++) {
            power *= r + 1;
        }
        if (power > entries) {
            return r;
        }
        r++;
    }
}

struct code {
    u32 code, entry;
};

static int compare_codes(const void *a, const void *b)
{
    u32 x = ((const struct code *)a)->code, y = ((const struct code *)b)->code;

    return x < y ? -1 : x > y;
}

/* Section 3.2.1: each entry, in order, takes the lowest free codeword of
 * its length. At most one subtree is free at each depth, and the deepest
 * is the lowest. */
static int codebook_codewords(struct codebook *c)
{
    u32 free_code[CODEWORD_MAX + 1] = { 0 };
    u8 is_free[CODEWORD_MAX + 1] = { 0 };
    struct code *list;
    u32 i, used = 0, n = 0;
    int d, ok = 1;

    for (i = 0; i < c->entries; i++) {
        used += c->lengths[i] != UNUSED_ENTRY;
    }
    c->code_count = used;
    c->fast = calloc((size_t)1 << FAST_BITS, sizeof(*c->fast));
    c->codes = malloc(((size_t)used + 1) * sizeof(*c->codes));
    c->code_entries = malloc(((size_t)used + 1) * sizeof(*c->code_entries));
    list = malloc(((size_t)used + 1) * sizeof(*list));
    if (c->fast == NULL || c->codes == NULL || c->code_entries == NULL || list == NULL) {
        free(list);
        return 0;
    }
    is_free[0] = 1;
    for (i = 0; i < c->entries && ok; i++) {
        int length = c->lengths[i];
        u32 code;

        if (length == UNUSED_ENTRY) {
            continue;
        }
        for (d = length; d > 0 && !is_free[d]; d--) {
        }
        if (!is_free[d]) {
            ok = 0;     /* more codewords than the tree holds */
            break;
        }
        code = free_code[d];
        is_free[d] = 0;
        for (d++; d <= length; d++) {
            is_free[d] = 1;
            free_code[d] = code | (u32)1 << (CODEWORD_MAX - d);
        }
        list[n].code = code;
        list[n++].entry = i;
    }
    /* A tree with free places is damaged, but one codeword alone is
     * allowed: whatever the bit read, it is that entry. */
    if (ok && used > 1) {
        for (d = 0; d <= CODEWORD_MAX; d++) {
            ok = ok && !is_free[d];
        }
    }
    if (ok) {
        qsort(list, n, sizeof(*list), compare_codes);
        for (i = 0; i < n; i++) {
            int length = c->lengths[list[i].entry];

            c->codes[i] = list[i].code;
            c->code_entries[i] = list[i].entry;
            if (length <= FAST_BITS && used > 1) {
                u32 k = reverse32(list[i].code);

                for (; k < (u32)1 << FAST_BITS; k += (u32)1 << length) {
                    c->fast[k] = list[i].entry << 8 | (u32)length;
                }
            }
        }
    }
    free(list);
    return ok;
}

/* Section 3.3: the vector of each entry, made once. */
static int codebook_vectors(struct codebook *c, struct bits *b, int lookup)
{
    float minimum = float32_unpack(bits_read(b, 32));
    float delta = float32_unpack(bits_read(b, 32));
    int value_bits = (int)bits_read(b, 4) + 1;
    int sequence = (int)bits_read(b, 1);
    u32 count = lookup == 1 ? lookup1_values(c->entries, c->dimensions)
                            : c->entries * (u32)c->dimensions;
    u32 i, e;
    u16 *values;

    if ((u64)c->entries * (u32)c->dimensions > BOOK_VALUES_MAX || count == 0
        || (u64)count * (u32)value_bits > (u64)(b->size - b->at) * 8 + 64) {
        return 0;
    }
    values = malloc(count * sizeof(*values));
    c->vectors = malloc((size_t)c->entries * (size_t)c->dimensions * sizeof(*c->vectors));
    if (values == NULL || c->vectors == NULL) {
        free(values);
        return 0;
    }
    for (i = 0; i < count; i++) {
        values[i] = (u16)bits_read(b, value_bits);
    }
    for (e = 0; e < c->entries; e++) {
        float last = 0.0f;
        u32 divisor = 1;
        int k;

        for (k = 0; k < c->dimensions; k++) {
            u32 at = lookup == 1 ? e / divisor % count : e * (u32)c->dimensions + (u32)k;
            float v = (float)values[at] * delta + minimum + last;

            if (sequence) {
                last = v;
            }
            c->vectors[(size_t)e * (size_t)c->dimensions + (size_t)k] = v;
            if (lookup == 1 && divisor <= c->entries) {
                divisor *= count;
            }
        }
    }
    free(values);
    return 1;
}

/* Section 3.2.1. */
static int codebook_read(struct codebook *c, struct bits *b)
{
    u32 i;
    int lookup;

    if (bits_read(b, 24) != CODEBOOK_SYNC) {
        return 0;
    }
    c->dimensions = (int)bits_read(b, 16);
    c->entries = bits_read(b, 24);
    if (c->dimensions == 0 || c->entries == 0 || b->end) {
        return 0;
    }
    c->lengths = calloc(c->entries, 1);
    if (c->lengths == NULL) {
        return 0;
    }
    if (bits_read(b, 1)) {
        /* Ordered: how many entries have each length, rising. */
        int length = (int)bits_read(b, 5) + 1;

        for (i = 0; i < c->entries; length++) {
            u32 n = bits_read(b, ilog(c->entries - i));

            if (length > CODEWORD_MAX || n > c->entries - i || b->end) {
                return 0;
            }
            memset(c->lengths + i, length, n);
            i += n;
        }
    } else {
        int sparse = (int)bits_read(b, 1);

        for (i = 0; i < c->entries && !b->end; i++) {
            if (!sparse || bits_read(b, 1)) {
                c->lengths[i] = (u8)(bits_read(b, 5) + 1);
            }
        }
    }
    if (b->end || !codebook_codewords(c)) {
        return 0;
    }
    lookup = (int)bits_read(b, 4);
    if (lookup > 2 || (lookup != 0 && !codebook_vectors(c, b, lookup))) {
        return 0;
    }
    return !b->end;
}

/* The next codeword's entry; -1 at the packet's end. */
static int codebook_entry(const struct codebook *c, struct bits *b)
{
    u32 fast, key, lo, hi;
    int length;

    if (b->count < CODEWORD_MAX) {
        bits_fill(b);
    }
    fast = c->fast[b->hold & (((u32)1 << FAST_BITS) - 1)];
    if (fast != 0) {
        bits_skip(b, (int)(fast & 0xFF));
        return b->end ? -1 : (int)(fast >> 8);
    }
    if (c->code_count == 0) {
        b->end = 1;
        return -1;
    }
    /* The last codeword that is not above the next 32 bits. */
    key = reverse32((u32)b->hold);
    lo = 0;
    hi = c->code_count;
    while (hi - lo > 1) {
        u32 mid = (lo + hi) / 2;

        if (c->codes[mid] <= key) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    length = c->lengths[c->code_entries[lo]];
    bits_skip(b, length);
    return b->end ? -1 : (int)c->code_entries[lo];
}

/* ------------------------------------------------------------------ */
/* The setup header (section 4.2.4)                                    */

/* Section 7.2.2. */
static int floor_read(const struct vorbis_setup *s, struct floor1 *f, struct bits *b)
{
    int i, k, classes = 0, range_bits;

    if (bits_read(b, 16) != FLOOR_1) {
        return 0;
    }
    f->partitions = (int)bits_read(b, 5);
    for (i = 0; i < f->partitions; i++) {
        f->partition_class[i] = (u8)bits_read(b, 4);
        classes = SAN_MAX(classes, f->partition_class[i] + 1);
    }
    for (i = 0; i < classes; i++) {
        f->class_dim[i] = (u8)(bits_read(b, 3) + 1);
        f->class_bits[i] = (u8)bits_read(b, 2);
        f->class_master[i] = NO_BOOK;
        if (f->class_bits[i] != 0) {
            f->class_master[i] = (s16)bits_read(b, 8);
            if (f->class_master[i] >= s->codebook_count) {
                return 0;
            }
        }
        for (k = 0; k < 1 << f->class_bits[i]; k++) {
            f->class_books[i][k] = (s16)((int)bits_read(b, 8) - 1);
            if (f->class_books[i][k] >= s->codebook_count) {
                return 0;
            }
        }
    }
    f->multiplier = (int)bits_read(b, 2) + 1;
    range_bits = (int)bits_read(b, 4);
    f->x[0] = 0;
    f->x[1] = (u16)(1 << range_bits);
    f->points = 2;
    for (i = 0; i < f->partitions; i++) {
        for (k = 0; k < f->class_dim[f->partition_class[i]]; k++) {
            if (f->points >= FLOOR_POINTS_MAX) {
                return 0;
            }
            f->x[f->points++] = (u16)bits_read(b, range_bits);
        }
    }
    /* Their order, by insertion, and each one's neighbours among the
     * points before it (sections 9.2.4, 9.2.5). */
    for (i = 0; i < f->points; i++) {
        for (k = i; k > 0 && f->x[f->order[k - 1]] > f->x[i]; k--) {
            f->order[k] = f->order[k - 1];
        }
        if (k > 0 && f->x[f->order[k - 1]] == f->x[i]) {
            return 0;       /* every x is there once */
        }
        f->order[k] = (u8)i;
    }
    for (i = 2; i < f->points; i++) {
        int low = 0, high = 1;

        for (k = 0; k < i; k++) {
            if (f->x[k] < f->x[i] && f->x[k] > f->x[low]) {
                low = k;
            }
            if (f->x[k] > f->x[i] && f->x[k] < f->x[high]) {
                high = k;
            }
        }
        f->low[i] = (u8)low;
        f->high[i] = (u8)high;
    }
    return !b->end;
}

/* Section 8.6.1. */
static int residue_read(const struct vorbis_setup *s, struct residue *r, struct bits *b)
{
    u8 cascade[RESIDUE_CLASSES_MAX];
    const struct codebook *book;
    u32 e;
    int i, k;

    r->type = (int)bits_read(b, 16);
    r->begin = bits_read(b, 24);
    r->end = bits_read(b, 24);
    r->partition_size = bits_read(b, 24) + 1;
    r->classes = (int)bits_read(b, 6) + 1;
    r->class_book = (int)bits_read(b, 8);
    if (r->type > 2 || r->end < r->begin || r->class_book >= s->codebook_count) {
        return 0;
    }
    for (i = 0; i < r->classes; i++) {
        int low = (int)bits_read(b, 3);

        cascade[i] = (u8)(low | (bits_read(b, 1) ? (int)bits_read(b, 5) << 3 : 0));
    }
    for (i = 0; i < r->classes; i++) {
        for (k = 0; k < RESIDUE_PASSES; k++) {
            int n = NO_BOOK;

            if (cascade[i] & (1 << k)) {
                n = (int)bits_read(b, 8);
                if (n >= s->codebook_count || s->codebooks[n].vectors == NULL
                    || r->partition_size % (u32)s->codebooks[n].dimensions != 0) {
                    return 0;
                }
            }
            r->books[i][k] = (s16)n;
        }
    }
    /* An entry of the class book is its partitions' classes as the
     * digits of a number, the first one highest. */
    book = &s->codebooks[r->class_book];
    if ((u64)book->entries * (u32)book->dimensions > BOOK_VALUES_MAX) {
        return 0;
    }
    r->class_values = malloc((size_t)book->entries * (size_t)book->dimensions);
    if (r->class_values == NULL) {
        return 0;
    }
    for (e = 0; e < book->entries; e++) {
        u32 v = e;

        for (k = book->dimensions - 1; k >= 0; k--) {
            r->class_values[(size_t)e * (size_t)book->dimensions + (size_t)k] = (u8)(v % (u32)r->classes);
            v /= (u32)r->classes;
        }
    }
    return !b->end;
}

/* Section 4.2.4, "Mappings": type 0, the only one. */
static int mapping_read(const struct vorbis_setup *s, struct mapping *m, struct bits *b)
{
    int i, channel_bits = ilog((u32)s->channels - 1);

    if (bits_read(b, 16) != 0) {
        return 0;
    }
    m->submaps = bits_read(b, 1) ? (int)bits_read(b, 4) + 1 : 1;
    if (bits_read(b, 1)) {
        m->couplings = (int)bits_read(b, 8) + 1;
        m->magnitude = calloc((size_t)m->couplings, 1);
        m->angle = calloc((size_t)m->couplings, 1);
        if (m->magnitude == NULL || m->angle == NULL) {
            return 0;
        }
        for (i = 0; i < m->couplings; i++) {
            m->magnitude[i] = (u8)bits_read(b, channel_bits);
            m->angle[i] = (u8)bits_read(b, channel_bits);
            if (m->magnitude[i] == m->angle[i] || m->magnitude[i] >= s->channels
                || m->angle[i] >= s->channels) {
                return 0;
            }
        }
    }
    if (bits_read(b, 2) != 0) {
        return 0;
    }
    if (m->submaps > 1) {
        for (i = 0; i < s->channels; i++) {
            m->mux[i] = (u8)bits_read(b, 4);
            if (m->mux[i] >= m->submaps) {
                return 0;
            }
        }
    }
    for (i = 0; i < m->submaps; i++) {
        bits_read(b, 8);        /* the time configuration: not used */
        m->floor[i] = (u8)bits_read(b, 8);
        m->residue[i] = (u8)bits_read(b, 8);
        if (m->floor[i] >= s->floor_count || m->residue[i] >= s->residue_count) {
            return 0;
        }
    }
    return !b->end;
}

static int mdct_make(struct mdct *m, int n)
{
    int quarter = n / 4, i, k;

    m->n = n;
    m->twiddle = malloc((size_t)quarter * 2 * sizeof(float));
    m->roots = malloc((size_t)quarter * 2 * sizeof(float));
    m->reversed = malloc((size_t)quarter * sizeof(*m->reversed));
    m->window = malloc((size_t)(n / 2) * sizeof(float));
    if (m->twiddle == NULL || m->roots == NULL || m->reversed == NULL || m->window == NULL) {
        return 0;
    }
    for (i = 0; i < quarter; i++) {
        double t = PI * (8.0 * i + 1.0) / (4.0 * n), r = 2.0 * PI * i / quarter;
        int v = 0;

        m->twiddle[2 * i] = (float)cos(t);
        m->twiddle[2 * i + 1] = (float)-sin(t);
        m->roots[2 * i] = (float)cos(r);
        m->roots[2 * i + 1] = (float)-sin(r);
        for (k = 1; k < quarter; k <<= 1) {
            v = v << 1 | ((i & k) != 0);
        }
        m->reversed[i] = (u16)v;
    }
    /* Section 4.3.1: the slope sin(pi / 2 sin^2(x)). */
    for (i = 0; i < n / 2; i++) {
        double s = sin((i + 0.5) / n * PI);

        m->window[i] = (float)sin(PI / 2 * s * s);
    }
    return 1;
}

static int is_block_size(int n)
{
    return n >= BLOCK_MIN && n <= BLOCK_MAX && (n & (n - 1)) == 0;
}

static int setup_read(struct vorbis_setup *s, struct bits *b)
{
    int i;

    s->codebook_count = (int)bits_read(b, 8) + 1;
    s->codebooks = calloc((size_t)s->codebook_count, sizeof(*s->codebooks));
    for (i = 0; s->codebooks != NULL && i < s->codebook_count; i++) {
        if (!codebook_read(&s->codebooks[i], b)) {
            return 0;
        }
    }
    for (i = (int)bits_read(b, 6) + 1; i > 0; i--) {
        if (bits_read(b, 16) != 0) {    /* the time transforms: placeholders */
            return 0;
        }
    }
    s->floor_count = (int)bits_read(b, 6) + 1;
    s->floors = calloc((size_t)s->floor_count, sizeof(*s->floors));
    for (i = 0; s->floors != NULL && i < s->floor_count; i++) {
        if (!floor_read(s, &s->floors[i], b)) {
            return 0;
        }
    }
    s->residue_count = (int)bits_read(b, 6) + 1;
    s->residues = calloc((size_t)s->residue_count, sizeof(*s->residues));
    for (i = 0; s->residues != NULL && i < s->residue_count; i++) {
        if (!residue_read(s, &s->residues[i], b)) {
            return 0;
        }
    }
    s->mapping_count = (int)bits_read(b, 6) + 1;
    s->mappings = calloc((size_t)s->mapping_count, sizeof(*s->mappings));
    for (i = 0; s->mappings != NULL && i < s->mapping_count; i++) {
        if (!mapping_read(s, &s->mappings[i], b)) {
            return 0;
        }
    }
    s->mode_count = (int)bits_read(b, 6) + 1;
    s->mode_bits = ilog((u32)s->mode_count - 1);
    s->modes = calloc((size_t)s->mode_count, sizeof(*s->modes));
    for (i = 0; s->modes != NULL && i < s->mode_count; i++) {
        s->modes[i].long_block = (int)bits_read(b, 1);
        if (bits_read(b, 16) != 0 || bits_read(b, 16) != 0) {   /* window, transform */
            return 0;
        }
        s->modes[i].mapping = (int)bits_read(b, 8);
        if (s->modes[i].mapping >= s->mapping_count) {
            return 0;
        }
    }
    return s->codebooks != NULL && s->floors != NULL && s->residues != NULL && s->mappings != NULL
           && s->modes != NULL && bits_read(b, 1) == 1 && !b->end;
}

struct vorbis_setup *vorbis_setup_open(const u8 *data, size_t size, int channels, int short_block,
                                       int long_block)
{
    static const u8 marker[7] = { 5, 'v', 'o', 'r', 'b', 'i', 's' };
    struct vorbis_setup *s;
    struct bits b;
    int i;

    if (size < sizeof(marker) || memcmp(data, marker, sizeof(marker)) != 0 || channels < 1
        || channels > CHANNELS_MAX || !is_block_size(short_block) || !is_block_size(long_block)
        || short_block > long_block) {
        return NULL;
    }
    s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->channels = channels;
    s->block[0] = short_block;
    s->block[1] = long_block;
    bits_start(&b, data + sizeof(marker), size - sizeof(marker));
    if (!setup_read(s, &b) || !mdct_make(&s->mdct[0], short_block) || !mdct_make(&s->mdct[1], long_block)) {
        vorbis_setup_close(s);
        return NULL;
    }
    /* Section 10.1 lists 256 values, 7 / 256 of a decade apart, up to 1. */
    for (i = 0; i < 256; i++) {
        s->decibels[i] = (float)pow(10.0, 7.0 * (i - 255) / 256.0);
    }
    return s;
}

void vorbis_setup_close(struct vorbis_setup *s)
{
    int i;

    if (s == NULL) {
        return;
    }
    for (i = 0; s->codebooks != NULL && i < s->codebook_count; i++) {
        free(s->codebooks[i].lengths);
        free(s->codebooks[i].fast);
        free(s->codebooks[i].codes);
        free(s->codebooks[i].code_entries);
        free(s->codebooks[i].vectors);
    }
    for (i = 0; s->residues != NULL && i < s->residue_count; i++) {
        free(s->residues[i].class_values);
    }
    for (i = 0; s->mappings != NULL && i < s->mapping_count; i++) {
        free(s->mappings[i].magnitude);
        free(s->mappings[i].angle);
    }
    for (i = 0; i < 2; i++) {
        free(s->mdct[i].twiddle);
        free(s->mdct[i].roots);
        free(s->mdct[i].reversed);
        free(s->mdct[i].window);
    }
    free(s->codebooks);
    free(s->floors);
    free(s->residues);
    free(s->mappings);
    free(s->modes);
    free(s);
}

/* ------------------------------------------------------------------ */
/* Floor 1 (section 7.2)                                               */

/* Section 7.2.3: the points' values. Returns 0 for a channel without a
 * floor in this packet. */
static int floor_decode(const struct vorbis_setup *s, const struct floor1 *f, struct bits *b, int *y)
{
    static const int ranges[4] = { 256, 128, 86, 64 };
    int range = ranges[f->multiplier - 1], range_bits = ilog((u32)range - 1);
    int i, k, at = 2;

    if (!bits_read(b, 1) || b->end) {
        return 0;
    }
    y[0] = (int)bits_read(b, range_bits);
    y[1] = (int)bits_read(b, range_bits);
    for (i = 0; i < f->partitions; i++) {
        int c = f->partition_class[i], sub_bits = f->class_bits[c], select = 0;

        if (sub_bits != 0) {
            select = codebook_entry(&s->codebooks[f->class_master[c]], b);
        }
        for (k = 0; k < f->class_dim[c] && !b->end; k++) {
            int book = f->class_books[c][select & ((1 << sub_bits) - 1)];

            select >>= sub_bits;
            y[at + k] = book == NO_BOOK ? 0 : codebook_entry(&s->codebooks[book], b);
        }
        at += f->class_dim[c];
    }
    return !b->end;
}

/* Section 9.2.6: the line between two points, at x. */
static int render_point(int x0, int y0, int x1, int y1, int x)
{
    int dy = y1 - y0, off = abs(dy) * (x - x0) / (x1 - x0);

    return dy < 0 ? y0 - off : y0 + off;
}

/* Section 9.2.7, with the curve times the residue as it is drawn. */
static void render_line(const float *decibels, int x0, int y0, int x1, int y1, float *v, int n)
{
    int dy = y1 - y0, adx = x1 - x0, base = dy / adx, step = dy < 0 ? base - 1 : base + 1;
    int ady = abs(dy) - abs(base) * adx, y = y0, err = 0, x;

    n = SAN_MIN(n, x1);
    for (x = x0; x < n; x++) {
        v[x] *= decibels[y & 255];
        err += ady;
        if (err >= adx) {
            err -= adx;
            y += step;
        } else {
            y += base;
        }
    }
}

/* Section 7.2.4: the curve, times the residue in `v` (n values). */
static void floor_apply(const struct vorbis_setup *s, const struct floor1 *f, int *y, float *v, int n)
{
    static const int ranges[4] = { 256, 128, 86, 64 };
    int range = ranges[f->multiplier - 1];
    u8 used[FLOOR_POINTS_MAX];
    int i, lx = 0, ly;

    used[0] = used[1] = 1;
    for (i = 2; i < f->points; i++) {
        int lo = f->low[i], hi = f->high[i];
        int predicted = render_point(f->x[lo], y[lo], f->x[hi], y[hi], f->x[i]);
        int value = y[i], high_room = range - predicted, low_room = predicted;
        int room = 2 * SAN_MIN(high_room, low_room);

        used[i] = value != 0;
        if (value == 0) {
            y[i] = predicted;
            continue;
        }
        used[lo] = used[hi] = 1;
        if (value >= room) {
            y[i] = high_room > low_room ? value - low_room + predicted : predicted - value + high_room - 1;
        } else {
            y[i] = value & 1 ? predicted - (value + 1) / 2 : predicted + value / 2;
        }
        /* Only a damaged packet leaves the range. */
        y[i] = SAN_CLAMP(y[i], 0, range - 1);
    }
    ly = y[0] * f->multiplier;
    for (i = 1; i < f->points; i++) {
        int k = f->order[i];

        if (used[k]) {
            int hx = f->x[k], hy = y[k] * f->multiplier;

            if (lx < n) {
                render_line(s->decibels, lx, ly, hx, hy, v, n);
            }
            lx = hx;
            ly = hy;
        }
    }
    for (i = lx; i < n; i++) {
        v[i] *= s->decibels[ly & 255];
    }
}

/* ------------------------------------------------------------------ */
/* Residues (section 8)                                                */

/* One partition of `size` values at `v`, added from the book's vectors:
 * type 0 spreads each vector over the partition, 1 and 2 lay them one
 * after another. Returns 0 at the packet's end. */
static int residue_partition(const struct codebook *book, struct bits *b, int type, float *v, u32 size)
{
    u32 dim = (u32)book->dimensions, i, k;

    if (type == 0) {
        u32 step = size / dim;

        for (i = 0; i < step; i++) {
            int e = codebook_entry(book, b);
            const float *vec;

            if (e < 0) {
                return 0;
            }
            vec = book->vectors + (size_t)e * dim;
            for (k = 0; k < dim; k++) {
                v[i + k * step] += vec[k];
            }
        }
        return 1;
    }
    for (i = 0; i < size; i += dim) {
        int e = codebook_entry(book, b);
        const float *vec;

        if (e < 0) {
            return 0;
        }
        vec = book->vectors + (size_t)e * dim;
        for (k = 0; k < dim; k++) {
            v[i + k] += vec[k];
        }
    }
    return 1;
}

/* Section 8.6.2: `count` vectors of n values (already zero); a NULL one
 * is not in the packet. */
static void residue_vectors(struct vorbis *v, const struct residue *r, struct bits *b, float **vectors,
                            int count, u32 n)
{
    const struct vorbis_setup *s = v->setup;
    const struct codebook *class_book = &s->codebooks[r->class_book];
    u32 begin = SAN_MIN(r->begin, n), end = SAN_MIN(r->end, n);
    u32 partitions = (end - begin) / r->partition_size, per_word = (u32)class_book->dimensions;
    int pass, j;

    for (pass = 0; pass < RESIDUE_PASSES; pass++) {
        u32 at = 0;

        while (at < partitions) {
            u32 k;

            if (pass == 0) {
                for (j = 0; j < count; j++) {
                    int e;

                    if (vectors[j] == NULL) {
                        continue;
                    }
                    e = codebook_entry(class_book, b);
                    if (e < 0) {
                        return;
                    }
                    memcpy(v->classes + (size_t)j * (size_t)v->class_stride + at,
                           r->class_values + (size_t)e * per_word, SAN_MIN(per_word, partitions - at));
                }
            }
            for (k = 0; k < per_word && at < partitions; k++, at++) {
                for (j = 0; j < count; j++) {
                    int book;

                    if (vectors[j] == NULL) {
                        continue;
                    }
                    book = r->books[v->classes[(size_t)j * (size_t)v->class_stride + at]][pass];
                    if (book != NO_BOOK
                        && !residue_partition(&s->codebooks[book], b, r->type,
                                              vectors[j] + begin + at * r->partition_size, r->partition_size)) {
                        return;
                    }
                }
            }
        }
    }
}

static void residue_decode(struct vorbis *v, const struct residue *r, struct bits *b, float **vectors,
                           int count, u32 n)
{
    int j, any = 0;
    u32 i;

    for (j = 0; j < count; j++) {
        any |= vectors[j] != NULL;
    }
    if (!any) {
        return;
    }
    if (r->type != 2 || count == 1) {
        residue_vectors(v, r, b, vectors, count, n);
        return;
    }
    /* Section 8.6.5: one vector with the channels interleaved. */
    memset(v->interleaved, 0, (size_t)n * (size_t)count * sizeof(float));
    residue_vectors(v, r, b, &v->interleaved, 1, n * (u32)count);
    for (j = 0; j < count; j++) {
        for (i = 0; vectors[j] != NULL && i < n; i++) {
            vectors[j][i] = v->interleaved[i * (u32)count + (u32)j];
        }
    }
}

/* ------------------------------------------------------------------ */
/* The inverse MDCT (section 4.3.7)                                    */

/* A complex FFT of n values in place, n a power of 2. The input is in
 * bit reversed order. Two steps of radix 2 at a time. */
static void fft(const struct mdct *m, float *z, int n)
{
    int size = 1, i, k;

    if ((ilog((u32)n) - 1) & 1) {
        for (i = 0; i < 2 * n; i += 4) {
            float re = z[i + 2], im = z[i + 3];

            z[i + 2] = z[i] - re;
            z[i + 3] = z[i + 1] - im;
            z[i] += re;
            z[i + 1] += im;
        }
        size = 2;
    }
    for (; size < n; size *= 4) {
        int step = n / (4 * size);

        for (k = 0; k < size; k++) {
            /* exp(-2 i pi k / 4 size) and its square and cube; the second
             * quarter comes first out of the bit reversal. */
            const float *r1 = m->roots + 2 * (k * step), *r2 = m->roots + 4 * (k * step);
            const float *r3 = m->roots + 6 * (k * step);

            for (i = k; i < n; i += 4 * size) {
                float *a = z + 2 * i, *b = a + 2 * size, *c = b + 2 * size, *d = c + 2 * size;
                float br = b[0] * r2[0] - b[1] * r2[1], bi = b[0] * r2[1] + b[1] * r2[0];
                float cr = c[0] * r1[0] - c[1] * r1[1], ci = c[0] * r1[1] + c[1] * r1[0];
                float dr = d[0] * r3[0] - d[1] * r3[1], di = d[0] * r3[1] + d[1] * r3[0];
                float sr = a[0] + br, si = a[1] + bi, tr = a[0] - br, ti = a[1] - bi;
                float ur = cr + dr, ui = ci + di, vr = ci - di, vi = dr - cr;

                a[0] = sr + ur;
                a[1] = si + ui;
                b[0] = tr + vr;
                b[1] = ti + vi;
                c[0] = sr - ur;
                c[1] = si - ui;
                d[0] = tr - vr;
                d[1] = ti - vi;
            }
        }
    }
}

/* n / 2 values of `in` to the n samples of `out`:
 *   out[i] = sum of in[k] cos(2 pi / n (i + 1/2 + n/4) (k + 1/2))
 * The cosine's symmetries give all n from the first n / 2 of a DCT-IV,
 * which is an FFT of n / 4 complex values between two twiddles. */
static void mdct_inverse(const struct mdct *m, const float *in, float *out, float *z)
{
    int n = m->n, half = n / 2, quarter = n / 4, i;

    for (i = 0; i < quarter; i++) {
        float re = in[2 * i], im = in[half - 1 - 2 * i];
        float c = m->twiddle[2 * i], s = m->twiddle[2 * i + 1];
        int to = 2 * m->reversed[i];

        z[to] = re * c - im * s;
        z[to + 1] = re * s + im * c;
    }
    fft(m, z, quarter);
    for (i = 0; i < quarter; i++) {
        float c = m->twiddle[2 * i], s = m->twiddle[2 * i + 1];
        float even = z[2 * i] * c - z[2 * i + 1] * s;               /* the DCT-IV at 2 i */
        float odd = -(z[2 * i] * s + z[2 * i + 1] * c);             /* and at half - 1 - 2 i */
        int e = 2 * i, o = half - 1 - 2 * i;

        /* out[i] is the DCT-IV at i + n/4; past n/2 it is mirrored and
         * negative, and past n negative. */
        if (e >= quarter) {
            out[e - quarter] = even;
        } else {
            out[e + half + quarter] = -even;
        }
        out[half + quarter - 1 - e] = -even;
        if (o >= quarter) {
            out[o - quarter] = odd;
        } else {
            out[o + half + quarter] = -odd;
        }
        out[half + quarter - 1 - o] = -odd;
    }
}

/* ------------------------------------------------------------------ */
/* A stream's packets (section 4.3)                                    */

struct vorbis *vorbis_open(const struct vorbis_setup *setup)
{
    struct vorbis *v = calloc(1, sizeof(*v));
    size_t half = (size_t)setup->block[1] / 2, channels = (size_t)setup->channels;
    int i, ok = 1;

    if (v == NULL) {
        return NULL;
    }
    v->setup = setup;
    for (i = 0; i < setup->channels; i++) {
        v->spectrum[i] = malloc(half * sizeof(float));
        v->tail[i] = malloc(half * sizeof(float));
        ok = ok && v->spectrum[i] != NULL && v->tail[i] != NULL;
    }
    /* A partition holds at least one value. */
    v->class_stride = (int)(half * channels);
    v->classes = malloc(half * channels * channels);
    v->interleaved = malloc(half * channels * sizeof(float));
    v->block = malloc(2 * half * sizeof(float));
    v->work = malloc(half * sizeof(float));
    v->out = malloc(half * channels * sizeof(s16));
    if (!ok || v->classes == NULL || v->interleaved == NULL || v->block == NULL || v->work == NULL
        || v->out == NULL) {
        vorbis_close(v);
        return NULL;
    }
    return v;
}

void vorbis_close(struct vorbis *v)
{
    int i;

    if (v == NULL) {
        return;
    }
    for (i = 0; i < CHANNELS_MAX; i++) {
        free(v->spectrum[i]);
        free(v->tail[i]);
    }
    free(v->classes);
    free(v->interleaved);
    free(v->block);
    free(v->work);
    free(v->out);
    free(v);
}

/* Section 4.3.5: a magnitude and an angle back to two channels. */
static void uncouple(float *magnitude, float *angle, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        float m = magnitude[i], a = angle[i];

        if (m > 0) {
            if (a > 0) {
                angle[i] = m - a;
            } else {
                angle[i] = m;
                magnitude[i] = m + a;
            }
        } else if (a > 0) {
            angle[i] = m + a;
        } else {
            angle[i] = m;
            magnitude[i] = m - a;
        }
    }
}

static s16 to_s16(float x)
{
    float v = x * 32768.0f;

    if (v >= 32767.0f) {
        return 32767;
    }
    if (v <= -32768.0f) {
        return -32768;
    }
    return (s16)(v < 0 ? v - 0.5f : v + 0.5f);
}

/* Section 4.3.8: the last block's right half and this one's left half
 * meet at the middle of the shorter slope. Both halves are windowed
 * here, so that the flat parts of a window are not multiplied. */
static int overlap(struct vorbis *v, int channel, int n)
{
    const struct vorbis_setup *s = v->setup;
    const float *tail = v->tail[channel], *block = v->block;
    int before = v->previous, slope = SAN_MIN(before, n) / 2, count = before / 4 + n / 4;
    const float *w = s->mdct[slope == s->block[0] / 2 ? 0 : 1].window;
    int lead = before / 4 - slope / 2;      /* the last block alone */
    int from = n / 4 - slope / 2;           /* this block's zeros */
    int step = s->channels, i, at = channel;

    for (i = 0; i < lead; i++, at += step) {
        v->out[at] = to_s16(tail[i]);
    }
    for (i = 0; i < slope; i++, at += step) {
        v->out[at] = to_s16(tail[lead + i] * w[slope - 1 - i] + block[from + i] * w[i]);
    }
    for (i = from + slope; i < n / 2; i++, at += step) {
        v->out[at] = to_s16(block[i]);
    }
    return count;
}

int vorbis_packet(struct vorbis *v, const u8 *data, size_t size, const s16 **samples)
{
    const struct vorbis_setup *s = v->setup;
    const struct mapping *map;
    int y[CHANNELS_MAX][FLOOR_POINTS_MAX];
    int has_floor[CHANNELS_MAX], silent[CHANNELS_MAX];
    struct bits b;
    int mode, n, i, k, count = 0;

    *samples = v->out;
    bits_start(&b, data, size);
    if (bits_read(&b, 1) != 0 || b.end) {
        return -1;      /* not an audio packet, or an empty one */
    }
    mode = (int)bits_read(&b, s->mode_bits);
    if (mode >= s->mode_count || b.end) {
        return -1;
    }
    map = &s->mappings[s->modes[mode].mapping];
    n = s->block[s->modes[mode].long_block];
    if (s->modes[mode].long_block) {
        /* Whether the blocks around are long: their sizes say so too. */
        bits_read(&b, 2);
        if (b.end) {
            return -1;
        }
    }
    for (i = 0; i < s->channels; i++) {
        memset(y[i], 0, sizeof(y[i]));
        has_floor[i] = floor_decode(s, &s->floors[map->floor[map->mux[i]]], &b, y[i]);
        silent[i] = !has_floor[i];
        memset(v->spectrum[i], 0, (size_t)(n / 2) * sizeof(float));
    }
    /* Section 4.3.3: a coupled pair is read when either has a floor. */
    for (i = 0; i < map->couplings; i++) {
        if (!silent[map->magnitude[i]] || !silent[map->angle[i]]) {
            silent[map->magnitude[i]] = silent[map->angle[i]] = 0;
        }
    }
    for (i = 0; i < map->submaps && !b.end; i++) {
        float *vectors[CHANNELS_MAX];
        int in_submap = 0;

        for (k = 0; k < s->channels; k++) {
            if (map->mux[k] == i) {
                vectors[in_submap++] = silent[k] ? NULL : v->spectrum[k];
            }
        }
        /* Type 2 reads all its channels when it reads one. */
        if (s->residues[map->residue[i]].type == 2) {
            int any = 0;

            for (k = 0; k < in_submap; k++) {
                any |= vectors[k] != NULL;
            }
            if (!any) {
                continue;
            }
        }
        residue_decode(v, &s->residues[map->residue[i]], &b, vectors, in_submap, (u32)n / 2);
    }
    for (i = map->couplings - 1; i >= 0; i--) {
        uncouple(v->spectrum[map->magnitude[i]], v->spectrum[map->angle[i]], n / 2);
    }
    for (i = 0; i < s->channels; i++) {
        if (has_floor[i]) {
            floor_apply(s, &s->floors[map->floor[map->mux[i]]], y[i], v->spectrum[i], n / 2);
            mdct_inverse(&s->mdct[s->modes[mode].long_block], v->spectrum[i], v->block, v->work);
        } else {
            memset(v->block, 0, (size_t)n * sizeof(float));
        }
        if (v->previous != 0) {
            count = overlap(v, i, n);
        }
        memcpy(v->tail[i], v->block + n / 2, (size_t)(n / 2) * sizeof(float));
    }
    v->previous = n;
    return count;
}
