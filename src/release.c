/*
 * release.c - the release of the game and its layout (see release.h).
 * Not in the original.
 *
 * The root is looked through for the game's files (RES.001 and SCN.005)
 * in each release's folder; then the movies' folder and format, the
 * executable beside the folders and the names' case tell the release.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "platform.h"
#include "release.h"

#define CANDIDATES_MAX 8
#define PARENTS_MAX 5       /* the executable, up to Enhanced's data/en/../../../.. */
#define LANGUAGE_DEFAULT "en"

/* The files that tell a folder holds the game. */
#define PROBE_PACK "RES.001"
#define PROBE_SCENE "SCN.005"
#define TEXT_PACK "RES.000"
#define SPEECH_PACK "RES.104"
#define UNITY_PROBE "sharedassets1.assets"
#define UNITY_PLAYER "UnityPlayer.dll"
#define UNITY_DATA "Sanitarium_Data"
#define MOVIE_PROBE 1       /* MOV001, in every release */

static struct release s_release;
static int s_found;
static char s_language[8] = LANGUAGE_DEFAULT;

/* The folders under the root that may hold the game's files, in order.
 * "<lang>": the language's folder, else English. */
static const char *const s_layouts[] = {
    "",                                         /* a flattened copy */
    "Data",                                     /* CD / GOG */
    "Data/EN",                                  /* Legacy */
    "Sanitarium_Data/StreamingAssets/data/en",  /* Enhanced */
    "StreamingAssets/data/en",                  /* Enhanced, from Sanitarium_Data */
    "data/en",                                  /* Enhanced, from StreamingAssets */
    "en"                                        /* Enhanced, from its data/ */
};

/* The movies' folder, from the game's files ("Vids/", GOG and Legacy;
 * "../../vids", Enhanced's StreamingAssets/vids) or from the root. */
static const char *const s_movie_dirs[] = { "Vids", "../../vids" };
static const char *const s_root_movie_dirs[] = { "Vids", "Sanitarium_Data/StreamingAssets/vids",
                                                 "StreamingAssets/vids", "vids" };

static const struct {
    enum release_movies movies;
    const char *name;
    const char *pattern;
} s_movie_formats[RELEASE_MOVIES_COUNT] = {
    { RELEASE_MOVIES_SMACKER, "Smacker", "MOV%03d.SMK" },
    { RELEASE_MOVIES_THEORA, "Ogg Theora", "MOV%03d_SMK.ogv" },
    { RELEASE_MOVIES_WEBM, "WebM", "mov%03d.webm" }
};
/* Legacy splits MOV000 in parts; the first is played first. */
#define MOVIE_PART_PATTERN "MOV%03d_0_SMK.ogv"

static const struct {
    enum release_kind kind;
    const char *executable;
} s_executables[] = {
    { RELEASE_CD, "sntrm.exe" },
    { RELEASE_LEGACY, "Asylum.exe" },
    { RELEASE_ENHANCED, "Sanitarium.exe" }
};

static const char *const s_kind_names[RELEASE_KIND_COUNT] = { "unknown", "CD / GOG", "Legacy",
                                                              "Enhanced" };

/* A file that opens and holds nothing (a broken copy). */
static int file_empty(const char *path)
{
    FILE *f = fopen(path, "rb");
    int empty;

    if (f == NULL) {
        return 0;
    }
    empty = fgetc(f) == EOF && !ferror(f);
    fclose(f);
    return empty;
}

/* `name` in `dir`, there and not empty. */
static int find_file(const char *dir, const char *name, char *out, size_t size)
{
    if (dir[0] == 0 || !platform_find_file(dir, name, out, size)) {
        return 0;
    }
    if (file_empty(out)) {
        san_log("release: %s is empty (0 bytes), left out\n", out);
        return 0;
    }
    return 1;
}

/* The last part of a path. */
static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');

    return slash != NULL ? slash + 1 : path;
}

static int holds_game(const char *dir)
{
    char path[RELEASE_PATH];

    return find_file(dir, PROBE_PACK, path, sizeof(path)) && find_file(dir, PROBE_SCENE, path, sizeof(path));
}

/* The game's files under `root`: writes their folder and returns 1. */
static int find_layout(const char *root, char *data, size_t size)
{
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_layouts); i++) {
        char dir[RELEASE_PATH];

        if (s_layouts[i][0] == 0) {
            snprintf(dir, sizeof(dir), "%s", root);
        } else if (!platform_find_file(root, s_layouts[i], dir, sizeof(dir))) {
            continue;
        }
        if (holds_game(dir)) {
            snprintf(data, size, "%s", dir);
            return 1;
        }
    }
    return 0;
}

