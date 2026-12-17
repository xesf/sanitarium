/*
 * savegame.c - the save files (see savegame.h).
 *
 * The Game Stats block is the 1512 bytes of the exe's data from
 * 0x5431A0. Its fields that this engine keeps are written at their
 * offsets (GS_* below, from the addresses the exe uses); the bytes in
 * between are kept as the last load left them, so a file of the
 * original saved again keeps them.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "savegame.h"
#include "config.h"
#include "cursor.h"
#include "encounter.h"
#include "game.h"
#include "platform.h"
#include "puzzles/puzzle.h"
#include "scene.h"
#include "script.h"
#include "sound.h"
#include "world.h"

#define VERSION "v1.01 FINAL"
#define BUILD 851

/* Offsets in the Game Stats block, from 0x5431A0. */
enum {
    GS_FLAGS = 0x000,           /* gameFlags, GAME_FLAG_SAVED bytes */
    GS_AMBIENT_DONE = 0x208,    /* 0x5433A8: a once ambient has played */
    GS_AMBIENT_NEXT = 0x244,    /* 0x5433E4: when a timed one plays */
    GS_QUEUE = 0x288,           /* g_scriptQueue: 10 entries of 20 bytes, */
    GS_QUEUE_FIRST = 0x350,     /* script, line, actor, next, prev; */
    GS_QUEUE_LAST = 0x354,      /* then first and last */
    GS_OBJECT_X = 0x358,        /* g_object_x */
    GS_OBJECT_Y = 0x35C,        /* g_object_y */
    GS_SKIP = 0x360,            /* g_skipProcessing */
    GS_ENCOUNTER = 0x364,       /* g_encounter_isRunning */
    GS_PLAYER = 0x368,          /* g_playerIndex */
    GS_PAN_X = 0x36C,           /* g_scene_xLeft, a float */
    GS_PAN_Y = 0x370,           /* g_scene_yTop, a float */
    GS_PAN_INDEX = 0x374,       /* g_scene_offsetIndex, a float */
    GS_PAN_ADD = 0x378,         /* g_scene_offsetAdd, a float */
    GS_SKIP_DRAW = 0x3E0,       /* g_skipDrawSceneFlag */
    GS_MATTE_MOVIE = 0x3E4,     /* g_matteVar1 */
    GS_NO_WANDER = 0x3E8,       /* g_actorUpdateEnabledCheck */
    GS_MATTE_INIT = 0x3EC,      /* g_matteInitialized */
    GS_MATTE_SOUND = 0x3F0,     /* g_mattePlaySound */
    GS_FRAMES = 0x3F4,          /* g_screenUpdateCount */
    GS_SCENE_FLAG1 = 0x518,     /* g_sceneFlag1 */
    GS_NEXT_FRAME = 0x51C,      /* g_nextScreenUpdate */
    GS_MOVIES = 0x520           /* g_viewedMovies[49] */
};
SAN_STATIC_ASSERT(GS_AMBIENT_DONE == GS_FLAGS + GAME_FLAG_SAVED, flags_before_ambient);
SAN_STATIC_ASSERT(GS_AMBIENT_NEXT == GS_AMBIENT_DONE + 4 * AMBIENT_MAX, ambient_done_size);
SAN_STATIC_ASSERT(GS_QUEUE_FIRST == GS_QUEUE + 20 * SCRIPT_QUEUE_SIZE, queue_size);
SAN_STATIC_ASSERT(GS_MOVIES + 4 * CONFIG_MOVIES == 0x5E4, movies_end);

int g_savegame_load_request = -1;

/* The Game Stats as the last load left them. */
static u8 s_stats[SAVEGAME_STATS_SIZE];

static void wr_float(u8 *p, float f)
{
    u32 v;

    memcpy(&v, &f, 4);
    wr_u32(p, v);
}

static float rd_float(const u8 *p)
{
    u32 v = rd_u32(p);
    float f;

    memcpy(&f, &v, 4);
    return f;
}

