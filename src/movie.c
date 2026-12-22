/*
 * movie.c - Movie_: the movies, Smacker in Vids/ or the Enhanced
 * release's WebM (movie.h).
 *
 * sntrm.exe plays a movie in a loop of its own, Movie_playMovie
 * (0x432E20): the picture centred on the 640 x 480 screen (the movies are
 * 640 x 160 shown with every other line black, so 640 x 320 at y 80), and
 * the captions below it from rows 400 to 480. A key or a click ends it.
 *
 * Captions come from vids.cap, an INI file: section [MOVnnn], key
 * CAPTION, triples "first last index" of frames; the text is entry
 * index of a run per movie in pack 0 (0x445810).
 */

#include "movie.h"
#include "config.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "clip.h"
#include "cursor.h"
#include "hd.h"
#include "input.h"
#include "platform.h"
#include "release.h"
#include "resource.h"
#include "screen.h"
#include "smacker.h"
#include "sound.h"
#include "text.h"
#include "vp8.h"
#include "webm.h"

int g_movie_subtitles = 1;
int g_movie_volume = -500;
enum movie_view g_movie_view = MOVIE_VIEW_FIT;

int movie_view_from_name(const char *name)
{
    static const char *names[4] = { "original", "lines", "fit", "fill" };
    int i;

    for (i = 0; i < 4; i++) {
        if (strcmp(name, names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

enum { CAPTIONS_MAX = 64 };
#define CAPTION_TOP 400     /* the caption rows, 400 .. 480 */
#define CAPTION_LINE 20     /* a caption line's height */
#define CAPTION_PAD 6       /* the dimmed box round a caption over the picture */
#define CAPTION_DIM 50      /* its brightness, in percent */

/* The HD movie's picture is shown (docs/hd-engine.md, "Movies"). */
static int s_hd_shown;

/* Each colour's nearest colour at CAPTION_DIM %, for the palette now. */
static u8 s_dim[256];
static int s_dim_ready;

static void make_dim_table(void)
{
    const u8 *pal = g_screen.palette;
    int c, k;

    for (c = 0; c < 256; c++) {
        int r = pal[3 * c] * CAPTION_DIM / 100, g = pal[3 * c + 1] * CAPTION_DIM / 100;
        int b = pal[3 * c + 2] * CAPTION_DIM / 100, best = 0, best_d = 1 << 30;

        for (k = 0; k < 256; k++) {
            int dr = pal[3 * k] - r, dg = pal[3 * k + 1] - g, db = pal[3 * k + 2] - b;
            int d = dr * dr + dg * dg + db * db;

            if (d < best_d) {
                best_d = d;
                best = k;
            }
        }
        s_dim[c] = (u8)best;
    }
    s_dim_ready = 1;
}

/* Darkens a rectangle of the screen: a see-through box. */
static void dim_rect(int x, int y, int w, int h)
{
    int i, j;

    if (!s_dim_ready) {
        make_dim_table();
    }
    x = SAN_MAX(x, 0);
    y = SAN_MAX(y, 0);
    w = SAN_MIN(w, g_screen.width - x);
    h = SAN_MIN(h, g_screen.height - y);
    if (s_hd_shown) {
        hd_dim_picture(x, y, w, h, CAPTION_DIM);
    }
    for (j = 0; j < h; j++) {
        u8 *row = g_screen.pixels + (size_t)(y + j) * (size_t)g_screen.pitch + x;

        for (i = 0; i < w; i++) {
            row[i] = s_dim[row[i]];
        }
    }
}
#define CAPTION_FONT 0x80010039u

struct caption {
    int first, last, index;
};

/* sntrm.exe 0x445810: the first caption text of each movie, 0 for none.
 * 47 entries; the table that follows is not a part of it. */
static const u32 s_caption_texts[47] = {
    0, 0x80000509u, 0x800004FFu, 0x80000462u, 0x80000506u, 0x8000046Cu, 0x8000046Du,
    0x8000046Eu, 0x8000046Fu, 0x80000470u, 0, 0, 0x80000474u, 0x80000475u, 0, 0, 0x80000476u, 0,
    0, 0x80000483u, 0x80000485u, 0x80000487u, 0x8000048Au, 0x8000048Cu, 0, 0x80000493u,
    0x80000499u, 0x800004A0u, 0x800004A6u, 0x800004B1u, 0, 0, 0, 0x800004B7u, 0x800004BDu,
    0x800004C1u, 0x800004C6u, 0x800004CBu, 0, 0x800004CCu, 0x800004D5u, 0x800004DCu,
    0x800004DFu, 0x800004E2u, 0x800004E8u, 0x80000460u, 0x80000467u
};

/* Not in the original: the same for the Enhanced release, whose res.000
 * (en, de, fr) numbers the captions differently: from 0x4B5 it holds
 * two entries more (a caption of MOV029 cut in three, which its vids.cap
 * counts), and from 0x4D2 one more (an empty entry, which MOV039's
 * captions skip). Each movie's captions were matched to GOG's text. */
static const u32 s_caption_texts_enhanced[47] = {
    0, 0x8000050Cu, 0x80000502u, 0x80000462u, 0x80000509u, 0x8000046Cu, 0x8000046Du,
    0x8000046Eu, 0x8000046Fu, 0x80000470u, 0, 0, 0x80000474u, 0x80000475u, 0, 0, 0x80000476u, 0,
    0, 0x80000483u, 0x80000485u, 0x80000487u, 0x8000048Au, 0x8000048Cu, 0, 0x80000493u,
    0x80000499u, 0x800004A0u, 0x800004A6u, 0x800004B1u, 0, 0, 0, 0x800004B9u, 0x800004BFu,
    0x800004C3u, 0x800004C8u, 0x800004CDu, 0, 0x800004CEu, 0x800004D8u, 0x800004DFu,
    0x800004E2u, 0x800004E5u, 0x800004EBu, 0x80000460u, 0x80000467u
};

/* A movie's first caption text, 0 for none. */
static u32 caption_text(int number)
{
    if (number < 0 || number >= (int)SAN_ARRAY_SIZE(s_caption_texts)) {
        return 0;
    }
    return release_get()->kind == RELEASE_ENHANCED ? s_caption_texts_enhanced[number] : s_caption_texts[number];
}

/* The CAPTION line of [MOV<number>] in vids.cap (GetPrivateProfileString:
 * names without regard to case). */
static int read_captions(int number, struct caption *out)
{
    char path[1024], line[1024], section[16];
    int in_section = 0, n = 0;
    FILE *f;

    if (!release_find(RELEASE_FILES_CAPTIONS, "vids.cap", path, sizeof(path)) || (f = fopen(path, "r")) == NULL) {
        return 0;
    }
    snprintf(section, sizeof(section), "[mov%03d]", number);
    while (fgets(line, sizeof(line), f) != NULL) {
        char *p = line, *eq;
        size_t i;

        while (isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '[') {
            for (i = 0; p[i] != '\0'; i++) {
                p[i] = (char)tolower((unsigned char)p[i]);
            }
            in_section = strncmp(p, section, strlen(section)) == 0;
            continue;
        }
        eq = strchr(p, '=');
        if (!in_section || eq == NULL || strncmp(p, "CAPTION", 7) != 0) {
            continue;
        }
        p = eq + 1;
        while (n < CAPTIONS_MAX) {
            char *end;
            long a = strtol(p, &end, 10), b, c;

            if (end == p) {
                break;
            }
            p = end;
            b = strtol(p, &end, 10);
            if (end == p) {
                break;
            }
            p = end;
            c = strtol(p, &end, 10);
            if (end == p) {
                break;
            }
            p = end;
            out[n].first = (int)a;
            out[n].last = (int)b;
            out[n].index = (int)c;
            n++;
        }
        break;
    }
    fclose(f);
    return n;
}

/* ------------------------------------------------------------------ */
/* Decoders                                                            */

/* How a picture's lines are shown (it is shown twice as tall unless
 * plain). */
enum picture_lines {
    PICTURE_PLAIN,
    PICTURE_INTERLACED,     /* each line, then a black one (the original view) */
    PICTURE_DOUBLED         /* each line twice */
};

/* Not in the original: a movie's decoder, the same calls for each
 * format. Smacker gives 8 bit pictures with a palette, WebM (VP8) true
 * colour ones; both give the sound that goes with the frame. */
struct decoder_ops {
    void (*close)(void *h);
    int (*next)(void *h);                       /* the next frame; 0 at the end */
    int (*frame)(const void *h);                /* its number, in the original's frames */
    u32 (*frame_us)(const void *h);             /* microseconds a frame */
    void (*size)(const void *h, int *width, int *height);
    enum picture_lines (*lines)(const void *h);
    const u8 *(*pixels)(const void *h);         /* 8 bit; NULL in true colour */
    const u8 *(*palette)(const void *h, int *changed);
    const u32 *(*rgb)(void *h);                 /* 0x00RRGGBB; NULL for 8 bit */
    void (*audio_format)(const void *h, int *rate, int *channels, int *bits);
    int (*audio)(const void *h, const s16 **samples);
};

/* Smacker (smacker.h): the original's movies. */
static void smacker_close(void *h)
{
    smk_close(h);
}

static int smacker_next(void *h)
{
    return smk_next(h);
}

static int smacker_frame(const void *h)
{
    return smk_frame(h);
}

static u32 smacker_frame_us(const void *h)
{
    return smk_frame_us(h);
}

static void smacker_size(const void *h, int *width, int *height)
{
    *width = smk_width(h);
    *height = smk_height(h);
}

static enum picture_lines smacker_lines(const void *h)
{
    return smk_interlaced(h) ? PICTURE_INTERLACED : smk_doubled(h) ? PICTURE_DOUBLED : PICTURE_PLAIN;
}

static const u8 *smacker_pixels(const void *h)
{
    return smk_pixels(h);
}

static const u8 *smacker_palette(const void *h, int *changed)
{
    *changed = smk_palette_changed(h);
    return smk_palette(h);
}

static const u32 *smacker_rgb(void *h)
{
    (void)h;
    return NULL;
}

static void smacker_audio_format(const void *h, int *rate, int *channels, int *bits)
{
    smk_audio_format(h, rate, channels, bits);
}

static int smacker_audio(const void *h, const s16 **samples)
{
    return smk_audio(h, samples);
}

static const struct decoder_ops s_smacker = {
    smacker_close, smacker_next, smacker_frame, smacker_frame_us, smacker_size, smacker_lines,
    smacker_pixels, smacker_palette, smacker_rgb, smacker_audio_format, smacker_audio
};

/* WebM with VP8 (webm.h, vp8.h): the Enhanced release's movies, 640 x 320
 * at 15 frames a second like the SMKs. A frame's number is its time in
 * the original's frames, which the captions count. The files have no
 * sound; it is a clip of the release's own (clip.h), handed over by the
 * frames' time and WEBM_SOUND_LEAD_MS early, so that a late frame does
 * not leave a gap in it. */
#define WEBM_FRAME_NS 66666667u     /* 15 a second, without DefaultDuration */
#define WEBM_SOUND_LEAD_MS 500

struct webm_movie {
    struct webm *webm;
    struct vp8 *vp8;
    u64 frame_ns;
    int frame;                  /* the frame shown */
    u32 *rgb;                   /* it in true colour, made when asked */
    int rgb_width, rgb_height, rgb_frame;
    struct clip *sound;         /* NULL: silent */
    s16 *samples;               /* the sound since the frame before */
    int samples_count, samples_max;     /* over all channels */
    u32 sound_frames;           /* handed over so far */
};

static void webm_movie_close(void *h)
{
    struct webm_movie *m = h;

    webm_close(m->webm);
    vp8_close(m->vp8);
    clip_close(m->sound);
    free(m->samples);
    free(m->rgb);
    free(m);
}

/* The sound up to the end of the frame, and the lead. */
static void webm_movie_sound(struct webm_movie *m)
{
    u64 end_ns = (u64)(m->frame + 1) * m->frame_ns + (u64)WEBM_SOUND_LEAD_MS * 1000000u;
    int channels, frames;
    u32 due;

    m->samples_count = 0;
    if (m->sound == NULL) {
        return;
    }
    due = (u32)(end_ns / 1000u * (u32)clip_rate(m->sound) / 1000000u);
    channels = clip_channels(m->sound);
    if (due <= m->sound_frames || due - m->sound_frames > (u32)clip_rate(m->sound) * 60u) {
        return;
    }
    frames = (int)(due - m->sound_frames);
    if (frames * channels > m->samples_max) {
        s16 *samples = realloc(m->samples, (size_t)(frames * channels) * sizeof(*samples));

        if (samples == NULL) {
            return;
        }
        m->samples = samples;
        m->samples_max = frames * channels;
    }
    frames = clip_read(m->sound, m->samples, frames);
    m->sound_frames += (u32)frames;
    m->samples_count = frames * channels;
}

static int webm_movie_next(void *h)
{
    struct webm_movie *m = h;
    const u8 *data;
    size_t size;
    int64_t time;
    int key;

    /* Altref frames are decoded and not shown; a damaged frame is
     * passed over (the decoder waits for the next key frame). */
    while (webm_next(m->webm, &data, &size, &time, &key)) {
        if (size > 0 && vp8_decode(m->vp8, data, size) && vp8_shown(m->vp8)) {
            m->frame = time > 0 ? (int)(((u64)time + m->frame_ns / 2) / m->frame_ns) : 0;
            webm_movie_sound(m);
            return 1;
        }
    }
    return 0;
}

static int webm_movie_frame(const void *h)
{
    return ((const struct webm_movie *)h)->frame;
}

static u32 webm_movie_frame_us(const void *h)
{
    return (u32)(((const struct webm_movie *)h)->frame_ns / 1000u);
}

static void webm_movie_size(const void *h, int *width, int *height)
{
    const struct webm_movie *m = h;
    struct vp8_picture pic;

    if (vp8_picture(m->vp8, &pic)) {
        *width = pic.width;
        *height = pic.height;
    } else {
        *width = webm_info(m->webm)->width;
        *height = webm_info(m->webm)->height;
    }
}

static enum picture_lines webm_movie_lines(const void *h)
{
    (void)h;
    return PICTURE_PLAIN;
}

static const u8 *webm_movie_pixels(const void *h)
{
    (void)h;
    return NULL;
}

static const u8 *webm_movie_palette(const void *h, int *changed)
{
    (void)h;
    *changed = 0;
    return NULL;
}

static const u32 *webm_movie_rgb(void *h)
{
    struct webm_movie *m = h;
    struct vp8_picture pic;

    if (!vp8_picture(m->vp8, &pic)) {
        return NULL;
    }
    if (pic.width != m->rgb_width || pic.height != m->rgb_height) {
        u32 *rgb = realloc(m->rgb, (size_t)pic.width * (size_t)pic.height * sizeof(u32));

        if (rgb == NULL) {
            return NULL;
        }
        m->rgb = rgb;
        m->rgb_width = pic.width;
        m->rgb_height = pic.height;
        m->rgb_frame = -1;
    }
    if (m->rgb_frame != m->frame) {
        vp8_to_rgb(&pic, m->rgb, pic.width);
        m->rgb_frame = m->frame;
    }
    return m->rgb;
}

static void webm_movie_audio_format(const void *h, int *rate, int *channels, int *bits)
{
    const struct webm_movie *m = h;

    *rate = m->sound != NULL ? clip_rate(m->sound) : 0;
    *channels = m->sound != NULL ? clip_channels(m->sound) : 1;
    *bits = 16;
}

static int webm_movie_audio(const void *h, const s16 **samples)
{
    const struct webm_movie *m = h;

    *samples = m->samples;
    return m->samples_count;
}

static const struct decoder_ops s_webm = {
    webm_movie_close, webm_movie_next, webm_movie_frame, webm_movie_frame_us, webm_movie_size,
    webm_movie_lines, webm_movie_pixels, webm_movie_palette, webm_movie_rgb, webm_movie_audio_format,
    webm_movie_audio
};

static void *webm_movie_open(const char *path, int number)
{
    struct webm_movie *m = calloc(1, sizeof(*m));
    static int told_codec;

    if (m == NULL || (m->webm = webm_open(path)) == NULL || (m->vp8 = vp8_open()) == NULL) {
        if (m != NULL) {
            webm_close(m->webm);
            free(m);
        }
        return NULL;
    }
    if (strcmp(webm_info(m->webm)->codec, "V_VP8") != 0) {
        if (!told_codec) {
            told_codec = 1;
            fprintf(stderr, "movies: %s is %s, not VP8; such movies are skipped\n", path,
                    webm_info(m->webm)->codec);
        }
        webm_movie_close(m);
        return NULL;
    }
    m->sound = clip_movie_open(number);
    m->frame_ns = webm_info(m->webm)->frame_ns != 0 ? webm_info(m->webm)->frame_ns : WEBM_FRAME_NS;
    m->rgb_frame = -1;
    return m;
}

struct decoder {
    const struct decoder_ops *ops;
    void *h;
};

struct player {
    struct decoder dec;
    int number;
    struct caption captions[CAPTIONS_MAX];
    int caption_count, caption_at;
    int start, end, index;      /* the caption read last */
    int shown;                  /* g_subtitle_index */
    int redraw;                 /* g_subtitle_counter */
    int over;                   /* the caption is over the picture */
    resource_id font;
    struct hd_movie *hd;        /* the HD movie, NULL for none */
    const u32 *hd_pixels;       /* its frame now, NULL for none */
    int hd_width, hd_height;
    u8 *quantized;              /* a true colour picture in 8 bit, with its palette */
    u8 palette[256 * 3];
    int quantized_frame;        /* -1: none, -2: only the static colours set */
};

/* Not in the original: the movie's decoder, by the release's format
 * (release.h); the one place a decoder plugs in. A movie of a format
 * without one (Ogg Theora, so far) is not played, as if it were skipped
 * (no picture, no sound, no captions), told once a format. Returns 0
 * when there is nothing to play. */
static int movie_open(struct player *pl, int number)
{
    static int told[RELEASE_MOVIES_COUNT];
    const struct release *r = release_get();
    char path[RELEASE_PATH];

    if (!release_movie(number, path, sizeof(path))) {
        san_log("movie %d: not in the %s release's files\n", number, r->name);
        return 0;
    }
    switch (r->movies) {
    case RELEASE_MOVIES_SMACKER:
        pl->dec.ops = &s_smacker;
        pl->dec.h = smk_open(path);
        break;
    case RELEASE_MOVIES_WEBM:
        pl->dec.ops = &s_webm;
        pl->dec.h = webm_movie_open(path, number);
        break;
    case RELEASE_MOVIES_THEORA:
    default:
        if (!told[r->movies]) {
            told[r->movies] = 1;
            fprintf(stderr, "movies: the %s release's %s movies are not played yet; they are"
                            " skipped (%s)\n", r->name, release_movies_name(r->movies), path);
        }
        return 0;
    }
    return pl->dec.h != NULL;
}

static void close_player(struct player *pl)
{
    if (pl->dec.h != NULL) {
        pl->dec.ops->close(pl->dec.h);
        pl->dec.h = NULL;
    }
    free(pl->quantized);
    pl->quantized = NULL;
}

static int open_player(struct player *pl, int number)
{
    memset(pl, 0, sizeof(*pl));
    if (!movie_open(pl, number)) {
        return 0;
    }
    pl->number = number;
    if (g_movie_subtitles && caption_text(number) != 0) {
        pl->caption_count = read_captions(number, pl->captions);
    }
    pl->shown = -1;
    pl->end = -1;
    pl->quantized_frame = -1;
    return 1;
}

/* The decoder's calls, for the player's movie. */
static int dec_frame(const struct player *pl)
{
    return pl->dec.ops->frame(pl->dec.h);
}

static enum picture_lines dec_lines(const struct player *pl)
{
    return pl->dec.ops->lines(pl->dec.h);
}

/* Not in the original: the HD movie of the same number, when the HD mode
 * is on and there is one. HD movies were made from the SMKs: only
 * Smacker movies take them. */
static void open_hd(struct player *pl)
{
    if (hd_enabled() && pl->dec.ops == &s_smacker) {
        pl->hd = hd_movie_open(pl->number);
        if (pl->hd != NULL && hd_movie_frame_count(pl->hd) != smk_frame_count(pl->dec.h)) {
            san_log("HD movie %d: %d frames, the SMK %d\n", pl->number,
                    hd_movie_frame_count(pl->hd), smk_frame_count(pl->dec.h));
        }
    }
}

/* SANITARIUM_HD_BENCH: the HD frames' decoding time, and the frames
 * that were not ready when due, printed at the movie's end. */
static struct {
    int on, frames, late;
    double decode_ms, worst_ms;
} s_bench;

/* The HD frame of the frame decoded last. */
static void decode_hd(struct player *pl)
{
    clock_t t0;
    double ms;

    if (pl->hd == NULL || !hd_enabled()) {
        return;
    }
    t0 = clock();
    pl->hd_pixels = hd_movie_frame(pl->hd, dec_frame(pl), &pl->hd_width, &pl->hd_height);
    ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
    s_bench.frames++;
    s_bench.decode_ms += ms;
    s_bench.worst_ms = SAN_MAX(s_bench.worst_ms, ms);
}

static void close_hd(struct player *pl)
{
    if (s_bench.on && s_bench.frames > 0) {
        printf("HD movie %d: %d frames, decoding %.2f ms a frame (at most %.2f), %d late\n",
               pl->number, s_bench.frames, s_bench.decode_ms / s_bench.frames, s_bench.worst_ms,
               s_bench.late);
    }
    memset(&s_bench, 0, sizeof(s_bench));
    if (pl->hd != NULL) {
        hd_movie_close(pl->hd);
        pl->hd = NULL;
    }
    if (s_hd_shown) {
        hd_set_picture(NULL, 0, 0, 0, 0, 0, 0, 0);
    }
    s_hd_shown = 0;
}

/* Where the picture goes on the view, as g_movie_view asks: centred,
 * with even bars. Not the original's placement in the fit view, which
 * kept the caption rows free (a thin bar above, a thick one below): the
 * captions go in the bottom bar, or on a dimmed box over the picture. */
static void place(int sw, int sh, int *x, int *y, int *w, int *h)
{
    if (g_movie_view == MOVIE_VIEW_FIT) {
        /* The larger scale that keeps both sides in, in 1/1000. */
        int by_w = g_screen.width * 1000 / sw, by_h = g_screen.height * 1000 / sh;
        int k = SAN_MIN(by_w, by_h);

        *w = sw * k / 1000;
        *h = sh * k / 1000;
    } else if (g_movie_view == MOVIE_VIEW_FILL) {
        *h = g_screen.height;
        *w = sw * g_screen.height / sh;
    } else {
        *w = sw;
        *h = sh;
    }
    *x = (g_screen.width - *w) / 2;
    *y = (g_screen.height - *h) / 2;
}

static void picture_rect(const struct player *pl, int *x, int *y, int *w, int *h)
{
    int sw, sh;

    pl->dec.ops->size(pl->dec.h, &sw, &sh);
    place(sw, sh * (dec_lines(pl) != PICTURE_PLAIN ? 2 : 1), x, y, w, h);
}

void movie_bars(int bars, int *top, int *bottom)
{
    int x, y, w, h;

    *top = *bottom = bars;
    /* 240: the whole screen black, left as it is. */
    if (g_movie_view != MOVIE_VIEW_FIT || bars <= 0 || bars >= 240) {
        return;
    }
    bars = SAN_MIN(bars, MOVIE_BARS);
    /* The movies' own picture, 640 x 320. */
    place(640, 320, &x, &y, &w, &h);
    *top = bars * y / MOVIE_BARS;
    *bottom = bars * (g_screen.height - y - h) / MOVIE_BARS;
}

/* Not in the original: a true colour picture in 8 bit, for the screen
 * without the HD mode. Like the SMKs, whose palettes keep Windows' 20
 * static colours (0 .. 9, 246 .. 255, which the captions' font draws
 * with) and give the picture the 236 between, each frame gets its own
 * palette of 236 colours, by median cut: the colours, on a 32 x 32 x 32
 * grid, are cut in two along their longest side at the median, the box
 * with the most pixels times its length first, and each box takes its
 * pixels' mean. Without dither: the views repeat pixels. */
#define QUANT_BITS 5
#define QUANT_SIDE (1 << QUANT_BITS)
#define QUANT_CELLS (QUANT_SIDE * QUANT_SIDE * QUANT_SIDE)
#define STATIC_LOW 10           /* Windows' static colours 0 .. 9 */
#define STATIC_HIGH 246         /* and 246 .. 255 */
#define PICTURE_COLOURS (STATIC_HIGH - STATIC_LOW)

/* The 20 static colours, as every SMK palette has them. */
static const u8 s_static_low[STATIC_LOW * 3] = {
    0, 0, 0, 130, 0, 0, 0, 130, 0, 130, 130, 0, 0, 0, 130,
    130, 0, 130, 0, 130, 130, 195, 195, 195, 195, 223, 195, 166, 203, 243
};
static const u8 s_static_high[(256 - STATIC_HIGH) * 3] = {
    255, 251, 243, 162, 162, 166, 130, 130, 130, 255, 0, 0, 0, 255, 0,
    255, 255, 0, 0, 0, 255, 255, 0, 255, 0, 255, 255, 255, 255, 255
};

struct quant_box {
    u8 lo[3], hi[3];            /* inclusive, in grid cells */
    u32 count;
};

static u32 s_quant_count[QUANT_CELLS];
static u32 s_quant_sum[QUANT_CELLS][3];
static u8 s_quant_index[QUANT_CELLS];

static int quant_cell(int r, int g, int b)
{
    return (r << (2 * QUANT_BITS)) | (g << QUANT_BITS) | b;
}

/* Shrinks a box to the cells that have pixels, and counts them. */
static void quant_shrink(struct quant_box *q)
{
    int lo[3] = { QUANT_SIDE, QUANT_SIDE, QUANT_SIDE }, hi[3] = { -1, -1, -1 }, r, g, b;

    q->count = 0;
    for (r = q->lo[0]; r <= q->hi[0]; r++) {
        for (g = q->lo[1]; g <= q->hi[1]; g++) {
            for (b = q->lo[2]; b <= q->hi[2]; b++) {
                u32 n = s_quant_count[quant_cell(r, g, b)];

                if (n != 0) {
                    q->count += n;
                    lo[0] = SAN_MIN(lo[0], r);
                    hi[0] = SAN_MAX(hi[0], r);
                    lo[1] = SAN_MIN(lo[1], g);
                    hi[1] = SAN_MAX(hi[1], g);
                    lo[2] = SAN_MIN(lo[2], b);
                    hi[2] = SAN_MAX(hi[2], b);
                }
            }
        }
    }
    if (q->count != 0) {
        for (r = 0; r < 3; r++) {
            q->lo[r] = (u8)lo[r];
            q->hi[r] = (u8)hi[r];
        }
    }
}

/* Cuts box q at the median of its longest side into q and o. Returns 0
 * when it is one cell. */
static int quant_split(struct quant_box *q, struct quant_box *o)
{
    u32 along[QUANT_SIDE], half = 0;
    int axis = 0, k, c[3], cut;

    for (k = 1; k < 3; k++) {
        if (q->hi[k] - q->lo[k] > q->hi[axis] - q->lo[axis]) {
            axis = k;
        }
    }
    if (q->hi[axis] == q->lo[axis]) {
        return 0;
    }
    memset(along, 0, sizeof(along));
    for (c[0] = q->lo[0]; c[0] <= q->hi[0]; c[0]++) {
        for (c[1] = q->lo[1]; c[1] <= q->hi[1]; c[1]++) {
            for (c[2] = q->lo[2]; c[2] <= q->hi[2]; c[2]++) {
                along[c[axis]] += s_quant_count[quant_cell(c[0], c[1], c[2])];
            }
        }
    }
    for (cut = q->lo[axis]; cut < q->hi[axis] - 1; cut++) {
        half += along[cut];
        if (2 * half >= q->count) {
            break;
        }
    }
    *o = *q;
    q->hi[axis] = (u8)cut;
    o->lo[axis] = (u8)(cut + 1);
    quant_shrink(q);
    quant_shrink(o);
    return 1;
}

static void quantize(const u32 *rgb, int n, u8 *out, u8 *palette)
{
    struct quant_box boxes[PICTURE_COLOURS];
    int count = 1, i, k;

    memset(s_quant_count, 0, sizeof(s_quant_count));
    memset(s_quant_sum, 0, sizeof(s_quant_sum));
    for (i = 0; i < n; i++) {
        u32 c = rgb[i];
        int cell = quant_cell((int)(c >> 19) & 31, (int)(c >> 11) & 31, (int)(c >> 3) & 31);

        s_quant_count[cell]++;
        s_quant_sum[cell][0] += (c >> 16) & 0xFF;
        s_quant_sum[cell][1] += (c >> 8) & 0xFF;
        s_quant_sum[cell][2] += c & 0xFF;
    }
    memset(boxes[0].lo, 0, 3);
    memset(boxes[0].hi, QUANT_SIDE - 1, 3);
    quant_shrink(&boxes[0]);
    while (count < PICTURE_COLOURS) {
        u32 best_score = 0;
        int best = -1;

        for (k = 0; k < count; k++) {
            const struct quant_box *q = &boxes[k];
            int len = SAN_MAX(q->hi[0] - q->lo[0], SAN_MAX(q->hi[1] - q->lo[1], q->hi[2] - q->lo[2]));

            if (len > 0 && q->count * (u32)len > best_score) {
                best_score = q->count * (u32)len;
                best = k;
            }
        }
        if (best < 0 || !quant_split(&boxes[best], &boxes[count])) {
            break;
        }
        count++;
    }
    memcpy(palette, s_static_low, sizeof(s_static_low));
    memset(palette + 3 * STATIC_LOW, 0, 3 * PICTURE_COLOURS);
    memcpy(palette + 3 * STATIC_HIGH, s_static_high, sizeof(s_static_high));
    for (k = 0; k < count; k++) {
        const struct quant_box *q = &boxes[k];
        u32 sum[3] = { 0, 0, 0 };
        int r, g, b, j;

        for (r = q->lo[0]; r <= q->hi[0]; r++) {
            for (g = q->lo[1]; g <= q->hi[1]; g++) {
                for (b = q->lo[2]; b <= q->hi[2]; b++) {
                    int cell = quant_cell(r, g, b);

                    for (j = 0; j < 3; j++) {
                        sum[j] += s_quant_sum[cell][j];
                    }
                    s_quant_index[cell] = (u8)(STATIC_LOW + k);
                }
            }
        }
        for (j = 0; j < 3 && q->count != 0; j++) {
            palette[3 * (STATIC_LOW + k) + j] = (u8)((sum[j] + q->count / 2) / q->count);
        }
    }
    for (i = 0; i < n; i++) {
        u32 c = rgb[i];

        out[i] = s_quant_index[quant_cell((int)(c >> 19) & 31, (int)(c >> 11) & 31, (int)(c >> 3) & 31)];
    }
}

/* The frame's 8 bit picture and whether its palette changed: the
 * decoder's, or its true colour picture made 8 bit. NULL for none. */
static const u8 *picture_8bit(struct player *pl, const u8 **palette, int *changed)
{
    const u32 *rgb = pl->dec.ops->rgb(pl->dec.h);
    int w, h;

    if (rgb == NULL) {
        *palette = pl->dec.ops->palette(pl->dec.h, changed);
        return pl->dec.ops->pixels(pl->dec.h);
    }
    pl->dec.ops->size(pl->dec.h, &w, &h);
    *palette = pl->palette;
    *changed = 0;
    if (pl->quantized_frame != dec_frame(pl)) {
        if (pl->quantized == NULL && (pl->quantized = malloc((size_t)w * (size_t)h)) == NULL) {
            return NULL;
        }
        quantize(rgb, w * h, pl->quantized, pl->palette);
        pl->quantized_frame = dec_frame(pl);
        *changed = 1;
    }
    return pl->quantized;
}

/* sntrm.exe 0x433390 Movie_decodeFrame with 0x433350 Movie_setupPalette:
 * the picture, placed by picture_rect; in the original view interlaced
 * movies keep every other line black. */
static void draw_picture(struct player *pl)
{
    const u8 *palette;
    int changed, sw, sh;
    const u8 *src = picture_8bit(pl, &palette, &changed);
    enum picture_lines kind = dec_lines(pl);
    int lines = kind != PICTURE_PLAIN ? 2 : 1;
    int x0, y0, dw, dh, dy, dx;
    static int cols[4096];

    if (src == NULL) {
        return;
    }
    pl->dec.ops->size(pl->dec.h, &sw, &sh);
    if (changed) {
        screen_set_palette(palette);
        s_dim_ready = 0;
    }
    picture_rect(pl, &x0, &y0, &dw, &dh);
    if (dw <= 0 || dh <= 0 || dw > 4096) {
        return;
    }
    for (dx = 0; dx < dw; dx++) {
        cols[dx] = dx * sw / dw;
    }
    for (dy = 0; dy < dh; dy++) {
        int y = y0 + dy, shown = dy * sh * lines / dh;     /* line of the 2:1 picture */
        u8 *dst;
        const u8 *row;
        int from = SAN_MAX(0, -x0), to = SAN_MIN(dw, g_screen.width - x0);

        if (y < 0 || y >= g_screen.height) {
            continue;
        }
        dst = g_screen.pixels + (size_t)y * (size_t)g_screen.pitch + x0;
        if (g_movie_view == MOVIE_VIEW_ORIGINAL && kind == PICTURE_INTERLACED && (shown & 1)) {
            memset(dst + from, 0, (size_t)(to - from));
            continue;
        }
        row = src + (size_t)(shown / lines) * (size_t)sw;
        if (dw == sw) {
            memcpy(dst + from, row + from, (size_t)(to - from));
        } else {
            for (dx = from; dx < to; dx++) {
                dst[dx] = row[cols[dx]];
            }
        }
    }
}

/* A caption's text, centred in the bar from row `top` to the screen's
 * bottom (the caption font loaded). Too long for the bar, it goes up
 * from the bottom edge on a dimmed box over the picture, and 0 is
 * returned. In the original's caption rows (top 400) it is placed as
 * the original does. */
static int draw_caption_text(const char *t, int top)
{
    int lines = text_draw_wrapped(0, 99, TEXT_ALIGN_NONE, g_screen.origin_x + 10, top, 20, 620, t);
    int y, fits = 1;

    if (top == CAPTION_TOP) {
        y = 10 * (44 - lines);
        if (y <= CAPTION_TOP) {
            y = CAPTION_TOP + 5;
        }
    } else {
        y = top + (g_screen.height - top - CAPTION_LINE * lines) / 2;
        if (y < top) {
            /* One line is as wide as its text; more fill the width. */
            int bw = (lines == 1 ? text_width(t) : 620) + 2 * CAPTION_PAD;
            int bh = CAPTION_LINE * lines + 2 * CAPTION_PAD;

            y = g_screen.height - CAPTION_PAD - CAPTION_LINE * lines;
            dim_rect((g_screen.width - bw) / 2, g_screen.height - bh, bw, bh);
            fits = 0;
        }
    }
    text_draw_wrapped(0, 99, TEXT_ALIGN_CENTER, g_screen.origin_x + 10, y, 20, 620, t);
    return fits;
}

void movie_caption(const char *text)
{
    resource_id font;

    if (!g_movie_subtitles || text == NULL) {
        return;
    }
    font = text_load_font(CAPTION_FONT);
    draw_caption_text(text, CAPTION_TOP);
    text_load_font(font);
}

/* sntrm.exe 0x410800 Movie_eventHandler, EVENT_ASYLUM_SUBTITLE: the
 * caption of this frame, redrawn twice when it changes. */
static void draw_caption(struct player *pl)
{
    int frame = dec_frame(pl), index, top;

    if (pl->caption_count == 0) {
        return;
    }
    if (frame > pl->end && pl->caption_at < pl->caption_count) {
        pl->start = pl->captions[pl->caption_at].first;
        pl->end = pl->captions[pl->caption_at].last;
        pl->index = pl->captions[pl->caption_at].index;
        pl->caption_at++;
    }
    index = frame >= pl->start && frame <= pl->end ? pl->index : -1;
    if (index != pl->shown) {
        pl->shown = index;
        pl->redraw = 2;
    }
    {
        int x, y, w, h;

        picture_rect(pl, &x, &y, &w, &h);
        /* The bar under the picture; the original's rows in its views. */
        top = g_movie_view == MOVIE_VIEW_FIT ? SAN_MAX(y + h, 0) : CAPTION_TOP;
    }
    if (top >= g_screen.height || pl->over) {
        /* No bar (the fill view), or a caption too long for it: over
         * the picture, drawn again on each frame. */
        pl->redraw = 1;
    }
    if (pl->redraw > 0) {
        if (top < g_screen.height) {
            screen_fill_rect(0, top, g_screen.width, g_screen.height - top, 0);
        }
        pl->over = 0;
        if (pl->shown >= 0) {
            pl->over = !draw_caption_text(text_get(caption_text(pl->number) + (u32)pl->shown),
                                          SAN_MIN(top, g_screen.height));
        }
        pl->redraw--;
    }
}

/* A frame: the picture and its caption. With an HD movie, the HD frame
 * is shown over the 8 bit picture's rectangle: its records are dropped
 * before the caption is drawn, so the caption's text keeps its own. A
 * true colour movie (WebM) is shown the same way in the HD mode, its
 * own picture taking the HD frame's place; without the HD mode it is
 * drawn in 8 bit (picture_8bit). */
static void draw_frame(struct player *pl)
{
    const u32 *rgb = pl->dec.ops->rgb(pl->dec.h);
    const u32 *pixels = pl->hd_pixels;
    int x, y, w, h, pw = pl->hd_width, ph = pl->hd_height;
    int lines = g_movie_view == MOVIE_VIEW_ORIGINAL && dec_lines(pl) == PICTURE_INTERLACED;

    if (rgb != NULL) {
        pixels = rgb;
        pl->dec.ops->size(pl->dec.h, &pw, &ph);
        lines = 0;
    }
    s_hd_shown = (pl->hd != NULL || rgb != NULL) && pixels != NULL && hd_enabled();
    if (!s_hd_shown || rgb == NULL) {
        draw_picture(pl);
    } else if (pl->quantized_frame < 0) {
        /* No 8 bit picture yet: the static colours, for the captions. */
        memcpy(pl->palette, s_static_low, sizeof(s_static_low));
        memcpy(pl->palette + 3 * STATIC_HIGH, s_static_high, sizeof(s_static_high));
        screen_set_palette(pl->palette);
        s_dim_ready = 0;
        pl->quantized_frame = -2;
    }
    picture_rect(pl, &x, &y, &w, &h);
    if (s_hd_shown) {
        hd_forget(x, y, w, h);
        hd_dim_picture(0, 0, 0, 0, 0);
    }
    draw_caption(pl);
    if (s_hd_shown) {
        hd_set_picture(pixels, pw, ph, x, y, w, h, lines);
    } else if (pl->hd != NULL || rgb != NULL) {
        hd_set_picture(NULL, 0, 0, 0, 0, 0, 0, 0);
    }
}

/* sntrm.exe 0x432E20 Movie_playMovie, 0x432E10 Movie_stop (a key or a
 * click) */
int movie_play(int number)
{
    struct player pl;
    resource_id font;
    u32 start, frame_us;
    int rate, channels, bits, quit = 0;

    /* Movie_play (0x410990): Savegame_setMovieViewed first. */
    config_set_movie_viewed(number, 1);
    cursor_hide();
    sound_stop_all();
    if (!open_player(&pl, number)) {
        cursor_show();
        return 1;
    }
    /* WM_ASYLUM_INIT: the caption font. */
    font = text_load_font(CAPTION_FONT);
    screen_clear(0);
    pl.dec.ops->audio_format(pl.dec.h, &rate, &channels, &bits);
    /* Utils_convertVolume (0x431B50): Smacker's linear volume. */
    sound_stream_open(rate, channels,
                      (float)(SAN_MIN(SAN_MAX(g_movie_volume, -10000), 0) + 10000) / 10000.0f);
    open_hd(&pl);
    s_bench.on = getenv("SANITARIUM_HD_BENCH") != NULL;
    frame_us = pl.dec.ops->frame_us(pl.dec.h);
    start = platform_ticks();
    while (pl.dec.ops->next(pl.dec.h)) {
        const s16 *samples;
        int n = pl.dec.ops->audio(pl.dec.h, &samples);
        u32 due = start + (u32)((u64)(u32)dec_frame(&pl) * frame_us / 1000u);

        if (n > 0) {
            sound_stream_push(samples, n);
        }
        decode_hd(&pl);
        if ((s32)(platform_ticks() - due) > 0 && dec_frame(&pl) > 0) {
            s_bench.late++;     /* not ready when due */
        }
        clip_update();      /* the music goes on under the movie */
        while ((s32)(platform_ticks() - due) < 0) {
            platform_delay(1);
        }
        draw_frame(&pl);
        screen_present();
        input_update();
        if (input_down(INPUT_QUIT)) {
            quit = 1;
            break;
        }
        if (input_pressed(INPUT_TOGGLE_ASPECT)) {
            /* Not in the original: the view toggle, as in the game. The
             * HD frame comes with the next frame. */
            screen_cycle_view();
            if (pl.hd == NULL) {
                open_hd(&pl);
            }
            pl.redraw = 2;
        }
        if (input_pressed(INPUT_SKIP) || input_pressed(INPUT_CANCEL) || input_pressed(INPUT_CONFIRM)
            || input_pressed(INPUT_POINTER_PRIMARY) || input_pressed(INPUT_MENU)) {
            break;
        }
    }
    sound_stream_close();
    close_hd(&pl);
    close_player(&pl);
    /* WM_ASYLUM_DEINIT */
    screen_clear(0);
    text_load_font(font);
    cursor_show();
    return !quit;
}

/* The last shot's movie, with its HD picture: open until the next shot,
 * as the shot is written after movie_shot returns. */
static struct player s_shot;

int movie_shot(int number, int ms)
{
    struct player pl;
    resource_id font;
    int last;

    close_hd(&s_shot);
    close_player(&s_shot);
    if (!open_player(&pl, number)) {
        return 0;
    }
    font = text_load_font(CAPTION_FONT);
    screen_clear(0);
    last = (int)((u64)(u32)ms * 1000u / pl.dec.ops->frame_us(pl.dec.h));
    while (dec_frame(&pl) < last && pl.dec.ops->next(pl.dec.h)) {
        draw_frame(&pl);
    }
    /* Only the frame shot is decoded in HD, and drawn again with it. */
    open_hd(&pl);
    if (pl.hd != NULL) {
        decode_hd(&pl);
        draw_frame(&pl);
    }
    if (s_hd_shown) {
        s_shot = pl;
    } else {
        close_hd(&pl);
        close_player(&pl);
    }
    text_load_font(font);
    return 1;
}

int movie_export_frames(int number, const char *folder)
{
    struct player pl;
    char path[1024];
    FILE *list, *f;
    int w, h, n = 0;
    enum picture_lines kind;

    if (!open_player(&pl, number)) {
        return 0;
    }
    pl.dec.ops->size(pl.dec.h, &w, &h);
    kind = dec_lines(&pl);
    snprintf(path, sizeof(path), "%s/frames.txt", folder);
    list = fopen(path, "w");
    if (list == NULL) {
        fprintf(stderr, "cannot write %s (does the folder exist?)\n", path);
        close_player(&pl);
        return 0;
    }
    fprintf(list, "# frame palette_changed  movie %d, %d x %d, %u us a frame, %s"
                  " (sanitarium --movie-frames)\n", number, w, h, (unsigned)pl.dec.ops->frame_us(pl.dec.h),
            kind == PICTURE_INTERLACED ? "interlaced" : kind == PICTURE_DOUBLED ? "doubled" : "plain");
    while (pl.dec.ops->next(pl.dec.h)) {
        int frame = dec_frame(&pl), changed = 0, i;
        const u32 *rgb = pl.dec.ops->rgb(pl.dec.h);

        pl.dec.ops->size(pl.dec.h, &w, &h);
        if (rgb != NULL) {
            /* True colour: <frame>.ppm. */
            snprintf(path, sizeof(path), "%s/%05d.ppm", folder, frame);
            if ((f = fopen(path, "wb")) == NULL) {
                break;
            }
            fprintf(f, "P6\n%d %d\n255\n", w, h);
            for (i = 0; i < w * h; i++) {
                u8 px[3];

                px[0] = (u8)(rgb[i] >> 16);
                px[1] = (u8)(rgb[i] >> 8);
                px[2] = (u8)rgb[i];
                fwrite(px, 1, 3, f);
            }
            fclose(f);
        } else {
            const u8 *palette = pl.dec.ops->palette(pl.dec.h, &changed);

            snprintf(path, sizeof(path), "%s/%05d.pgm", folder, frame);
            if ((f = fopen(path, "wb")) == NULL) {
                break;
            }
            fprintf(f, "P5\n%d %d\n255\n", w, h);
            fwrite(pl.dec.ops->pixels(pl.dec.h), 1, (size_t)w * (size_t)h, f);
            fclose(f);
            snprintf(path, sizeof(path), "%s/%05d.pal", folder, frame);
            if ((f = fopen(path, "wb")) == NULL) {
                break;
            }
            fwrite(palette, 1, 256 * 3, f);
            fclose(f);
        }
        fprintf(list, "%d %d\n", frame, changed);
        n++;
    }
    fclose(list);
    close_player(&pl);
    printf("movie %d: %d frames of %d x %d in %s\n", number, n, w, h, folder);
    return n > 0;
}
