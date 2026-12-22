/*
 * release.h - which release of the game the data is, and where its files
 * are. Not in the original, which knew one layout (its own folder and
 * the CD's).
 *
 * The releases (docs/releases.md):
 *   CD / GOG   Data/: RES.*, SCN.*, SNTRM.DAT, vids.cap, Music/MUS.*,
 *              Vids/MOVnnn.SMK (Smacker)
 *   Legacy     Data/EN/: the same files, with Vids/MOVnnn_SMK.ogv
 *              (Ogg Theora); next to Asylum.exe
 *   Enhanced   Sanitarium_Data/StreamingAssets/data/en/: res.*, SCN.*,
 *              SNTRM.DAT, vids.cap, no Music/ and no speech packs; de/
 *              and fr/ hold the files a language changes; the movies are
 *              StreamingAssets/vids/movnnn.webm; next to Sanitarium.exe
 *
 * The folder given (SANITARIUM_DATA_DIR, --data=) or found (the
 * platform's candidates) is the root: a flattened copy of the files, or
 * the install folder that holds Data/, Data/EN/ or Sanitarium_Data/.
 * Names are matched without regard to case. Engine modules ask here for
 * every data file and never build a data path themselves.
 */

#ifndef SAN_RELEASE_H
#define SAN_RELEASE_H

#include <stddef.h>

#include "sanitarium.h"

#define RELEASE_PATH 1024

enum release_kind {
    RELEASE_UNKNOWN,        /* the files without a sign of the release: read as CD */
    RELEASE_CD,             /* the Windows CD release and GOG's copy of it */
    RELEASE_LEGACY,         /* the 2017 SDL2 re-release (Asylum.exe) */
    RELEASE_ENHANCED,       /* the Unity re-release (Sanitarium.exe) */
    RELEASE_KIND_COUNT
};

/* The families of files, each in one folder. */
enum release_files {
    RELEASE_FILES_RES,          /* RES.000 .. RES.018, RES.104/204/304 */
    RELEASE_FILES_SCN,          /* SCN.005 .. SCN.017 */
    RELEASE_FILES_ENCOUNTERS,   /* SNTRM.DAT */
    RELEASE_FILES_CAPTIONS,     /* vids.cap */
    RELEASE_FILES_MUSIC,        /* MUS.005 .. MUS.017 */
    RELEASE_FILES_MOVIES,       /* the movies */
    RELEASE_FILES_COUNT
};

enum release_movies {
    RELEASE_MOVIES_SMACKER,     /* MOVnnn.SMK */
    RELEASE_MOVIES_THEORA,      /* MOVnnn_SMK.ogv: Ogg Theora with Vorbis */
    RELEASE_MOVIES_WEBM,        /* movnnn.webm: Matroska with VP8/VP9 */
    RELEASE_MOVIES_COUNT
};

/* Quirks: what a release does that the engine must know. */
#define RELEASE_QUIRK_EMPTY_FILES   0x01u   /* some files are 0 bytes (our Legacy copy):
                                             * read as missing */
#define RELEASE_QUIRK_MOVIE_PARTS   0x02u   /* MOV000 in parts: MOV000_<n>_SMK.ogv (Legacy) */
#define RELEASE_QUIRK_NO_MUSIC      0x04u   /* no Music/MUS.* (Enhanced) */
#define RELEASE_QUIRK_NO_SPEECH     0x08u   /* no speech pack RES.104/204/304 (Enhanced) */
#define RELEASE_QUIRK_LANGUAGE_DIRS 0x10u   /* a language folder holds the files
                                             * that language changes (Enhanced) */

struct release {
    enum release_kind kind;
    const char *name;                   /* "CD / GOG", "Legacy", "Enhanced", "unknown" */
    char evidence[256];                 /* what told it apart, for the log */
    char root[RELEASE_PATH];            /* the folder given or found */
    char data[RELEASE_PATH];            /* the game's files (RES, SCN, ...) */
    char language[8];                   /* "en", "de", "fr": the text folder's name */
    char language_dir[RELEASE_PATH];    /* the language's own files, read first; "" none */
    char dirs[RELEASE_FILES_COUNT][RELEASE_PATH];   /* each family's folder; "" none */
    char unity[RELEASE_PATH];           /* Enhanced: the folder of sharedassets*, which hold
                                         * the sounds (unity.h); "" none */
    char unity_player[RELEASE_PATH];    /* and UnityPlayer.dll (clip.h); "" none */
    enum release_movies movies;         /* the movies' format */
    const char *movie_pattern;          /* a movie's name, printf with its number */
    unsigned quirks;
};

/* The text language's folder name, before the first release_get: "en"
 * (the default), "de", "fr". Only Enhanced (and a Legacy with language
 * folders) has others; a folder that is not there falls back to English. */
void release_set_language(const char *language);

/* The release, found on the first call: SANITARIUM_DATA_DIR, else the
 * first of the platform's candidates that holds the game in one of the
 * layouts. Without one, the root is "data" and nothing is found. */
const struct release *release_get(void);

/* Whether the game is there now, with the files release_require wants.
 * Keeps nothing: a backend may ask again while the player copies the
 * files (iOS). */
int release_there(void);

/* `name` of a family, written as a full path to `out`; returns 1 when
 * it is there and not empty. Files a language changes are read from its
 * folder first. Replaces Utils_filepathSub (sntrm.exe 0x430520). */
int release_find(enum release_files family, const char *name, char *out, size_t out_size);

/* The movie `number`'s file; returns 1 when it is there and not empty. */
int release_movie(int number, char *out, size_t out_size);

/* "Smacker", "Ogg Theora", "WebM". */
const char *release_movies_name(enum release_movies movies);

/* Not in the original: an add-on of ours (HD.pak, Extension.pak,
 * HDMovies/MOVnnn.hdm; `name` may hold one folder): in the root, else
 * next to the game's files. With a flattened copy both are data/. */
int release_find_addon(const char *name, char *out, size_t out_size);

/* Fatal, with a message that names the file, when one the game cannot
 * run without is missing or empty (RES.000, the text; RES.001; SCN.005). */
void release_require(void);

#endif /* SAN_RELEASE_H */