static void add_evidence(struct release *r, const char *what)
{
    size_t n = strlen(r->evidence);

    snprintf(r->evidence + n, sizeof(r->evidence) - n, "%s%s", n > 0 ? ", " : "", what);
}

/* The movies' folder and their format, from the movie all releases have. */
static void find_movies(struct release *r, enum release_kind *by_movies)
{
    char dir[RELEASE_PATH], path[RELEASE_PATH], name[32];
    size_t i;
    int f;

    *by_movies = RELEASE_UNKNOWN;
    for (i = 0; i < SAN_ARRAY_SIZE(s_movie_dirs) + SAN_ARRAY_SIZE(s_root_movie_dirs); i++) {
        int from_data = i < SAN_ARRAY_SIZE(s_movie_dirs);
        const char *sub = from_data ? s_movie_dirs[i] : s_root_movie_dirs[i - SAN_ARRAY_SIZE(s_movie_dirs)];

        if (!platform_find_file(from_data ? r->data : r->root, sub, dir, sizeof(dir))) {
            continue;
        }
        for (f = 0; f < RELEASE_MOVIES_COUNT; f++) {
            /* The name only: our Legacy copy has empty movies. */
            snprintf(name, sizeof(name), s_movie_formats[f].pattern, MOVIE_PROBE);
            if (platform_find_file(dir, name, path, sizeof(path))) {
                snprintf(r->dirs[RELEASE_FILES_MOVIES], RELEASE_PATH, "%s", dir);
                r->movies = s_movie_formats[f].movies;
                *by_movies = f == RELEASE_MOVIES_SMACKER ? RELEASE_CD
                             : f == RELEASE_MOVIES_THEORA ? RELEASE_LEGACY : RELEASE_ENHANCED;
                return;
            }
        }
    }
}

/* The executable in the root or a folder above the game's files. */
static enum release_kind find_executable(const struct release *r, const char **name)
{
    char dir[RELEASE_PATH], path[RELEASE_PATH];
    size_t e;
    int up;

    for (up = -1; up < PARENTS_MAX; up++) {
        if (up < 0) {
            snprintf(dir, sizeof(dir), "%s", r->root);
        } else {
            size_t n;
            int k;

            snprintf(dir, sizeof(dir), "%s", r->data);
            for (k = 0; k < up; k++) {
                n = strlen(dir);
                snprintf(dir + n, sizeof(dir) - n, "/..");
            }
        }
        for (e = 0; e < SAN_ARRAY_SIZE(s_executables); e++) {
            if (platform_find_file(dir, s_executables[e].executable, path, sizeof(path))
                /* Our own program on Windows has the name of Enhanced's,
                 * which always has its folder beside it. */
                && (s_executables[e].kind != RELEASE_ENHANCED
                    || platform_find_file(dir, UNITY_DATA, path, sizeof(path)))) {
                *name = s_executables[e].executable;
                return s_executables[e].kind;
            }
        }
    }
    return RELEASE_UNKNOWN;
}

/* Enhanced's Unity files: from the game's files, which are in
 * Sanitarium_Data/StreamingAssets/data/en/, or from the root. */
static void find_unity(struct release *r)
{
    static const char *const from_data[] = { "../../..", "" };
    static const char *const from_root[] = { UNITY_DATA, "..", "" };
    static const char *const players[] = { "../" UNITY_PLAYER, UNITY_PLAYER };
    char dir[RELEASE_PATH], path[RELEASE_PATH];
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(from_data) + SAN_ARRAY_SIZE(from_root) && r->unity[0] == 0; i++) {
        int in_data = i < SAN_ARRAY_SIZE(from_data);
        const char *base = in_data ? r->data : r->root;
        const char *sub = in_data ? from_data[i] : from_root[i - SAN_ARRAY_SIZE(from_data)];

        if (sub[0] == 0) {
            snprintf(dir, sizeof(dir), "%s", base);
        } else if (!platform_find_file(base, sub, dir, sizeof(dir))) {
            continue;
        }
        if (find_file(dir, UNITY_PROBE, path, sizeof(path))) {
            snprintf(r->unity, sizeof(r->unity), "%s", dir);
        }
    }
    for (i = 0; i < SAN_ARRAY_SIZE(players) && r->unity_player[0] == 0; i++) {
        if (find_file(r->unity, players[i], path, sizeof(path))) {
            snprintf(r->unity_player, sizeof(r->unity_player), "%s", path);
        }
    }
}

