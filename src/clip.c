/*
 * clip.c - the Enhanced release's sounds (clip.h). Not in the original.
 */

#include "clip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fsb.h"
#include "release.h"
#include "unity.h"
#include "vorbis.h"

/* The block sizes of FMOD's Vorbis streams; the banks do not give them. */
#define VORBIS_BLOCK_SHORT 256
#define VORBIS_BLOCK_LONG 2048

#define SETUP_MARKER "\5vorbis"     /* a setup header's first bytes */
#define SETUP_MARKER_SIZE 7
#define SETUP_SIZE_MAX 16384u       /* the release's have 2474, 3771 and 4020 */
#define SETUPS_FOUND_MAX 128        /* in UnityPlayer.dll: 33 */
#define SETUPS_MAX 8                /* read; the release uses 3 */
#define SCAN_SIZE (1u << 20)

#define WAVE_HEADER 44u
#define WAVE_FIRST_MS 2000          /* decoded when the wave is asked for */
#define WAVE_UPDATE_MS 250          /* and then a frame (40 ms), for each wave */

struct clip {
    struct fsb *bank;
    const struct fsb_info *info;
    struct vorbis *vorbis;          /* NULL for PCM */
    const u8 *bytes;                /* PCM, not handed over yet */
    const s16 *decoded;             /* Vorbis, not handed over yet */
    int ready;                      /* frames of either */
    u32 left;                       /* frames of the clip still to come */
};

/* A wave not decoded to its end. */
struct wave {
    struct clip *clip;
    u8 *data;
    u32 done;                       /* frames */
    struct wave *next;
};

static struct {
    int opened;                     /* tried */
    int there;                      /* the tables were read */
    char player[RELEASE_PATH];      /* UnityPlayer.dll */
    u32 setup_at[SETUPS_FOUND_MAX]; /* where it has setup headers */
    int setup_at_count;
    struct {
        u32 crc;
        int channels;
        struct vorbis_setup *setup;
    } setups[SETUPS_MAX];
    int setup_count;
    struct wave *waves;
} s;

/* ------------------------------------------------------------------ */
/* The setup headers                                                   */

/* CRC-32 (the reversed polynomial 0xEDB88320), a byte more. */
static u32 crc32_byte(u32 crc, u8 byte)
{
    static u32 table[256];
    u32 i;
    int k;

    if (table[1] == 0) {
        for (i = 0; i < 256; i++) {
            u32 v = i;

            for (k = 0; k < 8; k++) {
                v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0);
            }
            table[i] = v;
        }
    }
    return crc >> 8 ^ table[(crc ^ byte) & 0xFF];
}

/* Every place in UnityPlayer.dll that starts as a setup header does. */
static void find_setups(void)
{
    FILE *f = fopen(s.player, "rb");
    u8 *block = malloc(SCAN_SIZE);
    size_t kept = 0, n;
    u32 base = 0;       /* the file offset of block[0] */

    while (f != NULL && block != NULL && (n = fread(block + kept, 1, SCAN_SIZE - kept, f)) > 0) {
        const u8 *p = block, *end = block + kept + n;

        while ((size_t)(end - p) >= SETUP_MARKER_SIZE
               && (p = memchr(p, SETUP_MARKER[0], (size_t)(end - p) - SETUP_MARKER_SIZE + 1)) != NULL) {
            if (memcmp(p, SETUP_MARKER, SETUP_MARKER_SIZE) == 0 && s.setup_at_count < SETUPS_FOUND_MAX) {
                s.setup_at[s.setup_at_count++] = base + (u32)(p - block);
            }
            p++;
        }
        /* A marker may cross into the next block. */
        n += kept;
        kept = SAN_MIN(n, (size_t)SETUP_MARKER_SIZE - 1);
        base += (u32)(n - kept);
        memmove(block, block + n - kept, kept);
    }
    free(block);
    if (f != NULL) {
        fclose(f);
    }
}

/* The setup header whose CRC-32 a bank names. Nothing gives its size:
 * the CRC is compared at every byte. */
static struct vorbis_setup *read_setup(u32 wanted, int channels)
{
    FILE *f = fopen(s.player, "rb");
    u8 *data = malloc(SETUP_SIZE_MAX);
    struct vorbis_setup *setup = NULL;
    int i;