static void stats_save(u8 *b)
{
    int i;

    memcpy(b, s_stats, SAVEGAME_STATS_SIZE);
    game_flags_save(b + GS_FLAGS);
    for (i = 0; i < AMBIENT_MAX; i++) {
        wr_s32(b + GS_AMBIENT_DONE + 4 * i, g_world.ambient_done[i]);
        wr_u32(b + GS_AMBIENT_NEXT + 4 * i, g_world.ambient_next[i]);
    }
    for (i = 0; i < SCRIPT_QUEUE_SIZE; i++) {
        const struct script_entry *e = &g_scripts.entries[i];
        u8 *p = b + GS_QUEUE + 20 * i;

        wr_s32(p, e->script);
        wr_s32(p + 4, e->line);
        wr_s32(p + 8, e->actor);
        wr_s32(p + 12, e->next);
        wr_s32(p + 16, e->prev);
    }
    wr_s32(b + GS_QUEUE_FIRST, g_scripts.first);
    wr_s32(b + GS_QUEUE_LAST, g_scripts.last);
    wr_s32(b + GS_OBJECT_X, g_world.object_x);
    wr_s32(b + GS_OBJECT_Y, g_world.object_y);
    wr_s32(b + GS_SKIP, g_scripts.skip);
    wr_s32(b + GS_ENCOUNTER, g_world.encounter);
    wr_s32(b + GS_PLAYER, g_world.player);
    wr_float(b + GS_PAN_X, g_world.pan_x);
    wr_float(b + GS_PAN_Y, g_world.pan_y);
    wr_float(b + GS_PAN_INDEX, g_world.pan_index);
    wr_float(b + GS_PAN_ADD, g_world.pan_add);
    wr_s32(b + GS_SKIP_DRAW, g_world.skip_draw);
    wr_s32(b + GS_MATTE_MOVIE, g_world.matte_movie);
    wr_s32(b + GS_NO_WANDER, g_world.no_wander);
    wr_s32(b + GS_MATTE_INIT, g_world.matte_init);
    wr_s32(b + GS_MATTE_SOUND, g_world.matte_sound);
    wr_u32(b + GS_FRAMES, g_world.frames);
    wr_s32(b + GS_SCENE_FLAG1, g_world.scene_flag1);
    wr_u32(b + GS_NEXT_FRAME, world_next_frame());
    for (i = 0; i < CONFIG_MOVIES; i++) {
        wr_s32(b + GS_MOVIES + 4 * i, config_movie_viewed(i));
    }
}

/* After world_enter_saved: what it does not set. The viewed movies stay
 * the settings' (Savegame_loadMoviesViewed follows the load). */
static void stats_load(const u8 *b)
{
    int i;

    memcpy(s_stats, b, SAVEGAME_STATS_SIZE);
    game_flags_load(b + GS_FLAGS);
    for (i = 0; i < AMBIENT_MAX; i++) {
        g_world.ambient_done[i] = rd_s32(b + GS_AMBIENT_DONE + 4 * i);
        g_world.ambient_next[i] = rd_u32(b + GS_AMBIENT_NEXT + 4 * i);
    }
    for (i = 0; i < SCRIPT_QUEUE_SIZE; i++) {
        struct script_entry *e = &g_scripts.entries[i];
        const u8 *p = b + GS_QUEUE + 20 * i;

        e->script = rd_s32(p);
        e->line = rd_s32(p + 4);
        e->actor = rd_s32(p + 8);
        e->next = rd_s32(p + 12);
        e->prev = rd_s32(p + 16);
        if (e->next < 0 || e->next >= SCRIPT_QUEUE_SIZE || e->prev < 0
            || e->prev >= SCRIPT_QUEUE_SIZE) {
            e->next = e->prev = 0;
        }
    }
    g_scripts.first = rd_s32(b + GS_QUEUE_FIRST);
    g_scripts.last = rd_s32(b + GS_QUEUE_LAST);
    if (g_scripts.first < 0 || g_scripts.first >= SCRIPT_QUEUE_SIZE || g_scripts.last < 0
        || g_scripts.last >= SCRIPT_QUEUE_SIZE) {
        script_reset();
    }
    g_world.object_x = rd_s32(b + GS_OBJECT_X);
    g_world.object_y = rd_s32(b + GS_OBJECT_Y);
    g_scripts.skip = rd_s32(b + GS_SKIP);
    /* An encounter is never saved running (savegame_save refuses). */
    g_world.encounter = 0;
    g_world.player = rd_s32(b + GS_PLAYER);
    if (g_world.player < 0 || g_world.file.world == NULL
        || g_world.player >= scene_actor_count(&g_world.file)) {
        g_world.player = 0;
    }
    g_world.pan_x = rd_float(b + GS_PAN_X);
    g_world.pan_y = rd_float(b + GS_PAN_Y);
    g_world.pan_index = rd_float(b + GS_PAN_INDEX);
    g_world.pan_add = rd_float(b + GS_PAN_ADD);
    /* Not saved: a pan under way goes on from the camera, as the
     * original's does (world_update_camera). */
    if (g_world.file.world != NULL) {
        const u8 *w = g_world.file.world;
        double dx = g_world.pan_x - rd_s32(w + WS_COORDS), dy = g_world.pan_y - rd_s32(w + WS_COORDS + 4);

        g_world.pan_at = (dx < 0 ? -dx : dx) <= (dy < 0 ? -dy : dy) ? world_camera_y() : world_view43_x();
    }
    g_world.skip_draw = rd_s32(b + GS_SKIP_DRAW);
    g_world.matte_movie = rd_s32(b + GS_MATTE_MOVIE);
    g_world.no_wander = rd_s32(b + GS_NO_WANDER);
    g_world.matte_init = rd_s32(b + GS_MATTE_INIT);
    g_world.matte_sound = rd_s32(b + GS_MATTE_SOUND);
    g_world.frames = rd_u32(b + GS_FRAMES);
    /* Scene_enterLoaded sets g_sceneFlag1: the fade in. */
}

