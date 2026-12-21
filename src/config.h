/*
 * config.h - the settings (Config_*, sntrm.exe 0x41A970 Config_load,
 * 0x418AB0 Config_save).
 *
 * The original keeps them in the registry, under Software\DreamForge
 * Intertainment\Sanitarium. Here they are a text file, config.ini, in
 * the save folder (platform_save_dir):
 *
 *   [Sanitarium]          the original's values, by the same names
 *   [Cinematics Viewed]   CINE000 .. CINE048 = TRUE or FALSE
 *   [Port]                ours: the view's shape, the movies' view, the
 *                         HD mode
 *
 * Volumes are DirectSound's, in hundredths of a decibel (-10000 .. 0).
 * A value the file lacks keeps Config_load's default.
 */

#ifndef SAN_CONFIG_H
#define SAN_CONFIG_H

#include "sanitarium.h"
#include "screen.h"

#define CONFIG_MOVIES 49    /* g_viewedMovies */

/* Values read and written that nothing here uses yet: "Gamma Level"
 * (cfgGammaLevel, 0), "Performance" (cfgPerformance, 4), "Music Status"
 * (g_soundCacheOk, on) and "Stereo Reverse" (cfgReverseStereo, off). */
struct config {
    int gamma;
    int performance;
    int music_on;
    int reverse_stereo;
    /* [Port] */
    enum screen_aspect aspect;  /* the output's shape: 16:10 or 16:9 */
    int letterbox;              /* start in the 4:3 view */
    int hd;                     /* the HD mode (hd.h): 1, 0, or -1 for on
                                 * when there is an HD pack */
    char language[8];           /* the text's folder (release.h): "" for
                                 * English, "de", "fr" (Enhanced) */
};

extern struct config g_config;

/* sntrm.exe 0x41A970 Config_load, and 0x41A880 Savegame_loadMovies-
 * Viewed: the defaults, then config.ini if there is one. */
void config_load(void);

/* sntrm.exe 0x418AB0 Config_save: config.ini. Returns 0 when it cannot
 * be written. */
int config_save(void);

/* sntrm.exe 0x415300 Savegame_setMovieViewed: marks movie n (and saves
 * the settings when it changes), and g_viewedMovies[n]. */
void config_set_movie_viewed(int n, int viewed);
int config_movie_viewed(int n);

/* The settings are not read or written (the --shot runs). */
extern int g_config_off;

#endif /* SAN_CONFIG_H */