/* The language's folder beside the English one (Enhanced's de/, fr/). */
static void find_language(struct release *r)
{
    char name[RELEASE_PATH];

    snprintf(r->language, sizeof(r->language), "%s", s_language);
    if (strcasecmp(base_name(r->data), LANGUAGE_DEFAULT) != 0) {
        return;
    }
    if (strcasecmp(s_language, LANGUAGE_DEFAULT) != 0) {
        snprintf(name, sizeof(name), "../%s", s_language);
        if (platform_find_file(r->data, name, r->language_dir, sizeof(r->language_dir))) {
            r->quirks |= RELEASE_QUIRK_LANGUAGE_DIRS;
        } else {
            fprintf(stderr, "release: no %s folder beside %s, English is read\n", s_language, r->data);
            snprintf(r->language, sizeof(r->language), "%s", LANGUAGE_DEFAULT);
        }
    }
}

static void detect(struct release *r)
{
    char path[RELEASE_PATH];
    const char *exe = NULL;
    enum release_kind by_exe, by_movies, by_layout = RELEASE_UNKNOWN;
    int i;

    for (i = 0; i < RELEASE_FILES_MOVIES; i++) {
        snprintf(r->dirs[i], RELEASE_PATH, "%s", r->data);
    }
    if (!platform_find_file(r->data, "Music", r->dirs[RELEASE_FILES_MUSIC], RELEASE_PATH)) {
        r->dirs[RELEASE_FILES_MUSIC][0] = 0;
    }
    find_movies(r, &by_movies);
    by_exe = find_executable(r, &exe);
    if (strstr(r->data, "StreamingAssets") != NULL) {
        by_layout = RELEASE_ENHANCED;
    } else if (strcasecmp(base_name(r->data), LANGUAGE_DEFAULT) == 0) {
        by_layout = RELEASE_LEGACY;
    }

    /* The executable first, then the movies, then the layout; a
     * flattened Enhanced copy by its lower case packs without speech. */
    if (by_exe != RELEASE_UNKNOWN) {
        r->kind = by_exe;
        add_evidence(r, exe);
    } else if (by_movies != RELEASE_UNKNOWN) {
        r->kind = by_movies;
    } else if (by_layout != RELEASE_UNKNOWN) {
        r->kind = by_layout;
    } else if (platform_find_file(r->data, PROBE_PACK, path, sizeof(path))
               && strcmp(base_name(path), "res.001") == 0
               && !platform_find_file(r->data, SPEECH_PACK, path, sizeof(path))) {
        r->kind = RELEASE_ENHANCED;
        add_evidence(r, "res.* in lower case, no speech pack");
    }
    if (r->dirs[RELEASE_FILES_MOVIES][0] != 0) {
        snprintf(path, sizeof(path), "%s movies", s_movie_formats[r->movies].name);
        add_evidence(r, path);
    } else {
        /* No movies' folder: the release's format, for the log. */
        r->movies = r->kind == RELEASE_LEGACY ? RELEASE_MOVIES_THEORA
                    : r->kind == RELEASE_ENHANCED ? RELEASE_MOVIES_WEBM : RELEASE_MOVIES_SMACKER;
        add_evidence(r, "no movies");
    }
    if (by_layout != RELEASE_UNKNOWN) {
        add_evidence(r, by_layout == RELEASE_ENHANCED ? "StreamingAssets/data" : "Data/EN");
    }
    r->name = s_kind_names[r->kind];
    r->movie_pattern = s_movie_formats[r->movies].pattern;

    if (r->kind == RELEASE_LEGACY) {
        r->quirks |= RELEASE_QUIRK_MOVIE_PARTS;
    }
    if (r->kind == RELEASE_ENHANCED) {
        find_unity(r);
    }
    if (r->dirs[RELEASE_FILES_MUSIC][0] == 0) {
        r->quirks |= RELEASE_QUIRK_NO_MUSIC;
    }
    if (!platform_find_file(r->data, SPEECH_PACK, path, sizeof(path))) {
        r->quirks |= RELEASE_QUIRK_NO_SPEECH;
    }
    if ((platform_find_file(r->data, TEXT_PACK, path, sizeof(path)) && file_empty(path))
        || (platform_find_file(r->data, SPEECH_PACK, path, sizeof(path)) && file_empty(path))) {
        r->quirks |= RELEASE_QUIRK_EMPTY_FILES;
    }
    find_language(r);
}