/* sntrm.exe 0x415830 Game_restart and 0x4158F0 Game_reset: the Game
 * Stats cleared, the puzzles reset and SNTRM.DAT's encounters loaded,
 * for a new game. */
void savegame_new_game(void)
{
    static const u8 zero[SAVEGAME_STATS_SIZE];

    stats_load(zero);
    script_reset();
    puzzle_reset();
    encounter_load();
}

/* sntrm.exe 0x440000 Savegame_createDirectory, and 0x414FE0
 * Savegame_getFilename */
void savegame_filename(int slot, char *out, size_t size)
{
    char dir[1024];

    snprintf(dir, sizeof(dir), "%s/SAVES", platform_save_dir());
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        san_log("cannot create %s\n", dir);
    }
    snprintf(out, size, "%s/SAVE%02d.SAV", dir, slot);
}

/* sntrm.exe 0x411630 Savegame_write: one block. */
static int write_block(FILE *f, const void *data, u32 size, u32 count)
{
    u8 head[8];

    wr_u32(head, size);
    wr_u32(head + 4, count);
    return fwrite(head, 8, 1, f) == 1
           && (size * count == 0 || fwrite(data, size, count, f) == count);
}

/* sntrm.exe 0x4114E0 Savegame_saveData, with 0x4116E0
 * Savegame_writeHeader */
static int save_data(const char *path, const char *name, u32 chapter)
{
    static u8 stats[SAVEGAME_STATS_SIZE];
    u8 puzzles[PUZZLE_BLOCK_SIZE], value[4], game_name[SAVEGAME_NAME_SIZE];
    int i, n = encounter_variable_count(), ok;
    u8 *vars = malloc((size_t)n * 2 + 1);
    FILE *f;

    if (vars == NULL || (f = fopen(path, "wb")) == NULL) {
        free(vars);
        return 0;
    }
    memset(game_name, 0, sizeof(game_name));
    snprintf((char *)game_name, sizeof(game_name), "%s", name);
    stats_save(stats);
    puzzle_block_save(puzzles);
    for (i = 0; i < n; i++) {
        wr_u16(vars + 2 * i, (u16)encounter_variable(i));
    }
    wr_u32(value, chapter);
    ok = write_block(f, value, 4, 1);
    ok = ok && write_block(f, game_name, 1, SAVEGAME_NAME_SIZE);
    wr_u32(value, (u32)strlen(VERSION));
    ok = ok && write_block(f, value, 4, 1);
    ok = ok && write_block(f, VERSION, 1, (u32)strlen(VERSION));
    wr_u32(value, BUILD);
    ok = ok && write_block(f, value, 4, 1);
    ok = ok && write_block(f, stats, SAVEGAME_STATS_SIZE, 1);
    ok = ok && write_block(f, g_world.file.world, WORLD_STATS_SIZE, 1);
    ok = ok && write_block(f, puzzles, PUZZLE_BLOCK_SIZE, 1);
    ok = ok && write_block(f, encounter_items(), ENCOUNTER_ITEM_SIZE, (u32)encounter_item_count());
    ok = ok && write_block(f, vars, 2, (u32)n);
    if (g_world.file.script_count != 0) {
        ok = ok && write_block(f, g_world.file.scripts, SCRIPT_RECORD_SIZE, g_world.file.script_count);
    }
    wr_u32(value, world_clock());
    ok = ok && write_block(f, value, 4, 1);
    free(vars);
    if (fclose(f) != 0) {
        ok = 0;
    }
    return ok;
}