    for (i = 0; f != NULL && data != NULL && i < s.setup_at_count && setup == NULL; i++) {
        u32 crc = 0xFFFFFFFFu;
        size_t n = 0, k;

        if (fseek(f, (long)s.setup_at[i], SEEK_SET) == 0) {
            n = fread(data, 1, SETUP_SIZE_MAX, f);
        }
        for (k = 0; k < n; k++) {
            crc = crc32_byte(crc, data[k]);
            if ((crc ^ 0xFFFFFFFFu) == wanted) {
                setup = vorbis_setup_open(data, k + 1, channels, VORBIS_BLOCK_SHORT, VORBIS_BLOCK_LONG);
                break;
            }
        }
    }
    free(data);
    if (f != NULL) {
        fclose(f);
    }
    return setup;
}

static const struct vorbis_setup *get_setup(u32 crc, int channels)
{
    int i;

    for (i = 0; i < s.setup_count; i++) {
        if (s.setups[i].crc == crc && s.setups[i].channels == channels) {
            return s.setups[i].setup;
        }
    }
    if (i == SETUPS_MAX) {
        return NULL;
    }
    /* Kept when it is not found too, so that it is looked for once. */
    s.setups[i].crc = crc;
    s.setups[i].channels = channels;
    s.setups[i].setup = read_setup(crc, channels);
    s.setup_count++;
    if (s.setups[i].setup == NULL) {
        fprintf(stderr, "sounds: no Vorbis setup %08X in %s; the sounds that need it are silent\n",
                (unsigned)crc, s.player);
    }
    return s.setups[i].setup;
}