void release_set_language(const char *language)
{
    if (language != NULL && language[0] != 0 && strlen(language) < sizeof(s_language)) {
        snprintf(s_language, sizeof(s_language), "%s", language);
    }
}

/* The root and the game's files in it, as release_get tells. Returns 1
 * when they were found. */
static int find_root(char *root, char *data, size_t size)
{
    char candidates[CANDIDATES_MAX][1024];
    const char *env = getenv("SANITARIUM_DATA_DIR");
    int count, i;

    if (env != NULL && env[0] != 0) {
        snprintf(root, size, "%s", env);
        if (find_layout(root, data, size)) {
            return 1;
        }
        snprintf(data, size, "%s", root);
        return 0;
    }
    count = platform_data_dir_candidates(candidates, CANDIDATES_MAX);
    for (i = 0; i < count; i++) {
        if (find_layout(candidates[i], data, size)) {
            snprintf(root, size, "%s", candidates[i]);
            return 1;
        }
    }
    snprintf(root, size, "data");
    snprintf(data, size, "data");
    return 0;
}

int release_there(void)
{
    char root[RELEASE_PATH], data[RELEASE_PATH], path[RELEASE_PATH];

    return find_root(root, data, RELEASE_PATH) && find_file(data, TEXT_PACK, path, sizeof(path));
}

const struct release *release_get(void)
{
    struct release *r = &s_release;

    if (s_found) {
        return r;
    }
    s_found = 1;
    memset(r, 0, sizeof(*r));
    find_root(r->root, r->data, RELEASE_PATH);
    detect(r);
    san_log("release: %s (%s), files in %s, movies in %s, language %s%s%s\n", r->name, r->evidence,
            r->data, r->dirs[RELEASE_FILES_MOVIES][0] != 0 ? r->dirs[RELEASE_FILES_MOVIES] : "(none)",
            r->language, r->language_dir[0] != 0 ? " in " : "", r->language_dir);
    return r;
}

int release_find(enum release_files family, const char *name, char *out, size_t out_size)
{
    const struct release *r = release_get();

    if ((unsigned)family >= RELEASE_FILES_COUNT) {
        return 0;
    }
    if (r->language_dir[0] != 0 && family != RELEASE_FILES_MUSIC && family != RELEASE_FILES_MOVIES
        && find_file(r->language_dir, name, out, out_size)) {
        return 1;
    }
    return find_file(r->dirs[family], name, out, out_size);
}

int release_movie(int number, char *out, size_t out_size)
{
    const struct release *r = release_get();
    char name[32];

    snprintf(name, sizeof(name), r->movie_pattern, number);
    if (release_find(RELEASE_FILES_MOVIES, name, out, out_size)) {
        return 1;
    }
    if (r->quirks & RELEASE_QUIRK_MOVIE_PARTS) {
        snprintf(name, sizeof(name), MOVIE_PART_PATTERN, number);
        return release_find(RELEASE_FILES_MOVIES, name, out, out_size);
    }
    return 0;
}

const char *release_movies_name(enum release_movies movies)
{
    return (unsigned)movies < RELEASE_MOVIES_COUNT ? s_movie_formats[movies].name : "?";
}

int release_find_addon(const char *name, char *out, size_t out_size)
{
    const struct release *r = release_get();

    return find_file(r->root, name, out, out_size) || find_file(r->data, name, out, out_size);
}

void release_require(void)
{
    static const struct {
        const char *name;
        const char *what;
    } required[] = {
        { PROBE_PACK, "the graphics" },
        { PROBE_SCENE, "the first scene" },
        { TEXT_PACK, "the game's text" }
    };
    const struct release *r = release_get();
    char path[RELEASE_PATH];
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(required); i++) {
        if (find_file(r->data, required[i].name, path, sizeof(path))) {
            continue;
        }
        if (platform_find_file(r->data, required[i].name, path, sizeof(path))) {
            san_fatal("%s (%s) is empty (0 bytes) in this copy of the %s release, in \"%s\". "
                      "The copy is incomplete: copy the file again from the game's install.",
                      required[i].name, required[i].what, r->name, r->data);
        }
        san_fatal("The game data was not found in \"%s\" (no %s, %s). Copy the game's files there, "
                  "or point SANITARIUM_DATA_DIR at the game's install folder.",
                  r->root, required[i].name, required[i].what);
    }
}