/* sntrm.exe 0x4151A0 Savegame_save. Savegame_canSave's disk space check
 * is left to the write (docs/discarded.txt): a short write fails the
 * save. */
int savegame_save(int slot, const char *name)
{
    char path[1024];

    if (g_world.file.world == NULL || slot < 0 || slot > SAVEGAME_QUICK) {
        return 0;
    }
    if (puzzle_current() >= 0 || g_world.encounter) {
        san_log("save %d: not during a puzzle or an encounter\n", slot);
        return 0;
    }
    savegame_filename(slot, path, sizeof(path));
    if (!save_data(path, name, rd_u32(g_world.file.world + WS_CHAPTER))) {
        san_log("WARNING: Could not save game. (%s)\n", path);
        remove(path);
        return 0;
    }
    san_log("saved %s\n", path);
    return 1;
}

/* A save file read whole, its blocks found. */
struct file {
    u8 *data;
    long size, at;
};

/* sntrm.exe 0x410D10 Resource_readFile's checks: the record size and
 * count no larger than what is expected. Returns the block's data, its
 * count in *count, or NULL. Passing a block by is sntrm.exe 0x410E00
 * Savegame_seek. */
static const u8 *block(struct file *f, const char *what, u32 size, u32 max, u32 *count)
{
    u32 s, n;
    const u8 *p;

    if (f->at + 8 > f->size) {
        san_log("save: could not read %s info\n", what);
        return NULL;
    }
    s = rd_u32(f->data + f->at);
    n = rd_u32(f->data + f->at + 4);
    if (s != size || n > max || f->at + 8 + (long)s * (long)n > f->size) {
        san_log("save: %s has %u x %u bytes, expected %u x at most %u\n", what, (unsigned)n,
                (unsigned)s, (unsigned)size, (unsigned)max);
        return NULL;
    }
    p = f->data + f->at + 8;
    f->at += 8 + (long)s * (long)n;
    if (count != NULL) {
        *count = n;
    }
    return p;
}

static int read_file(int slot, struct file *f)
{
    char path[1024];
    FILE *in;

    memset(f, 0, sizeof(*f));
    savegame_filename(slot, path, sizeof(path));
    if ((in = fopen(path, "rb")) == NULL) {
        return 0;
    }
    fseek(in, 0, SEEK_END);
    f->size = ftell(in);
    fseek(in, 0, SEEK_SET);
    f->data = f->size > 0 ? malloc((size_t)f->size) : NULL;
    if (f->data == NULL || fread(f->data, 1, (size_t)f->size, in) != (size_t)f->size) {
        free(f->data);
        f->data = NULL;
        fclose(in);
        return 0;
    }
    fclose(in);
    return 1;
}

/* sntrm.exe 0x41B2E0 Savegame_loadList's entry, 0x41B810 Savegame_check
 * and 0x411450 Savegame_readHeader (which takes any version): only the
 * Level and Game Name blocks are read. */
int savegame_info(int slot, int *chapter, char *name)
{
    char path[1024];
    u8 head[8 + 4 + 8 + SAVEGAME_NAME_SIZE];
    FILE *in;
    u32 n;

    savegame_filename(slot, path, sizeof(path));
    if ((in = fopen(path, "rb")) == NULL) {
        return 0;
    }
    n = (u32)fread(head, 1, sizeof(head), in);
    fclose(in);
    if (n < 20 || rd_u32(head) != 4 || rd_u32(head + 4) != 1 || rd_u32(head + 12) != 1
        || rd_u32(head + 16) > SAVEGAME_NAME_SIZE || n < 20 + rd_u32(head + 16)) {
        return 0;
    }
    if (chapter != NULL) {
        *chapter = (int)rd_u32(head + 8);
    }
    if (name != NULL) {
        memset(name, 0, SAVEGAME_NAME_SIZE);
        memcpy(name, head + 20, rd_u32(head + 16));
        name[SAVEGAME_NAME_SIZE - 1] = 0;
    }
    return 1;
}