/* Reads the tables on the first call. Returns whether there are sounds. */
static int clips_there(void)
{
    const struct release *r = release_get();

    if (s.opened) {
        return s.there;
    }
    s.opened = 1;
    if (r->kind != RELEASE_ENHANCED) {
        return 0;
    }
    if (r->unity[0] == 0 || r->unity_player[0] == 0) {
        fprintf(stderr, "sounds: the Enhanced release's sounds need its %s, not found from %s;"
                        " the game plays silent,\n"
                        "  and the gongs of chapter 8, which need their sounds, cannot be solved\n",
                r->unity[0] == 0 ? "Sanitarium_Data/sharedassets files" : "UnityPlayer.dll", r->root);
        return 0;
    }
    if (!unity_open(r->unity, r->language)) {
        fprintf(stderr, "sounds: the Enhanced release's sound tables were not found in %s;"
                        " the game plays silent,\n"
                        "  and the gongs of chapter 8, which need their sounds, cannot be solved\n", r->unity);
        return 0;
    }
    snprintf(s.player, sizeof(s.player), "%s", r->unity_player);
    find_setups();
    s.there = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* A clip                                                              */

static struct clip *clip_open(const struct unity_clip *where)
{
    struct clip *c = calloc(1, sizeof(*c));

    if (c == NULL) {
        return NULL;
    }
    c->bank = fsb_open(where->file, where->offset, where->size);
    if (c->bank == NULL) {
        clip_close(c);
        return NULL;
    }
    c->info = fsb_info(c->bank);
    c->left = c->info->frames;
    if (c->info->codec == FSB_VORBIS) {
        const struct vorbis_setup *setup = get_setup(c->info->setup_crc, c->info->channels);

        c->vorbis = setup != NULL ? vorbis_open(setup) : NULL;
        if (c->vorbis == NULL) {
            clip_close(c);
            return NULL;
        }
    }
    return c;
}

void clip_close(struct clip *c)
{
    if (c != NULL) {
        fsb_close(c->bank);
        vorbis_close(c->vorbis);
        free(c);
    }
}

int clip_rate(const struct clip *c)
{
    return c->info->rate;
}

int clip_channels(const struct clip *c)
{
    return c->info->channels;
}

/* More frames ready to hand over; 0 at the bank's end. */
static int next_frames(struct clip *c)
{
    const u8 *data;
    size_t size;

    while (fsb_next(c->bank, &data, &size)) {
        if (c->vorbis == NULL) {
            c->bytes = data;
            c->ready = (int)(size / (2u * (size_t)c->info->channels));
        } else {
            c->ready = vorbis_packet(c->vorbis, data, size, &c->decoded);
        }
        if (c->ready > 0) {
            return 1;
        }
        c->ready = 0;
    }
    return 0;
}

int clip_read(struct clip *c, s16 *samples, int frames)
{
    int channels = c->info->channels, done = 0;

    /* The last packets' samples after the clip's length are left out. */
    frames = (int)SAN_MIN((u32)frames, c->left);
    while (done < frames && (c->ready > 0 || next_frames(c))) {
        int n = SAN_MIN(frames - done, c->ready), i;

        if (c->vorbis != NULL) {
            memcpy(samples + done * channels, c->decoded, (size_t)(n * channels) * sizeof(*samples));
            c->decoded += n * channels;
        } else {
            for (i = 0; i < n * channels; i++) {
                samples[done * channels + i] = rd_s16(c->bytes + 2 * i);
            }
            c->bytes += 2 * n * channels;
        }
        c->ready -= n;
        done += n;
    }
    c->left -= (u32)done;
    return done;
}

struct clip *clip_movie_open(int number)
{
    struct unity_clip where;

    return clips_there() && unity_movie_sound(number, &where) ? clip_open(&where) : NULL;
}

/* ------------------------------------------------------------------ */
/* The waves                                                           */

/* The next `ms` of a wave. Returns 0 when it is finished. */
static int wave_decode(struct wave *w, int ms)
{
    s16 samples[4096];
    int channels = w->clip->info->channels;
    int left = (int)((u64)(u32)w->clip->info->rate * (u32)ms / 1000u);

    while (left > 0) {
        int want = SAN_MIN(left, (int)SAN_ARRAY_SIZE(samples) / channels), i;
        int n = clip_read(w->clip, samples, want);
        u8 *out = w->data + WAVE_HEADER + (size_t)w->done * 2u * (size_t)channels;

        for (i = 0; i < n * channels; i++) {
            wr_u16(out + 2 * i, (u16)samples[i]);
        }
        w->done += (u32)n;
        left -= n;
        if (n < want) {
            return 0;       /* the rest, if the bank is short, is silence */
        }
    }
    return w->done < w->clip->info->frames;
}

static void wave_free(struct wave *w)
{
    clip_close(w->clip);
    free(w);
}

static void wave_header(u8 *h, const struct fsb_info *info, u32 bytes)
{
    u32 frame = 2u * (u32)info->channels;

    memcpy(h, "RIFF", 4);
    wr_u32(h + 4, WAVE_HEADER - 8 + bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    wr_u32(h + 16, 16);
    wr_u16(h + 20, 1);                      /* PCM */
    wr_u16(h + 22, (u16)info->channels);
    wr_u32(h + 24, (u32)info->rate);
    wr_u32(h + 28, (u32)info->rate * frame);
    wr_u16(h + 32, (u16)frame);
    wr_u16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    wr_u32(h + 40, bytes);
}

u8 *clip_wave_open(int pack, u32 index, u32 *size)
{
    struct unity_clip where;
    struct wave *w;
    u64 bytes;

    if (!clips_there() || !unity_sound(pack, index, &where)) {
        return NULL;
    }
    w = calloc(1, sizeof(*w));
    if (w == NULL) {
        return NULL;
    }
    w->clip = clip_open(&where);
    bytes = w->clip != NULL ? (u64)w->clip->info->frames * 2u * (u32)w->clip->info->channels : 0;
    if (bytes > 0 && bytes < 0x7FFFFFFFu - WAVE_HEADER) {
        w->data = calloc((size_t)bytes + WAVE_HEADER, 1);
    }
    if (w->data == NULL) {
        wave_free(w);
        return NULL;
    }
    wave_header(w->data, w->clip->info, (u32)bytes);
    *size = (u32)bytes + WAVE_HEADER;
    if (wave_decode(w, WAVE_FIRST_MS)) {
        w->next = s.waves;
        s.waves = w;
        return w->data;
    } else {
        u8 *data = w->data;

        wave_free(w);
        return data;
    }
}

void clip_wave_close(u8 *wave)
{
    struct wave **at;

    for (at = &s.waves; *at != NULL; at = &(*at)->next) {
        if ((*at)->data == wave) {
            struct wave *w = *at;

            *at = w->next;
            wave_free(w);
            break;
        }
    }
    free(wave);
}

/* The mixer reads a wave while this writes further on in it. It plays 40
 * ms in the time this decodes WAVE_UPDATE_MS, after WAVE_FIRST_MS: the
 * two do not meet. */
void clip_update(void)
{
    struct wave **at = &s.waves;

    while (*at != NULL) {
        struct wave *w = *at;

        if (wave_decode(w, WAVE_UPDATE_MS)) {
            at = &w->next;
        } else {
            *at = w->next;
            wave_free(w);
        }
    }
}

void clip_shutdown(void)
{
    int i;

    while (s.waves != NULL) {
        struct wave *w = s.waves;

        s.waves = w->next;
        wave_free(w);       /* the data is the packs' */
    }
    for (i = 0; i < s.setup_count; i++) {
        vorbis_setup_close(s.setups[i].setup);
    }
    unity_close();
    memset(&s, 0, sizeof(s));
}
