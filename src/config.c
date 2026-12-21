/*
 * config.c - the settings in config.ini (see config.h).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "encounter.h"
#include "input.h"
#include "movie.h"
#include "platform.h"
#include "sound.h"

struct config g_config = { 0, 4, 1, 0, SCREEN_ASPECT_16_10, 0, -1, "" };
int g_config_off;

/* g_viewedMovies (0x5436C0) */
static int s_viewed[CONFIG_MOVIES];

static const char *const s_views[4] = { "original", "lines", "fit", "fill" };

/* The original's values that are numbers. */
static const struct {
    const char *name;
    int *value;
} s_numbers[] = {
    { "Music Volume", &g_sound_music_volume },
    { "Ambient Volume", &g_sound_ambient_volume },
    { "SFX Volume", &g_sound_sfx_volume },
    { "Voice Volume", &g_sound_voice_volume },
    { "Cinematic Volume", &g_movie_volume },
    { "Gamma Level", &g_config.gamma },
    { "Performance", &g_config.performance }
};

/* ... and those that are TRUE or FALSE (the original writes its text
 * resources for "on" and "off"). */
static const struct {
    const char *name;
    int *value;
} s_switches[] = {
    { "Movie Subtitles", &g_movie_subtitles },
    { "Interaction Subtitles", &g_encounter_subtitles },
    { "Music Status", &g_config.music_on },
    { "Stereo Reverse", &g_config.reverse_stereo }
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static void path(char *out, size_t size)
{
    snprintf(out, size, "%s/config.ini", platform_save_dir());
}

static int same(const char *a, const char *b)
{
    for (; *a != 0 && *b != 0; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
    }
    return *a == *b;
}

static char *trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t') {
        s++;
    }
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        *--end = 0;
    }
    return s;
}

static int is_true(const char *v)
{
    return same(v, "TRUE") || same(v, "ON") || same(v, "1") || same(v, "YES");
}

static void set(const char *section, const char *key, const char *value)
{
    int i;

    if (same(section, "Sanitarium")) {
        for (i = 0; i < COUNT(s_numbers); i++) {
            if (same(key, s_numbers[i].name)) {
                *s_numbers[i].value = atoi(value);
                return;
            }
        }
        for (i = 0; i < COUNT(s_switches); i++) {
            if (same(key, s_switches[i].name)) {
                *s_switches[i].value = is_true(value);
                return;
            }
        }
    } else if (same(section, "Cinematics Viewed")) {
        char prefix[5];

        snprintf(prefix, sizeof(prefix), "%s", key);
        if (strlen(key) == 7 && same(prefix, "CINE")) {
            int n = atoi(key + 4);

            if (n >= 0 && n < CONFIG_MOVIES) {
                s_viewed[n] = is_true(value);
            }
        }
        return;
    } else if (same(section, "Port")) {
        if (same(key, "Aspect")) {
            if (strcmp(value, screen_aspect_name(SCREEN_ASPECT_16_9)) == 0) {
                g_config.aspect = SCREEN_ASPECT_16_9;
            } else if (strcmp(value, screen_aspect_name(SCREEN_ASPECT_16_10)) == 0) {
                g_config.aspect = SCREEN_ASPECT_16_10;
            }
        } else if (same(key, "Letterbox")) {
            g_config.letterbox = is_true(value);
        } else if (same(key, "Language")) {
            snprintf(g_config.language, sizeof(g_config.language), "%s", value);
        } else if (same(key, "HD Art")) {
            g_config.hd = same(value, "AUTO") ? -1 : is_true(value);
        } else if (same(key, "Movie View")) {
            for (i = 0; i < 4; i++) {
                if (same(value, s_views[i])) {
                    g_movie_view = (enum movie_view)i;
                }
            }
        }
        return;
    } else if (same(section, "Keys")) {
        for (i = 0; i < input_rebindable_count(); i++) {
            if (same(key, input_rebindable_name(i))) {
                input_set_key(input_rebindable_action(i), input_key_from_name(value));
            }
        }
        return;
    }
}

/* sntrm.exe 0x41A970 Config_load, 0x41A880 Savegame_loadMoviesViewed */
void config_load(void)
{
    char name[1024], line[256], section[64] = "";
    FILE *f;

    if (g_config_off) {
        return;
    }
    path(name, sizeof(name));
    if ((f = fopen(name, "r")) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *s = trim(line), *eq;

        if (*s == 0 || *s == ';' || *s == '#') {
            continue;
        }
        if (*s == '[') {
            char *end = strchr(s, ']');

            if (end != NULL) {
                *end = 0;
                snprintf(section, sizeof(section), "%s", trim(s + 1));
            }
            continue;
        }
        if ((eq = strchr(s, '=')) == NULL) {
            continue;
        }
        *eq = 0;
        set(section, trim(s), trim(eq + 1));
    }
    fclose(f);
}

/* sntrm.exe 0x418AB0 Config_save */
int config_save(void)
{
    char name[1024];
    FILE *f;
    int i;

    if (g_config_off) {
        return 1;
    }
    path(name, sizeof(name));
    if ((f = fopen(name, "w")) == NULL) {
        san_log("cannot write %s\n", name);
        return 0;
    }
    fprintf(f, "; Sanitarium's settings. [Sanitarium] has the original's values (its\n"
               "; registry's), volumes in hundredths of a decibel, -10000 .. 0.\n\n");
    fprintf(f, "[Sanitarium]\n");
    for (i = 0; i < COUNT(s_switches); i++) {
        fprintf(f, "%s=%s\n", s_switches[i].name, *s_switches[i].value ? "TRUE" : "FALSE");
    }
    for (i = 0; i < COUNT(s_numbers); i++) {
        fprintf(f, "%s=%d\n", s_numbers[i].name, *s_numbers[i].value);
    }
    fprintf(f, "\n[Cinematics Viewed]\n");
    for (i = 0; i < CONFIG_MOVIES; i++) {
        fprintf(f, "CINE%03d=%s\n", i, s_viewed[i] ? "TRUE" : "FALSE");
    }
    fprintf(f, "\n[Port]\n");
    fprintf(f, "Aspect=%s\n", screen_aspect_name(g_config.aspect));
    fprintf(f, "Letterbox=%s\n", g_config.letterbox ? "TRUE" : "FALSE");
    fprintf(f, "Movie View=%s\n", s_views[g_movie_view & 3]);
    fprintf(f, "HD Art=%s\n", g_config.hd < 0 ? "AUTO" : g_config.hd ? "TRUE" : "FALSE");
    fprintf(f, "Language=%s\n", g_config.language[0] != 0 ? g_config.language : "en");
    /* Not in the original: the rebound keys (input.c). */
    fprintf(f, "\n[Keys]\n");
    for (i = 0; i < input_rebindable_count(); i++) {
        fprintf(f, "%s=%s\n", input_rebindable_name(i),
                input_key_name(input_key_of(input_rebindable_action(i))));
    }
    if (fclose(f) != 0) {
        san_log("cannot write %s\n", name);
        return 0;
    }
    return 1;
}

/* sntrm.exe 0x415300 Savegame_setMovieViewed */
void config_set_movie_viewed(int n, int viewed)
{
    if (n < 0 || n >= CONFIG_MOVIES || s_viewed[n] == (viewed != 0)) {
        return;
    }
    s_viewed[n] = viewed != 0;
    config_save();
}

int config_movie_viewed(int n)
{
    return n >= 0 && n < CONFIG_MOVIES ? s_viewed[n] : 0;
}