/* sntrm.exe 0x41B750 Savegame_load, 0x411770 Savegame_loadData */
int savegame_load(int slot)
{
    struct file f;
    const u8 *level, *stats, *world, *puzzles, *items, *vars, *scripts = NULL, *time;
    u32 n, version_length, item_count, var_count, script_count = 0;
    int scene, i, ok = 0;

    if (!read_file(slot, &f)) {
        san_log("load %d: no save\n", slot);
        return 0;
    }
    level = block(&f, "Level", 4, 1, &n);
    if (level != NULL && block(&f, "Game Name", 1, SAVEGAME_NAME_SIZE, &n) != NULL
        && (time = block(&f, "Version Length", 4, 1, &n)) != NULL
        && (version_length = rd_u32(time)) <= 256
        && block(&f, "Version", 1, version_length, &n) != NULL
        && block(&f, "Build", 4, 1, &n) != NULL
        && (stats = block(&f, "Game Stats", SAVEGAME_STATS_SIZE, 1, &n)) != NULL && n == 1
        && (world = block(&f, "World Stats", WORLD_STATS_SIZE, 1, &n)) != NULL && n == 1
        && (puzzles = block(&f, "Blowup Puzzle Data", PUZZLE_BLOCK_SIZE, 1, &n)) != NULL
        && n == 1
        && (items = block(&f, "Encounter Data", ENCOUNTER_ITEM_SIZE,
                          (u32)encounter_item_count(), &item_count)) != NULL
        && (vars = block(&f, "Encounter Variables", 2, (u32)encounter_variable_count(),
                         &var_count)) != NULL) {
        u32 want = rd_u32(world + WS_SCRIPT_COUNT);

        ok = 1;
        if (want != 0) {
            scripts = block(&f, "Action Lists", SCRIPT_RECORD_SIZE, want, &script_count);
            ok = scripts != NULL && script_count == want;
        }
        time = ok ? block(&f, "Time", 4, 1, &n) : NULL;
        ok = ok && time != NULL;
        scene = (int)rd_u32(level) + 4;
        if (ok && (scene < SCENE_FIRST || scene > SCENE_LAST)) {
            san_log("load %d: chapter %u\n", slot, (unsigned)rd_u32(level));
            ok = 0;
        }
        if (ok) {
            /* Savegame_load: the scene (Scene_load), Game_reset, then the
             * blocks over them. */
            cursor_hide();
            sound_play_music(0, 0);
            if (!world_enter_saved(scene, world, scripts, script_count)) {
                ok = 0;
            } else {
                puzzle_reset();
                stats_load(stats);
                puzzle_block_load(puzzles);
                encounter_load();   /* Encounter_load("SNTRM.DAT") */
                memcpy(encounter_items(), items, (size_t)item_count * ENCOUNTER_ITEM_SIZE);
                for (i = 0; i < (int)var_count; i++) {
                    encounter_set_variable(i, (s16)rd_u16(vars + 2 * i));
                }
                world_saved_player();
                world_set_clock(rd_u32(time), rd_u32(stats + GS_NEXT_FRAME));
                cursor_show();
                san_log("loaded save %d: scene %d\n", slot, scene);
            }
        }
    }
    free(f.data);
    if (!ok) {
        san_log("ERROR: Could not load game %d.\n", slot);
    }
    return ok;
}

/* sntrm.exe 0x41A840 Savegame_hasSavegames */
int savegame_any(void)
{
    int i;

    for (i = 0; i < SAVEGAME_SLOTS; i++) {
        if (savegame_info(i, NULL, NULL)) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x417A40 Savegame_remove */
int savegame_remove(int slot)
{
    char path[1024];

    savegame_filename(slot, path, sizeof(path));
    return remove(path) == 0;
}

/* sntrm.exe 0x4150C0 Savegame_quickSave: the name the quick save had,
 * else the empty slot's text. */
int savegame_quick_save(void)
{
    char name[SAVEGAME_NAME_SIZE];

    if (!savegame_info(SAVEGAME_QUICK, NULL, name) || name[0] == 0) {
        snprintf(name, sizeof(name), "Quick save");
    }
    return savegame_save(SAVEGAME_QUICK, name);
}

/* sntrm.exe 0x414F90 Savegame_quickLoad */
int savegame_quick_load(void)
{
    return savegame_info(SAVEGAME_QUICK, NULL, NULL) && savegame_load(SAVEGAME_QUICK);
}
