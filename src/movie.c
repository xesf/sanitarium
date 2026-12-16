/*
 * movie.c - Movie_: the Smacker movies in Vids/ (movie.h).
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

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cursor.h"
#include "input.h"
#include "platform.h"
#include "resource.h"
#include "screen.h"
#include "smacker.h"
#include "sound.h"
#include "text.h"

int g_movie_subtitles = 1;
int g_movie_volume = -500;

enum { CAPTIONS_MAX = 64 };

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

/* The CAPTION line of [MOV<number>] in vids.cap (GetPrivateProfileString:
 * names without regard to case). */
static int read_captions(int number, struct caption *out)
{
    char path[1024], line[1024], section[16];
    int in_section = 0, n = 0;
    FILE *f;

    if (!platform_find_data_file("vids.cap", path, sizeof(path)) || (f = fopen(path, "r")) == NULL) {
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

struct player {
    struct smk *smk;
    int number;
    struct caption captions[CAPTIONS_MAX];
    int caption_count, caption_at;
    int start, end, index;      /* the caption read last */
    int shown;                  /* g_subtitle_index */
    int redraw;                 /* g_subtitle_counter */
    resource_id font;
};

static int open_player(struct player *pl, int number)
{
    char name[32], path[1024];

    memset(pl, 0, sizeof(*pl));
    snprintf(name, sizeof(name), "Vids/MOV%03d.SMK", number);
    if (!platform_find_data_file(name, path, sizeof(path)) || (pl->smk = smk_open(path)) == NULL) {
        san_log("movie %d: no %s\n", number, name);
        return 0;
    }
    pl->number = number;
    if (g_movie_subtitles && number >= 0 && number < 47 && s_caption_texts[number] != 0) {
        pl->caption_count = read_captions(number, pl->captions);
    }
    pl->shown = -1;
    pl->end = -1;
    return 1;
}

/* sntrm.exe 0x433390 Movie_decodeFrame with 0x433350 Movie_setupPalette:
 * the picture, centred; interlaced movies on every other line. */
static void draw_picture(const struct smk *s)
{
    int w = smk_width(s), h = smk_height(s), step = smk_interlaced(s) || smk_doubled(s) ? 2 : 1;
    int x0 = g_screen.origin_x + (SCREEN_BASE_WIDTH - w) / 2, y0 = (g_screen.height - h * step) / 2;
    const u8 *src = smk_pixels(s);
    int y;

    if (smk_palette_changed(s)) {
        screen_set_palette(smk_palette(s));
    }
    for (y = 0; y < h; y++) {
        u8 *dst = g_screen.pixels + (size_t)(y0 + y * step) * (size_t)g_screen.pitch + x0;

        if (y0 + y * step < 0 || y0 + y * step + step > g_screen.height || x0 < 0) {
            continue;
        }
        memcpy(dst, src + (size_t)y * (size_t)w, (size_t)w);
        if (step == 2) {
            if (smk_doubled(s)) {
                memcpy(dst + g_screen.pitch, dst, (size_t)w);
            } else {
                memset(dst + g_screen.pitch, 0, (size_t)w);
            }
        }
    }
}

/* sntrm.exe 0x410800 Movie_eventHandler, EVENT_ASYLUM_SUBTITLE: the
 * caption of this frame, redrawn twice when it changes. */
static void draw_caption(struct player *pl)
{
    int frame = smk_frame(pl->smk), index;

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
    if (pl->redraw > 0) {
        screen_fill_rect(g_screen.origin_x, 400, SCREEN_BASE_WIDTH, 80, 0);
        if (pl->shown >= 0) {
            const char *t = text_get(s_caption_texts[pl->number] + (u32)pl->shown);
            int lines = text_draw_wrapped(0, 99, TEXT_ALIGN_NONE, g_screen.origin_x + 10, 400, 20, 620, t);
            int y = 10 * (44 - lines);

            if (y <= 400) {
                y = 405;
            }
            text_draw_wrapped(0, 99, TEXT_ALIGN_CENTER, g_screen.origin_x + 10, y, 20, 620, t);
        }
        pl->redraw--;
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

    cursor_hide();
    sound_stop_all();
    if (!open_player(&pl, number)) {
        cursor_show();
        return 1;
    }
    /* WM_ASYLUM_INIT: the caption font. */
    font = text_load_font(0x80010039u);
    screen_clear(0);
    smk_audio_format(pl.smk, &rate, &channels, &bits);
    /* Utils_convertVolume (0x431B50): Smacker's linear volume. */
    sound_stream_open(rate, channels,
                      (float)(SAN_MIN(SAN_MAX(g_movie_volume, -10000), 0) + 10000) / 10000.0f);
    frame_us = smk_frame_us(pl.smk);
    start = platform_ticks();
    while (smk_next(pl.smk)) {
        const s16 *samples;
        int n = smk_audio(pl.smk, &samples);
        u32 due = start + (u32)((u64)(u32)smk_frame(pl.smk) * frame_us / 1000u);

        if (n > 0) {
            sound_stream_push(samples, n);
        }
        while ((s32)(platform_ticks() - due) < 0) {
            platform_delay(1);
        }
        draw_picture(pl.smk);
        draw_caption(&pl);
        screen_present();
        input_update();
        if (input_down(INPUT_QUIT)) {
            quit = 1;
            break;
        }
        if (input_pressed(INPUT_SKIP) || input_pressed(INPUT_CANCEL) || input_pressed(INPUT_CONFIRM)
            || input_pressed(INPUT_POINTER_PRIMARY) || input_pressed(INPUT_MENU)) {
            break;
        }
    }
    sound_stream_close();
    smk_close(pl.smk);
    /* WM_ASYLUM_DEINIT */
    screen_clear(0);
    text_load_font(font);
    cursor_show();
    return !quit;
}

int movie_shot(int number, int ms)
{
    struct player pl;
    resource_id font;
    int last;

    if (!open_player(&pl, number)) {
        return 0;
    }
    font = text_load_font(0x80010039u);
    screen_clear(0);
    last = (int)((u64)(u32)ms * 1000u / smk_frame_us(pl.smk));
    while (smk_frame(pl.smk) < last && smk_next(pl.smk)) {
        draw_picture(pl.smk);
        draw_caption(&pl);
    }
    smk_close(pl.smk);
    text_load_font(font);
    return 1;
}
