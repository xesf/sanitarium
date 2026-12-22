/*
 * world.c - the scene being played (see world.h).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "chapters/chapter.h"
#include "chapters/chapter2.h"
#include "chapters/chapter9.h"
#include "chapters/chapter11.h"
#include "cursor.h"
#include "encounter.h"
#include "puzzles/puzzle.h"
#include "game.h"
#include "graphic.h"
#include "movie.h"
#include "polygon.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "config.h"
#include "speech.h"
#include "text.h"
#include "world.h"
#include "extension.h"

struct world g_world;

/* Cursor slot that Scene_enter sets: cursorResources[9]. */
#define WS_CURSOR_ENTER (WS_CURSORS + 9 * 4)

int world_camera_x(void)
{
    return rd_s32(g_world.file.world + WS_X_LEFT);
}

int world_camera_y(void)
{
    return rd_s32(g_world.file.world + WS_Y_TOP);
}

void world_set_camera(int x, int y)
{
    wr_s32(g_world.file.world + WS_X_LEFT, x);
    wr_s32(g_world.file.world + WS_Y_TOP, y);
}

static void update_music(void);
static resource_id music_id(int entry);

void world_leave(void)
{
    if (g_world.file.world != NULL) {
        sound_forget_pack((int)RESOURCE_PACK(rd_u32(g_world.file.world + WS_BACKGROUND)));
        resource_release_pack((int)RESOURCE_PACK(rd_u32(g_world.file.world + WS_BACKGROUND)));
        scene_file_free(&g_world.file);
        /* The speech heard so far: a whole game would keep over 130 MB. */
        sound_release_unused();
    }
    memset(&g_world, 0, sizeof(g_world));
}

/* The setup Scene_enter gives every actor after the player: visible,
 * direction 1, standing, the position moved from the top left to the feet,
 * and a bounding rect of 2 * x2 by y2 (0x40E5E1 .. 0x40E63B). */
static void enter_actor(int index)
{
    u8 *a = scene_actor(&g_world.file, index);

    wr_u32(a + ACTOR_FLAGS, rd_u32(a + ACTOR_FLAGS) | ACTOR_VISIBLE);
    wr_s32(a + ACTOR_DIRECTION, 1);
    actor_update_status(index, ACTOR_STATUS_ENABLED);
    wr_s32(a + ACTOR_X1, rd_s32(a + ACTOR_X1) - rd_s32(a + ACTOR_X2));
    wr_s32(a + ACTOR_Y1, rd_s32(a + ACTOR_Y1) - rd_s32(a + ACTOR_Y2));
    wr_s32(a + ACTOR_RECT + 12, rd_s32(a + ACTOR_Y2));
    wr_s32(a + ACTOR_RECT + 8, 2 * rd_s32(a + ACTOR_X2));
}

/* sntrm.exe 0x40E460 Scene_enter */
/* sntrm.exe 0x419660 Game_updateReverseStereo: the "Stereo Reverse"
 * setting into the scene, which pans sounds by it. */
void world_update_reverse_stereo(void)
{
    if (g_world.file.world != NULL) {
        wr_s32(g_world.file.world + WS_STEREO_REVERSED, g_config.reverse_stereo);
    }
}

int world_enter(int scene)
{
    struct scene_file file;
    resource_id tables[3];
    u8 *player;
    int i, n;

    if (!scene_file_load(scene, &file)) {
        return 0;
    }
    world_leave();
    g_world.file = file;
    g_world.scene = scene;
    g_world.object_x = g_world.object_y = -1;
    g_world.pointer_x = g_world.pointer_y = -1;
    g_world.item_focus = -1;
    g_world.frames = 0;
    g_world.next_frame = 0;
    g_world.steer = 0;
    script_reset();
    /* Not in the original, which sets it only when the menu's toggle
     * changes, so a new scene lost it: the setting, in every scene. */
    world_update_reverse_stereo();
    game_flag_set(GAME_FLAG_SCRIPT_BUSY);
    g_world.player = 0;

    /* Objects: priorities 4091, 4087, ... in file order, and the flags
     * 0x4000 and 0x8000 cleared. */
    n = scene_object_count(&g_world.file);
    for (i = 0; i < n; i++) {
        u8 *o = scene_object(&g_world.file, i);

        wr_s32(o + OBJ_PRIORITY, 4091 - 4 * i);
        wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~0xC000u);
    }

    {
        resource_id cursor = rd_u32(g_world.file.world + WS_CURSOR_ENTER);

        cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_BOUNCE);
    }
    /* The scene's WM_ASYLUM_INIT, which follows the load, ends with
     * Cursor_show: a scene starts with the cursor shown. */
    cursor_show();
    wr_s32(g_world.file.world + WS_SCENE_RECT, 0);
    screen_queue_clear();
    wr_s32(g_world.file.world + WS_MOTION, WORLD_MOTION_FOLLOW);

    /* The player: the rect first, and the scroll rect from it, then
     * visible and standing, then the position, in that order. */
    player = scene_actor(&g_world.file, g_world.player);
    wr_s32(player + ACTOR_RECT + 12, rd_s32(player + ACTOR_Y2));
    wr_s32(player + ACTOR_RECT + 8, 2 * rd_s32(player + ACTOR_X2));
    wr_s32(g_world.file.world + WS_BOUNDING_RECT, 195);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 4, 115);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 8, 445 - 2 * rd_s32(player + ACTOR_X2));
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 12, 345 - rd_s32(player + ACTOR_Y2));
    wr_u32(player + ACTOR_FLAGS, rd_u32(player + ACTOR_FLAGS) | ACTOR_VISIBLE);
    actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    wr_s32(player + ACTOR_X1, rd_s32(player + ACTOR_X1) - rd_s32(player + ACTOR_X2));
    wr_s32(player + ACTOR_Y1, rd_s32(player + ACTOR_Y1) - rd_s32(player + ACTOR_Y2));

    n = scene_actor_count(&g_world.file);
    for (i = 1; i < n; i++) {
        enter_actor(i);
    }

    for (i = 0; i < 3; i++) {
        tables[i] = rd_u32(g_world.file.world + WS_SHADE_TABLES + 4 * i);
    }
    screen_setup_trans_tables(3, tables);
    screen_select_trans_table(1);

    /* 0x40E63D: the scene's script, then the fade in (g_sceneFlag1) and
     * the player enabled once more. */
    if (rd_s32(g_world.file.world + WS_SCENE_SCRIPT) != 0) {
        script_queue(rd_s32(g_world.file.world + WS_SCENE_SCRIPT), 0);
    }
    /* 0x40E5A0: the music the scene file names, but none at the start
     * of chapter 1 (its script starts it). */
    {
        int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
        int music = rd_s32(g_world.file.world + WS_MUSIC_CURRENT);

        /* 0x40E6AD: whose voice the player has, per chapter (0x441298). */
        static const s32 voices[16] = { 0, 0, 0, 0, 1, 0, 2, 0, 3, 0, 1, 1, 3, 0, 0, 0 };

        wr_s32(g_world.file.world + WS_PLAYER_TYPE, voices[chapter & 15]);
        sound_play_music(0, 0);
        resource_set_music(chapter + 4);
        if (music != MUSIC_NONE && chapter != 1 && resource_pack_exists(2)) {
            sound_play_music(music_id(music), g_sound_music_volume);
        }
    }
    g_world.scene_flag1 = 1;
    wr_u32(player + ACTOR_LAST_UPDATE, g_world.frames);
    actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    g_world.next_player = -1;
    if (rd_u32(g_world.file.world + WS_CHAPTER) == 9) {
        world_change_player(1);
    }
    return 1;
}

/* sntrm.exe 0x40E2C0 Scene_enterLoaded, with the part of
 * Savegame_load (0x41B750) that loads the scene first: the scene's file
 * for its resources and polygons, its world record and scripts replaced
 * by the saved ones. */
int world_enter_saved(int scene, const u8 *world, const u8 *scripts, u32 script_count)
{
    struct scene_file file;
    resource_id tables[3];
    int i, n;

    if (!scene_file_load(scene, &file)) {
        return 0;
    }
    memcpy(file.world, world, WORLD_STATS_SIZE);
    free(file.scripts);
    file.scripts = NULL;
    file.script_count = 0;
    if (script_count != 0) {
        file.scripts = malloc((size_t)script_count * SCRIPT_RECORD_SIZE);
        if (file.scripts == NULL) {
            san_fatal("Unable to allocate %u bytes for action lists",
                      (unsigned)(script_count * SCRIPT_RECORD_SIZE));
        }
        memcpy(file.scripts, scripts, (size_t)script_count * SCRIPT_RECORD_SIZE);
        file.script_count = script_count;
    }
    world_leave();
    g_world.file = file;
    g_world.scene = scene;
    g_world.object_x = g_world.object_y = -1;
    g_world.pointer_x = g_world.pointer_y = -1;
    g_world.item_focus = -1;
    g_world.next_player = -1;
    script_reset();
    world_update_reverse_stereo();

    game_flag_set(GAME_FLAG_SCRIPT_BUSY);
    screen_queue_clear();
    for (i = 0; i < 3; i++) {
        tables[i] = rd_u32(g_world.file.world + WS_SHADE_TABLES + 4 * i);
    }
    screen_setup_trans_tables(3, tables);
    screen_select_trans_table(1);

    n = scene_object_count(&g_world.file);
    for (i = 0; i < n; i++) {
        u8 *o = scene_object(&g_world.file, i);

        wr_s32(o + OBJ_PRIORITY, 4091 - 4 * i);
        wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~0xC000u);
    }
    {
        resource_id cursor = rd_u32(g_world.file.world + WS_CURSOR_ENTER);
        int music = rd_s32(g_world.file.world + WS_MUSIC_CURRENT);

        cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_BOUNCE);
        cursor_show();
        sound_play_music(0, 0);
        resource_set_music((int)rd_u32(g_world.file.world + WS_CHAPTER) + 4);
        if (music != MUSIC_NONE && resource_pack_exists(2)) {
            sound_play_music(music_id(music), g_sound_music_volume);
        }
    }
    g_world.scene_flag1 = 1;
    g_world.last_idle_line = 1;
    return 1;
}

void world_play_music(void)
{
    int music = rd_s32(g_world.file.world + WS_MUSIC_CURRENT);

    if (music != MUSIC_NONE && resource_pack_exists(2)) {
        sound_play_music(music_id(music), g_sound_music_volume);
    }
}

/* The rest of Scene_enterLoaded, once the Game Stats have set
 * g_playerIndex and g_screenUpdateCount: the scroll rect from the
 * player's rect, and the player's last update. */
void world_saved_player(void)
{
    u8 *player = scene_actor(&g_world.file, g_world.player);

    wr_s32(g_world.file.world + WS_BOUNDING_RECT, 195);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 4, 115);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 8, 445 - rd_s32(player + ACTOR_RECT + 8));
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 12, 345 - rd_s32(player + ACTOR_RECT + 12));
    wr_u32(player + ACTOR_LAST_UPDATE, g_world.frames);
}

/* ------------------------------------------------------------------ */
/* Update                                                              */

/* The centre of the object's current frame, for objects that track it
 * (OBJ_TRACK == 1): g_object_x / g_object_y. */
static void track_frame(const u8 *o, int frame)
{
    struct graphic_frame f;

    if (rd_s32(o + OBJ_TRACK) != 1 || !graphic_frame(rd_u32(o + OBJ_RESOURCE), frame, &f)) {
        return;
    }
    g_world.object_x = rd_s32(o + OBJ_X) + f.x + f.width / 2;
    g_world.object_y = rd_s32(o + OBJ_Y) + f.y + f.height / 2;
}

static void untrack(const u8 *o)
{
    if (rd_s32(o + OBJ_TRACK) == 1) {
        g_world.object_x = -1;
        g_world.object_y = -1;
    }
}

/* sntrm.exe 0x40D0E0 Object_updateSoundItems: an object out of sight
 * stops its looping sounds, and 0x414C30 Scene_EXPLODED_stopSound its
 * OBJ_SOUND (not for object 0, as in the original). */
static void object_sounds_stop(int index)
{
    u8 *o = scene_object(&g_world.file, index);
    int k;

    for (k = 0; k < OBJ_SLOTS; k++) {
        u8 *slot = o + OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * k;
        resource_id id = rd_u32(slot);

        if (id != 0 && sound_is_playing(id) && rd_s32(slot + 4) != 0) {
            sound_stop(id);
            wr_u32(slot, 0);
            wr_u32(slot + 4, 0);
        }
    }
    if (index != 0 && rd_u32(o + OBJ_SOUND) != 0 && sound_is_playing(rd_u32(o + OBJ_SOUND))) {
        sound_stop(rd_u32(o + OBJ_SOUND));
    }
}

/* sntrm.exe 0x409880 Object_playSounds, on each new frame: the looping
 * slots keep playing, louder or softer with the player's distance and
 * quiet below -5000; the frame's own sounds start. Then 0x414E50
 * Scene_EXPLODED_setVolume (kind 4) for OBJ_SOUND. */
static void object_play_sounds(int index)
{
    u8 *o = scene_object(&g_world.file, index);
    int sx = rd_s32(o + OBJ_SOUND_X), sy = rd_s32(o + OBJ_SOUND_Y), k;
    int frame = rd_s32(o + OBJ_FRAME);
    struct graphic_frame f;

    if (sx == 0 && sy == 0) {
        if (rd_u32(o + OBJ_FLAGS) & 4) {
            /* The original reads the start of the resource itself here;
             * no object in the data takes this path. */
            const u8 *d = resource_try_get(rd_u32(o + OBJ_RESOURCE), NULL);

            if (d != NULL) {
                sx = rd_s32(o + OBJ_X) + rd_s32(d + 4) / 2;
                sy = rd_s32(o + OBJ_Y) + rd_s32(d) / 2;
            }
        } else if (graphic_frame(rd_u32(o + OBJ_RESOURCE), frame, &f)) {
            sx = rd_s32(o + OBJ_X) + f.width / 2;
            sy = rd_s32(o + OBJ_Y) + f.height / 2;
        }
    }
    for (k = 0; k < OBJ_SLOTS; k++) {
        u8 *slot = o + OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * k;
        resource_id id = rd_u32(slot);
        int volume;

        if (id == 0) {
            continue;
        }
        volume = g_sound_sfx_volume + world_sound_volume(sx, sy, rd_s32(slot + 8), rd_s32(slot + 12));
        if (rd_s32(slot + 4) != 0 && !sound_is_playing(id) && volume > -5000) {
            sound_play(id, 1, volume, world_sound_pan(sx, sy));
        }
        if (sound_is_playing(id)) {
            if (volume > -5000) {
                sound_set_pan(id, world_sound_pan(sx, sy));
                sound_set_volume(id, SAN_MIN(volume, 0));
            } else {
                sound_stop(id);
                wr_u32(slot, 0);
            }
        }
    }
    for (k = 0; k < OBJ_FRAME_SOUNDS_MAX; k++) {
        const u8 *e = o + OBJ_FRAME_SOUNDS + OBJ_FRAME_SOUND_SIZE * k;
        resource_id id = rd_u32(e);
        int at = rd_s32(e + 4), n = rd_s32(e + 8);

        if (at > frame || id == 0) {
            break;
        }
        if (at == frame && n >= 0 && n < OBJ_SLOTS) {
            u8 *slot = o + OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * n;
            int volume;

            if (rd_u32(slot) != 0 && rd_s32(slot + 4) == 0) {
                sound_stop(rd_u32(slot));
                wr_u32(slot, 0);
            }
            wr_u32(slot, id);
            wr_s32(slot + 4, rd_s32(e + 16));
            wr_s32(slot + 8, rd_s32(e + 12));
            wr_s32(slot + 12, rd_s32(e + 20));
            if (!sound_is_playing(id)) {
                volume = g_sound_sfx_volume + world_sound_volume(sx, sy, rd_s32(e + 12), rd_s32(e + 20));
                if (volume > -5000) {
                    sound_play(id, rd_s32(e + 16), volume, world_sound_pan(sx, sy));
                }
            }
        }
    }
    if (rd_u32(o + OBJ_SOUND) != 0 && sound_is_playing(rd_u32(o + OBJ_SOUND))
        && graphic_frame(rd_u32(o + OBJ_RESOURCE), frame, &f)) {
        int volume = g_sound_voice_volume
                     + world_sound_volume(rd_s32(o + OBJ_X) + f.width / 2, rd_s32(o + OBJ_Y) + f.height / 2,
                                          rd_s32(o + OBJ_SOUND_ATTENUATION), 0);

        sound_set_volume(rd_u32(o + OBJ_SOUND), SAN_MAX(volume, SOUND_SILENCE));
    }
}

/* sntrm.exe 0x40D140 Object_getRandomResourceId: one of the object's 5
 * ids that are set. */
static resource_id object_random_resource(const u8 *o)
{
    resource_id ids[5];
    int n = 0, k;

    for (k = 0; k < 5; k++) {
        if (rd_u32(o + OBJ_RANDOM_IDS + 4 * k) != 0) {
            ids[n++] = rd_u32(o + OBJ_RANDOM_IDS + 4 * k);
        }
    }
    return ids[game_rand() % n];
}

/* sntrm.exe 0x40CBD0 Object_update. Not yet: the chapter hooks (a table
 * at 0x445158) and Object_getRandomResourceId. */
static void update_objects(void)
{
    int i, n = scene_object_count(&g_world.file);
    u32 now = g_world.tick;

    for (i = 0; i < n; i++) {
        u8 *o = scene_object(&g_world.file, i);
        u32 flags = rd_u32(o + OBJ_FLAGS);
        int frame = rd_s32(o + OBJ_FRAME), count = rd_s32(o + OBJ_FRAME_COUNT);
        int fps = rd_s32(o + OBJ_FPS);
        u32 since = now - rd_u32(o + OBJ_TICK);
        u32 step_ms, wait_ms = 1000u * (u32)rd_s32(o + OBJ_WAIT);
        int changed = 0;
        s32 conds[OBJECT_FLAG_COUNT];
        int k;

        if (rd_s32(o + OBJ_STATUS) != 4) {
            continue;
        }
        for (k = 0; k < OBJECT_FLAG_COUNT; k++) {
            conds[k] = rd_s32(o + OBJ_GAME_FLAGS + 4 * k);
        }
        if (!(flags & OBJECT_VISIBLE) || !game_flags_match(conds, OBJECT_FLAG_COUNT)) {
            object_sounds_stop(i);
            continue;
        }
        if (count <= 0) {
            continue;
        }
        /* Original bug: an object with 0 frames a second divides by zero
         * once one of its animation flags is set. Fixed: it stays still. */
        step_ms = fps > 0 ? 1000u / (u32)fps : 0xFFFFFFFFu;

        if ((flags & OBJECT_LOOP)
            || ((flags & OBJECT_IDLE) && (frame != 0 || since < wait_ms))) {
            /* Loops; an idle object plays its loop to frame 0, then waits. */
            if (!(flags & OBJECT_LOOP) && frame == 0) {
                goto done;      /* waiting: frame 0 and within the wait */
            }
            if (since >= step_ms) {
                frame = (frame + 1) % count;
                changed = 1;
            }
        } else if (flags & OBJECT_IDLE) {
            /* Waited long enough at frame 0: restart now and then. */
            if (game_rand() % SAN_MAX(rd_s32(o + OBJ_CHANCE), 1) == 1) {
                if (rd_u32(o + OBJ_RANDOM_IDS) != 0) {
                    resource_id id = object_random_resource(o);

                    wr_u32(o + OBJ_RESOURCE, id);
                    count = graphic_frame_count(id);
                    wr_s32(o + OBJ_FRAME_COUNT, count);
                }
                frame++;
            }
            changed = 1;    /* the wait starts again, rolled or not */
        } else if (flags & OBJECT_RANDOM_STEP) {
            if (since >= wait_ms) {
                if (game_rand() % SAN_MAX(rd_s32(o + OBJ_CHANCE), 1) == 1) {
                    frame = (frame + 1) % count;
                }
                changed = 1;
            }
        } else if (flags & OBJECT_ONCE) {
            if (since >= step_ms) {
                frame++;
                if (frame >= count - 1) {
                    flags &= ~(u32)OBJECT_ONCE;
                    untrack(o);
                } else {
                    track_frame(o, frame);
                }
                changed = 1;
            }
        } else if (flags & (OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN)) {
            if (since >= step_ms) {
                if (flags & OBJECT_BOUNCE_UP) {
                    if (frame == count - 1) {
                        frame--;
                        flags = (flags & ~(u32)(OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN))
                                | OBJECT_BOUNCE_DOWN;
                    } else {
                        frame++;
                    }
                } else if (frame != 0) {
                    frame--;
                } else {
                    frame = 1;
                    flags = (flags & ~(u32)(OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN))
                            | OBJECT_BOUNCE_UP;
                }
                changed = 1;
            }
        } else if (flags & OBJECT_ONCE_BACK) {
            if (since >= step_ms) {
                frame--;
                if (frame <= 0) {
                    flags &= ~(u32)OBJECT_ONCE_BACK;
                    untrack(o);
                } else {
                    track_frame(o, frame);
                }
                changed = 1;
            }
        }
        if (changed) {
            wr_u32(o + OBJ_TICK, now);
        }
    done:
        /* Slowing down at the last frame, two frames a second at a time,
         * from at most 15, until it stops. */
        if ((flags & OBJECT_SLOW_DOWN) && frame == count - 1) {
            fps = fps > 15 ? 15 : SAN_MAX(fps - 2, 0);
            wr_s32(o + OBJ_FPS, fps);
            if (fps == 0) {
                flags &= 0xFFFEF1C7u;
            }
        }
        wr_s32(o + OBJ_FRAME, frame);
        wr_u32(o + OBJ_FLAGS, flags);
        if (changed) {
            object_play_sounds(i);
        }
        chapter_object(i);
    }
}

/* sntrm.exe 0x40B5B0 Scene_updateScene, without the mouse, the ambient
 * sounds, the music, the camera and the scripts. */
void world_walk_start(void)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS);

    wr_s32(p + ACTOR_LAST_UPDATE, (int)g_world.frames);
    speech_stop();      /* the right button cuts the line playing */
    if (status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10) {
        actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
        sound_play(SOUND_COMMON_5, 0, g_sound_sfx_volume, 0);
    } else if (status != ACTOR_STATUS_DISABLED) {
        actor_update_status(g_world.player, ACTOR_STATUS_WALKING);
    }
}

void world_walk_stop(void)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

    g_world.last_idle_line = g_world.frames;
    g_world.steer = 0;
    if (status == ACTOR_STATUS_WALKING) {
        actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
        status = ACTOR_STATUS_ENABLED;
    }
    if (status == ACTOR_STATUS_12) {
        actor_update_status(g_world.player, ACTOR_STATUS_14);
    }
}

/* sntrm.exe 0x40D190 Scene_updateMouse: the direction from the player's
 * box to the point, in background pixels. Near the box's edges it keeps
 * the direction it has, so that it does not flicker. world_update_cursor
 * shows the direction with the cursor. */
static void player_rect(int *l, int *t, int *r, int *b)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int x = rd_s32(p + ACTOR_X1), y = rd_s32(p + ACTOR_Y1);
    int x2 = rd_s32(p + ACTOR_X2), y2 = rd_s32(p + ACTOR_Y2);

    if (scene_world_u32(&g_world.file, WS_CHAPTER) != 2 || g_world.player != 10) {
        *l = x + 20;
        *t = y;
        *r = x + 2 * x2;
        *b = y + y2;
    } else {
        *l = x + 50;
        *t = y + 60;
        *r = x + x2 + 10;
        *b = y + y2 - 20;
    }
}

static int pointer_direction(int mx, int my)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int dir = rd_s32(p + ACTOR_DIRECTION);
    int l, t, r, b, d = -1;

    player_rect(&l, &t, &r, &b);
    if (mx < l) {
        if (my < t) {
            d = dir == 0 ? (l - mx > 10 ? 1 : -1) : dir == 2 ? (t - my > 10 ? 1 : -1) : 1;
        } else if (my > b) {
            d = dir == 2 ? (my - b > 10 ? 3 : -1) : dir == 4 ? (l - mx > 10 ? 3 : -1) : 3;
        } else {
            d = dir == 1 ? (my - t > 10 ? 2 : -1) : dir == 3 ? (b - my > 10 ? 2 : -1) : 2;
        }
    } else if (mx > r) {
        if (my < t) {
            d = dir == 0 ? (mx - r > 10 ? 7 : -1) : dir == 6 ? (t - my > 10 ? 7 : -1) : 7;
        } else if (my > b) {
            d = (dir == 4 && mx - r <= 10) || (dir == 6 && my - b <= 10) ? -1 : 5;
        } else {
            d = dir == 5 ? (b - my > 10 ? 6 : -1) : dir == 7 ? (my - t > 10 ? 6 : -1) : 6;
        }
    } else if (my < t) {
        d = dir == 1 ? (mx - l > 10 ? 0 : -1) : dir == 7 ? (r - mx > 10 ? 0 : -1) : 0;
    } else if (my > b) {
        d = dir == 3 ? (mx - l > 10 ? 4 : -1) : dir == 5 ? (r - mx > 10 ? 4 : -1) : 4;
    }
    return d;
}

static void steer(void)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);
    int dir = g_world.steer == 1 ? pointer_direction(g_world.steer_x, g_world.steer_y)
              : g_world.steer == 2 ? g_world.steer_dir : -1;

    if (dir >= 0 && (status == ACTOR_STATUS_WALKING || status == ACTOR_STATUS_12)) {
        actor_update_from_direction(g_world.player, dir);
    }
}

/* Not in the original: while run is held and the player walks under
 * the player's control, a second step each frame (the walk and its
 * animation twice as fast). */
static void player_run(void)
{
    int status;

    if (!g_world.run || g_world.busy || g_world.encounter) {
        return;
    }
    status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);
    if (status == ACTOR_STATUS_WALKING || status == ACTOR_STATUS_WALKING_PATH) {
        actor_update(g_world.player);
    }
}

/* sntrm.exe 0x40B5B0 Scene_updateScene: while a movie holds the screen
 * (the matte bars at 170 without sound) only the scripts run. Returns 1
 * when a script left the scene. */
static int update_frame(void)
{
    int i, n = scene_actor_count(&g_world.file);

    if (g_world.matte != 170 || g_world.matte_sound) {
        steer();
        for (i = 0; i < n; i++) {
            actor_update(i);
        }
        player_run();
        update_objects();
        world_update_ambient();
        update_music();
        world_update_camera();
    }
    return script_process();
}

static int room_width(void);
static int object_on_screen(const u8 *o);

/* The width of the background the view shows: a narrow room's (see
 * room_width), a background narrower than the view, else the view. */
int world_visible_width(void)
{
    int room = g_world.file.world != NULL ? room_width() : 0;

    if (room > 0) {
        return room;
    }
    /* A background narrower than the view (drawn centred) shows whole. */
    return g_world.file.world != NULL ? SAN_MIN(rd_s32(g_world.file.world + WS_WIDTH), g_screen.width)
                                      : g_screen.width;
}

int world_view43_x(void)
{
    return world_camera_x() + (world_visible_width() - SCREEN_BASE_WIDTH) / 2;
}

void world_set_view43_x(int x)
{
    wr_s32(g_world.file.world + WS_X_LEFT, x - (world_visible_width() - SCREEN_BASE_WIDTH) / 2);
}

/* The integer conversion of the original's pans: x87 fistp of a value the
 * compiler truncated toward zero. */
static int trunc_int(double v)
{
    return (int)v;
}

/* Not in the original: the width of the scene rect in use when it is
 * narrower than the view, else 0. Some scenes pack several rooms side
 * by side in one background (scene 12: rect 1 is a 640-wide room); the
 * original's 640 view fits such a room, a wide view would show the next
 * room beside it. Such a room is drawn centred, black at its sides. */
static int room_width(void)
{
    const u8 *w = g_world.file.world;
    int k = rd_s32(w + WS_SCENE_RECT), width;

    if (k < 0 || k >= 6) {
        return 0;
    }
    width = rd_s32(w + WS_SCENE_RECTS + 16 * k + 8) - rd_s32(w + WS_SCENE_RECTS + 16 * k) + 1;
    return width > 0 && width < g_screen.width && width < rd_s32(w + WS_WIDTH) ? width : 0;
}

/* sntrm.exe 0x40DAE0 Scene_updateCoordinates. The original works on the
 * 640 x 480 view; so does this, on the 4:3 part of the wide view, and the
 * wide view is then kept inside the background and the scene rect.
 *
 * Motion 1 (WORLD_MOTION_FOLLOW) keeps the player's top left inside the
 * scroll rect (WS_BOUNDING_RECT). Motions 2 and 5 pan towards
 * WS_COORDS, one step a frame along the longer axis and pan_add along
 * the other, then stop at motion 3. The original steps on from the
 * camera's place; here from pan_at, as the wide view's clamps can hold
 * the camera short of a target the 640 view reaches, and the pan then
 * never ended (SCN.007 script 17, the King's dance: a pan to x 618 waits
 * for its end, and the game with it). */
void world_update_camera(void)
{
    u8 *w = g_world.file.world;
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int view_w = g_screen.width, view_h = g_screen.height;
    int x = world_view43_x(), y = world_camera_y(), k = rd_s32(w + WS_SCENE_RECT);
    int motion = rd_s32(w + WS_MOTION);

    if (motion == WORLD_MOTION_FOLLOW) {
        int px = rd_s32(p + ACTOR_X1) - x, py = rd_s32(p + ACTOR_Y1) - y;
        int l = rd_s32(w + WS_BOUNDING_RECT), t = rd_s32(w + WS_BOUNDING_RECT + 4);
        int r = rd_s32(w + WS_BOUNDING_RECT + 8), b = rd_s32(w + WS_BOUNDING_RECT + 12);

        if (px < l) {
            x += px - l;
        } else if (px > r) {
            x += px - r;
        }
        if (py < t) {
            y += py - t;
        } else if (py > b) {
            y += py - b;
        }
        x = SAN_MAX(SAN_MIN(x, rd_s32(w + WS_WIDTH) - SCREEN_BASE_WIDTH), 0);
        y = SAN_MAX(SAN_MIN(y, rd_s32(w + WS_HEIGHT) - SCREEN_HEIGHT), 0);
    } else if (motion == 2 || motion == 5) {
        int c0 = rd_s32(w + WS_COORDS), c1 = rd_s32(w + WS_COORDS + 4);
        int c2 = rd_s32(w + WS_COORDS + 8), target, moved;

        g_world.pan_index += g_world.pan_add;
        if (abs(trunc_int((double)g_world.pan_x - c0)) <= abs(trunc_int((double)g_world.pan_y - c1))) {
            target = c1;
            if (c1 != y) {
                x = trunc_int((double)g_world.pan_index + g_world.pan_x);
            }
            y = moved = g_world.pan_at += c2;
        } else {
            target = c0;
            if (c0 != x) {
                y = trunc_int((double)g_world.pan_index + g_world.pan_y);
            }
            x = moved = g_world.pan_at += c2;
        }
        if (abs(moved - target) <= abs(c2)) {
            wr_s32(w + WS_MOTION, 3);
            wr_s32(w + WS_COORDS, -1);
        }
    }
    world_set_view43_x(x);
    world_set_camera(world_camera_x(), y);
    x = world_camera_x();

    /* The wide view inside the background, then inside the scene rect. A
     * background narrower than the view is centred by world_draw. */
    x = SAN_MIN(x, rd_s32(w + WS_WIDTH) - view_w);
    y = SAN_MIN(y, rd_s32(w + WS_HEIGHT) - view_h);
    x = SAN_MAX(x, 0);
    y = SAN_MAX(y, 0);
    if (k >= 0 && k < 6) {
        const u8 *r = w + WS_SCENE_RECTS + 16 * k;

        x = SAN_MAX(x, rd_s32(r));
        y = SAN_MAX(y, rd_s32(r + 4));
        if (x + view_w - 1 > rd_s32(r + 8)) {
            x = rd_s32(r + 8) - (view_w - 1);
        }
        if (y + view_h - 1 > rd_s32(r + 12)) {
            y = rd_s32(r + 12) - (view_h - 1);
        }
        if (room_width() > 0) {
            /* A room narrower than the view: its left edge, drawn centred. */
            x = rd_s32(r);
        }
    }
    world_set_camera(SAN_MAX(x, 0), SAN_MAX(y, 0));
}

/* Not in the original: --camera-check. Sweeps the camera over the
 * scene (each scene rect, both axes) through world_update_camera's
 * clamps and prints the camera's range and any columns or rows of the
 * view that fall outside the background art. */
void world_camera_check(void)
{
    u8 *w = g_world.file.world;
    struct graphic_frame bg;
    int keep_x = world_camera_x(), keep_y = world_camera_y(), keep_k = rd_s32(w + WS_SCENE_RECT);
    int keep_motion = rd_s32(w + WS_MOTION), k;

    if (!graphic_frame(rd_u32(w + WS_BACKGROUND), 0, &bg)) {
        return;
    }
    printf("camera-check scene %d view %dx%d: art %dx%d, WS size %dx%d, rect in use %d\n",
           g_world.scene, g_screen.width, g_screen.height, bg.width, bg.height,
           rd_s32(w + WS_WIDTH), rd_s32(w + WS_HEIGHT), keep_k);
    /* What the wide view shows now that the original's 640 middle does
     * not: visible objects and actors only in the side strips. */
    {
        int n = scene_object_count(&g_world.file), i, mid = world_view43_x();

        for (i = 0; i < n; i++) {
            const u8 *o = scene_object(&g_world.file, i);
            int x = rd_s32(o + OBJ_X), l = rd_s32(o + OBJ_RECT) + x, r = rd_s32(o + OBJ_RECT + 8) + x;

            if (object_on_screen(o) && !(SAN_MAX(l, mid) < SAN_MIN(r, mid + SCREEN_BASE_WIDTH))) {
                printf("  only in the sides now: object %d \"%.52s\" x %d .. %d (middle %d .. %d)\n", i,
                       (const char *)(o + OBJ_NAME), l, r, mid, mid + SCREEN_BASE_WIDTH - 1);
            }
        }
        n = scene_actor_count(&g_world.file);
        for (i = 0; i < n; i++) {
            if (actor_on_screen(i, 1) && !actor_on_screen(i, 0)) {
                printf("  only in the sides now: actor %d \"%.52s\"\n", i,
                       (const char *)(scene_actor(&g_world.file, i) + ACTOR_NAME));
            }
        }
    }
    wr_s32(w + WS_MOTION, 3);
    for (k = -1; k < 6; k++) {
        const u8 *r = w + WS_SCENE_RECTS + 16 * (k < 0 ? 0 : k);
        int x0 = 1 << 30, x1 = -(1 << 30), y0 = 1 << 30, y1 = -(1 << 30), tx, ty;

        if (k >= 0 && (rd_s32(r + 8) <= rd_s32(r) || rd_s32(r + 12) <= rd_s32(r + 4)
                       || rd_s32(r) < 0 || rd_s32(r + 4) < 0 || rd_s32(r + 8) > 2 * bg.width
                       || rd_s32(r + 12) > 2 * bg.height)) {
            continue;   /* not a rect: the bytes after the scene's own */
        }
        wr_s32(w + WS_SCENE_RECT, k);
        for (tx = -400; tx <= rd_s32(w + WS_WIDTH) + 400; tx += 4) {
            for (ty = -400; ty <= rd_s32(w + WS_HEIGHT) + 400; ty += 64) {
                world_set_camera(tx, ty);
                world_update_camera();
                x0 = SAN_MIN(x0, world_camera_x());
                x1 = SAN_MAX(x1, world_camera_x());
                y0 = SAN_MIN(y0, world_camera_y());
                y1 = SAN_MAX(y1, world_camera_y());
            }
        }
        printf("  rect %d", k);
        if (k >= 0) {
            printf(" (%d, %d) - (%d, %d)", rd_s32(r), rd_s32(r + 4), rd_s32(r + 8), rd_s32(r + 12));
        }
        printf(": camera x %d .. %d, y %d .. %d", x0, x1, y0, y1);
        if (bg.width >= g_screen.width && x1 + world_visible_width() > bg.width) {
            printf("; %d columns past the art's right edge", x1 + world_visible_width() - bg.width);
        }
        if (bg.height >= g_screen.height && y1 + g_screen.height > bg.height) {
            printf("; %d rows past the art's bottom", y1 + g_screen.height - bg.height);
        }
        if (x0 < 0 || y0 < 0) {
            printf("; before the art's top left");
        }
        if (room_width() > 0) {
            printf("; a room %d wide, drawn centred", room_width());
        } else if (k >= 0 && rd_s32(r) >= bg.width) {
            printf("; outside the art");
        }
        printf("\n");
    }
    wr_s32(w + WS_SCENE_RECT, keep_k);
    wr_s32(w + WS_MOTION, keep_motion);
    world_set_camera(keep_x, keep_y);
}

resource_id world_scene_palette(void)
{
    int area = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_AREA);
    resource_id pal = 0;

    if (area >= 0 && area < scene_action_count(&g_world.file)) {
        pal = rd_u32(scene_action(&g_world.file, area) + ACTION_PALETTE);
    }
    return pal != 0 ? pal : rd_u32(g_world.file.world + WS_PALETTE);
}

/* The scene's palette moved `num` / `den` of the way from `from` to `to`
 * (C's truncating division, as the original's). */
static void matte_palette(const u8 *from, const u8 *to, int num, int den)
{
    u8 rgb[768];
    int i;

    for (i = 0; i < 768; i++) {
        rgb[i] = (u8)(from[i] - num * (from[i] - to[i]) / den);
    }
    screen_set_palette(rgb);
}

static void scene_rgb(u8 *rgb)
{
    memcpy(rgb, g_screen.palette, 768);
    graphic_palette(world_scene_palette(), rgb);
}

void world_resume(void)
{
    resource_id tables[3];
    int i;

    cursor_set(rd_u32(g_world.file.world + WS_CURSORS), 0, 0, 0, CURSOR_ANIM_NONE);
    screen_fill_rect(0, 0, g_screen.width, g_screen.height, 0);
    text_load_font(rd_u32(g_world.file.world + WS_FONT1));
    screen_load_palette(world_scene_palette());
    for (i = 0; i < 3; i++) {
        tables[i] = rd_u32(g_world.file.world + WS_SHADE_TABLES + 4 * i);
    }
    screen_setup_trans_tables(3, tables);
    screen_select_trans_table(1);
    cursor_show();
}

void world_grey_step(int step)
{
    u8 main[768];

    if (step >= 21) {
        screen_set_palette(g_world.matte_grey);
        screen_fade_to_colour(0, 25, 10);
        return;
    }
    scene_rgb(main);
    matte_palette(main, g_world.matte_grey, 4 * step, 85);
}

/* sntrm.exe 0x406D20 Encounter_drawScreen, each frame while the bars are
 * up: they grow by 4 a frame to 84 with the scene fading to grey; at 85
 * the movie plays; then they stay (170), or (with the scene's sound) go
 * from 90 to 170 shrinking, the grey fading back. world_draw draws them
 * (matte_bars) over the scene. */
void world_matte_step(void)
{
    u8 main[768];

    if (!g_world.matte_init) {
        g_world.matte = 85;
    }
    if (g_world.matte < 84) {
        g_world.matte_bars = g_world.matte;
        g_world.matte += 4;
        scene_rgb(main);
        matte_palette(main, g_world.matte_grey, g_world.matte, 85);
    } else if (g_world.matte == 85) {
        if (g_world.matte_init) {
            g_world.matte_bars = 82;
            screen_set_palette(g_world.matte_grey);
        } else {
            g_world.matte_init = 1;
            g_world.matte_bars = 240;
        }
        if (g_world.matte_movie) {
            if (!g_world.matte_var2) {
                sound_play_music(0, 0);
            }
            if (!g_script_headless) {
                if (!movie_play(g_world.movie)) {
                    g_world.next_scene = -1;
                }
            } else {
                san_log("movie %d (not played in a --shot)\n", g_world.movie);
            }
            if (g_world.matte_sound) {
                g_world.matte_bars = 82;
                screen_set_palette(g_world.matte_grey);
                if (!g_world.matte_var2 && rd_s32(g_world.file.world + WS_MUSIC_CURRENT) != MUSIC_NONE
                    && resource_pack_exists(2)) {
                    sound_play_music(music_id(rd_s32(g_world.file.world + WS_MUSIC_CURRENT)),
                                     g_sound_music_volume);
                }
                g_world.matte = 90;
            } else {
                g_world.matte = 170;
                g_world.matte_bars = 240;
            }
        } else {
            g_world.matte = 170;
        }
    } else if (g_world.matte >= 170) {
        /* The screen is left as it was (the bars stay). */
        if (g_world.matte_once) {
            g_world.matte_once = 0;
            g_world.matte = 0;
            g_world.matte_bars = 0;
            screen_load_palette(world_scene_palette());
        } else if (g_world.encounter) {
            g_world.matte = 0;
            cursor_show();
        }
    } else {
        g_world.matte_bars = 172 - g_world.matte;
        g_world.matte += 4;
        scene_rgb(main);
        matte_palette(g_world.matte_grey, main, g_world.matte - 90, 80);
    }
}

/* The game clock: the caller's ticks plus an offset, so that a loaded
 * game goes on from the time in its file (Savegame_loadData's
 * Sound_resetSoundTimerThread). Kept across scenes. */
static u32 s_clock_offset;
static u32 s_clock_saved, s_clock_next;
static int s_clock_resync;
static u32 s_clock_now;

u32 world_clock(void)
{
    return s_clock_now;
}

u32 world_next_frame(void)
{
    return s_clock_resync ? s_clock_next : g_world.next_frame;
}

void world_set_clock(u32 tick, u32 next_frame)
{
    s_clock_saved = tick;
    s_clock_next = next_frame;
    s_clock_now = tick;
    s_clock_resync = 1;
}

void world_update(u32 tick)
{
    if (s_clock_resync) {
        s_clock_offset = s_clock_saved - tick;
        s_clock_resync = 0;
        g_world.next_frame = s_clock_next;
    }
    tick += s_clock_offset;
    s_clock_now = tick;
    if (g_world.frames == 0 && g_world.next_frame == 0) {
        g_world.next_frame = tick;
    }
    /* At most a second of frames at once, after a pause. */
    if (tick - g_world.next_frame > 1000u && (s32)(tick - g_world.next_frame) > 0) {
        g_world.next_frame = tick - 1000u;
    }
    while ((s32)(tick - g_world.next_frame) >= 0 && g_world.next_scene == 0) {
        g_world.tick = g_world.next_frame;
        sound_clock(g_world.tick);
        if (puzzle_current() >= 0) {
            /* The puzzle's handler in place of the scene's. */
            puzzle_frame();
        } else {
            encounter_scene_frame();
            update_frame();
            if (g_world.encounter) {
                encounter_frame();
            }
        }
        speech_update();
        if (g_world.matte > 0) {
            world_matte_step();
        }
        g_world.frames++;
        g_world.next_frame += WORLD_FRAME_MS;
    }
}

/* sntrm.exe 0x407930 Scene_world_getObjectIndexById */
int world_object_index(int id)
{
    int i;

    for (i = scene_object_count(&g_world.file) - 1; i >= 0; i--) {
        if (rd_s32(scene_object(&g_world.file, i) + OBJ_ID) == id) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x407970 Scene_world_getActionAreaIndexById */
int world_action_index(int id)
{
    int i;

    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        if (rd_s32(scene_action(&g_world.file, i) + ACTION_ID) == id) {
            return i;
        }
    }
    return -1;
}

u8 *world_object_by_id(int id)
{
    static u8 scratch[OBJECT_RECORD_SIZE];
    int i = world_object_index(id);

    if (i < 0) {
        memset(scratch, 0, sizeof scratch);
        return scratch;
    }
    return scene_object(&g_world.file, i);
}

/* sntrm.exe 0x407C50 Object_checkFlags */
int world_object_playing(int id)
{
    u32 f = rd_u32(world_object_by_id(id) + OBJ_FLAGS);

    return (f & 1) && (f & (OBJECT_ONCE | OBJECT_ONCE_BACK));
}

/* sntrm.exe 0x407BF0 Object_setNextFrame */
void world_object_start(int id, u32 flags)
{
    u8 *o = world_object_by_id(id);
    u32 f = flags | 1 | rd_u32(o + OBJ_FLAGS);

    wr_u32(o + OBJ_FLAGS, f);
    wr_s32(o + OBJ_FRAME, f & OBJECT_ONCE_BACK ? rd_s32(o + OBJ_FRAME_COUNT) - 1 : 0);
}

/* sntrm.exe 0x407900 Object_disable */
void world_object_disable(int id)
{
    u8 *o = world_object_by_id(id);

    wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~1u);
}

/* sntrm.exe 0x405140 Scene_changePlayer: 666 puts in chapter 2's other
 * cursors, fonts and shade tables, 667 brings the scene's back, 668
 * starts chapter 2's fight. Chapter 9's player switch is not written. */
void world_change_player(int index)
{
    /* g_cursorResources and the g_scene_font* globals: the scene's own
     * set, kept while 666 puts in another (chapter 2's creature). */
    static u32 saved[11 + 6];
    static const u32 fields[6] = { WS_FONT1, WS_FONT2, WS_FONT3, WS_ENCOUNTER_ARROWS,
                                   WS_ENCOUNTER_ARROWS + 4, WS_ENCOUNTER_FRAME };
    u8 *ws = g_world.file.world;
    int k;

    if (index == 666) {
        resource_id tables[3];

        for (k = 0; k < 11; k++) {
            saved[k] = rd_u32(ws + WS_CURSORS + 4 * (u32)k);
        }
        for (k = 0; k < 6; k++) {
            saved[11 + k] = rd_u32(ws + fields[k]);
        }
        for (k = 0; k < 3; k++) {
            tables[k] = rd_u32(ws + WS_RESOURCES + 4 * (u32)(50 - k));
        }
        screen_setup_trans_tables(3, tables);
        /* Cursors from the scene's graphics 20 .. 30. */
        for (k = 0; k < 11; k++) {
            wr_u32(ws + WS_CURSORS + 4 * (u32)k, rd_u32(ws + WS_RESOURCES + 4 * (u32)(20 + k)));
        }
        wr_u32(ws + WS_FONT2, rd_u32(ws + WS_RESOURCES + 4 * 37));
        wr_u32(ws + WS_FONT1, rd_u32(ws + WS_RESOURCES + 4 * 35));
        wr_u32(ws + WS_FONT3, rd_u32(ws + WS_RESOURCES + 4 * 36));
        wr_u32(ws + WS_ENCOUNTER_ARROWS + 4, rd_u32(ws + WS_RESOURCES + 4 * 34));
        wr_u32(ws + WS_ENCOUNTER_ARROWS, rd_u32(ws + WS_RESOURCES + 4 * 33));
        wr_u32(ws + WS_ENCOUNTER_FRAME, rd_u32(ws + WS_RESOURCES + 4 * 32));
        return;
    }
    if (index == 667) {
        resource_id tables[3];

        for (k = 0; k < 3; k++) {
            tables[k] = rd_u32(ws + WS_SHADE_TABLES + 4 * (u32)k);
        }
        screen_setup_trans_tables(3, tables);
        for (k = 0; k < 11; k++) {
            wr_u32(ws + WS_CURSORS + 4 * (u32)k, saved[k]);
        }
        for (k = 0; k < 6; k++) {
            wr_u32(ws + fields[k], saved[11 + k]);
        }
        {
            resource_id c = rd_u32(ws + WS_CURSORS + 4 * CURSOR_SLOT_LOOK);

            cursor_set(c, 0, graphic_frame_count(rd_u32(ws + WS_ENCOUNTER_FRAME)), 0, CURSOR_ANIM_NONE);
        }
        return;
    }
    if (index == 668) {
        /* Chapter 2's fight starts: the big one at its place, no blows. */
        actor_set_position(11, 2300, 100, 0, 0);
        chapter2_fight_start();
        cursor_show();
        game_global_flag1_set(0);
        return;
    }
    if (rd_u32(ws + WS_CHAPTER) == 9) {
        chapter9_take_place(index);
        return;
    }
    g_world.player = index;
}

/* The angle tables at 0x4454D8, 0x4455D8 and 0x4456D8: 256 bytes each,
 * the rounded degrees of atan(i / 256), atan(i / 16) and atan(i), as a
 * script that compared them with the binary found (all 768 equal). */
static signed char angle_table[3][256];

static void make_angle_tables(void)
{
    static const double scale[3] = { 1.0 / 256.0, 1.0 / 16.0, 1.0 };
    int t, i;

    for (t = 0; t < 3; t++) {
        for (i = 0; i < 256; i++) {
            angle_table[t][i] = (signed char)floor(atan(i * scale[t]) * 180.0 / 3.14159265358979323846 + 0.5);
        }
    }
}

/* sntrm.exe 0x410690 Actor_direction */
int world_direction(int x1, int y1, int x2, int y2)
{
    s32 dx = (s32)((u32)x2 << 16) - (s32)((u32)x1 << 16);
    s32 dy = (s32)((u32)y1 << 16) - (s32)((u32)y2 << 16);
    int quadrant = 0, angle;

    if (angle_table[1][1] == 0) {
        make_angle_tables();
    }
    if (dx < 0) {
        quadrant = 2;
        dx = -dx;
    }
    if (dy < 0) {
        quadrant |= 1;
        dy = -dy;
    }
    if (dx == 0) {
        angle = 90;
    } else {
        /* Unsigned, as the original divides (div): dy << 8 drops its top
         * bits for a rise of 128 or more, but never turns negative. */
        u32 index = ((u32)dy << 8) / (u32)dx;

        if (index < 256) {
            angle = angle_table[0][index];
        } else if (index < 4096) {
            angle = angle_table[1][index >> 4];
        } else if (index < 65536) {
            angle = angle_table[2][index >> 8];
        } else {
            angle = 90;
        }
    }
    switch (quadrant) {
    case 1: angle = 360 - angle; break;
    case 2: angle = 180 - angle; break;
    case 3: angle += 180; break;
    default: break;
    }
    if (angle >= 360) {
        angle -= 360;
    }
    if (angle >= 157 && angle < 202) return 2;
    if (angle >= 112 && angle < 157) return 1;
    if (angle >= 67 && angle < 112) return 0;
    if (angle >= 22 && angle < 67) return 7;
    if ((angle >= 0 && angle < 22) || (angle >= 337 && angle <= 359)) return 6;
    if (angle >= 292 && angle < 337) return 5;
    if (angle >= 247 && angle < 292) return 4;
    return 3;
}

/* sntrm.exe 0x4087A0 Actor_faceTarget */
void world_face(int actor, int param, int from)
{
    const u8 *a;
    int x, y;

    if (actor == -1) {
        actor = g_world.player;
    }
    if (from == 0) {
        struct graphic_frame f;
        int i = world_object_index(param);
        const u8 *o;

        if (i == -1) {
            return;
        }
        o = scene_object(&g_world.file, i);
        if (!graphic_frame(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), &f)) {
            return;
        }
        x = f.width / 2 + rd_s32(o + OBJ_X);
        y = f.height / 2 + rd_s32(o + OBJ_Y);
    } else if (from == 1) {
        int i = world_action_index(param);
        const u8 *poly;
        int l, t, r, b;

        if (i == -1) {
            return;
        }
        poly = scene_polygon(&g_world.file, rd_s32(scene_action(&g_world.file, i) + ACTION_POLYGON));
        l = rd_s32(poly + POLYGON_RECT);
        t = rd_s32(poly + POLYGON_RECT + 4);
        r = rd_s32(poly + POLYGON_RECT + 8);
        b = rd_s32(poly + POLYGON_RECT + 12);
        x = l + (r - l) / 2;
        y = t + (b - t) / 2;
    } else if (from == 2) {
        a = scene_actor(&g_world.file, param);
        x = rd_s32(a + ACTOR_X2) + rd_s32(a + ACTOR_X1);
        y = rd_s32(a + ACTOR_Y2) + rd_s32(a + ACTOR_Y1);
    } else {
        x = y = param;
    }
    a = scene_actor(&g_world.file, actor);
    actor_update_from_direction(actor, world_direction(rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2),
                                                       rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2), x, y));
}

int world_in_scene_rect(int x, int y)
{
    int k = (int)scene_world_u32(&g_world.file, WS_SCENE_RECT);
    const u8 *r;

    if (k < 0 || k >= 6) {
        return 0;
    }
    r = g_world.file.world + WS_SCENE_RECTS + 16 * k;
    return x <= rd_s32(r + 8) && x >= rd_s32(r) && y >= rd_s32(r + 4) && y <= rd_s32(r + 12);
}

int world_find_action_area(int type, int x, int y)
{
    int i;

    if (type != 1 && type != 2) {
        return type - 2;
    }
    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly;
        int k, ok = 1;

        if (type == 1 && !(rd_u32(a + ACTION_FLAGS) & 1)) {
            continue;
        }
        /* Type 1 stops at the first empty flag; type 2 skips them. */
        for (k = 0; k < 10 && ok; k++) {
            s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

            if (flag == 0) {
                if (type == 1) {
                    break;
                }
                continue;
            }
            ok = flag > 0 ? game_flag_get(flag) : !game_flag_get(-flag);
        }
        poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
        if (ok && poly != NULL && polygon_contains(poly, x, y)) {
            return i;
        }
    }
    return -1;
}

int world_random_action_by_id(int id)
{
    int found[5], count = 0, i;

    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        if (rd_s32(scene_action(&g_world.file, i) + ACTION_ID) == id && count < 5) {
            found[count++] = i;
        }
    }
    return count != 0 ? found[game_rand() % count] : -1;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */

/* sntrm.exe 0x40AC60 Object_isOnScreen with 0x40AD10 Object_isVisible.
 * The original tests against a 640 x 480 view; here what the view shows
 * (world_visible_width). */
static int object_on_screen(const u8 *o)
{
    int x = rd_s32(o + OBJ_X), y = rd_s32(o + OBJ_Y);
    int left = rd_s32(o + OBJ_RECT) + x, top = rd_s32(o + OBJ_RECT + 4) + y;
    int right = rd_s32(o + OBJ_RECT + 8) + x, bottom = rd_s32(o + OBJ_RECT + 12) + y;
    int cx = world_camera_x(), cy = world_camera_y();
    s32 flags[OBJECT_FLAG_COUNT];
    int i;

    for (i = 0; i < OBJECT_FLAG_COUNT; i++) {
        flags[i] = rd_s32(o + OBJ_GAME_FLAGS + 4 * i);
    }
    if (!(rd_u32(o + OBJ_FLAGS) & OBJECT_VISIBLE) || !game_flags_match(flags, OBJECT_FLAG_COUNT)) {
        return 0;
    }
    /* Utils_IntersectRect: a non empty intersection. */
    return SAN_MAX(left, cx) < SAN_MIN(right, cx + world_visible_width())
           && SAN_MAX(top, cy) < SAN_MIN(bottom, cy + g_screen.height);
}

/* View coordinates of background point (x, y): Object_adjustCoordinates
 * (0x40AC10) and Actor_adjustCoordinates (0x40A1B0). */
static int view_x(int x)
{
    return x - world_camera_x() + g_world.view_x;
}

static int view_y(int y)
{
    return y - world_camera_y() + g_world.view_y;
}

/* sntrm.exe 0x40E1A0 Object_draw */
static void draw_objects(void)
{
    int i, n = scene_object_count(&g_world.file);

    for (i = 0; i < n; i++) {
        const u8 *o = scene_object(&g_world.file, i);
        u32 flags = rd_u32(o + OBJ_FLAGS);
        int x, y, trans;

        if ((flags & OBJECT_MASKS_ACTORS) || (flags & OBJECT_HIDDEN) || !object_on_screen(o)) {
            continue;
        }
        x = view_x(rd_s32(o + OBJ_X));
        y = view_y(rd_s32(o + OBJ_Y));
        trans = rd_s32(o + OBJ_TRANSPARENCY);
        if (trans <= 0 || trans >= 4) {
            screen_queue_add(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                             (flags >> 11) & SCREEN_FLAG_MIRROR, trans - 3,
                             rd_s32(o + OBJ_PRIORITY));
        } else {
            /* Drawn at once, before the queue, as in the original. */
            screen_draw_crossfade(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                                  rd_u32(g_world.file.world + WS_BACKGROUND),
                                  world_camera_x() - g_world.view_x,
                                  world_camera_y() - g_world.view_y, 0, trans - 1);
        }
    }
}

/* sntrm.exe 0x40A140 Actor_getGraphicsFlags. The original never mirrors
 * one actor of the last chapter, matched by name; that waits for the
 * chapter code. */
static u32 actor_graphic_flags(const u8 *a)
{
    return rd_s32(a + ACTOR_DIRECTION) < 5 ? 0 : SCREEN_FLAG_MIRROR;
}

/* ------------------------------------------------------------------ */
/* Who is in front of whom                                             */

/* sntrm.exe 0x437690 qsort, the MSVC run time's: quicksort on the
 * middle element, a selection sort ("shortsort") for 8 elements or
 * fewer. Equal keys must land where they land in the original. */
static void msvc_sort(int *v, int n, int (*compare)(int, int))
{
    int lo_stack[32], hi_stack[32], sp = 0, lo = 0, hi = n - 1, t;

    if (n < 2) {
        return;
    }
    for (;;) {
        int size = hi - lo + 1;

        if (size <= 8) {
            int h = hi;

            while (h > lo) {
                int max = lo, p;

                for (p = lo + 1; p <= h; p++) {
                    if (compare(v[p], v[max]) > 0) {
                        max = p;
                    }
                }
                t = v[max]; v[max] = v[h]; v[h] = t;
                h--;
            }
        } else {
            int mid = lo + size / 2, low = lo, high = hi + 1;

            t = v[mid]; v[mid] = v[lo]; v[lo] = t;
            for (;;) {
                do {
                    low++;
                } while (low <= hi && compare(v[low], v[lo]) <= 0);
                do {
                    high--;
                } while (high > lo && compare(v[high], v[lo]) >= 0);
                if (high < low) {
                    break;
                }
                t = v[low]; v[low] = v[high]; v[high] = t;
            }
            t = v[lo]; v[lo] = v[high]; v[high] = t;
            if (high - lo > hi - low) {
                if (lo + 1 < high) {
                    lo_stack[sp] = lo;
                    hi_stack[sp++] = high - 1;
                }
                if (low < hi) {
                    lo = low;
                    continue;
                }
            } else {
                if (low < hi) {
                    lo_stack[sp] = low;
                    hi_stack[sp++] = hi;
                }
                if (lo + 1 < high) {
                    hi = high - 1;
                    continue;
                }
            }
        }
        if (--sp < 0) {
            return;
        }
        lo = lo_stack[sp];
        hi = hi_stack[sp];
    }
}

static int act(int index, int field)
{
    return rd_s32(scene_actor(&g_world.file, index) + field);
}

static void act_set(int index, int field, int value)
{
    wr_s32(scene_actor(&g_world.file, index) + field, value);
}

/* sntrm.exe 0x40A370 Scene_sortCompareCharacterUpdateItem: by the feet. */
static int compare_feet(int a, int b)
{
    return act(a, ACTOR_Y1) + act(a, ACTOR_Y2) - act(b, ACTOR_Y2) - act(b, ACTOR_Y1);
}

/* sntrm.exe 0x406970 Scene_rectIntersect */
int world_rects_meet(int x, int y, int x1, int y1, int x2, int y2, int x3, int y3)
{
    return y1 >= y2 && y <= y3 && x <= x3 && x1 >= x2;
}

/* sntrm.exe 0x42FDE0 Scene_pointIntersectsRect: whether the point is
 * below the line from (l, t) to (r, b); an empty line holds everything.
 * The original divides by zero on a vertical line; that never happens in
 * the data. */
static int below_line(int x, int y, int l, int t, int r, int b)
{
    if (!(l || t || r || b)) {
        return 1;
    }
    if (r == l) {
        return 0;
    }
    return y > t + (b - t) * (x - l) / (r - l);
}

static int s_update[64];    /* updateList (0x451988): actor indices */

/* sntrm.exe 0x40A300 Scene_buildUpdateList: the visible actors, from
 * the farthest back. */
static int build_update_list(void)
{
    int i, n = 0;

    for (i = 0; i < scene_actor_count(&g_world.file) && n < 64; i++) {
        if (act(i, ACTOR_FLAGS) & ACTOR_VISIBLE) {
            s_update[n++] = i;
        }
    }
    msvc_sort(s_update, n, compare_feet);
    return n;
}

/* sntrm.exe 0x40A3C0 Scene_processUpdateList: each actor's draw priority
 * against the objects it overlaps (a mask, a line or a polygon says
 * whether it is behind), then against the other actors. Objects with
 * OBJECT_ONLY_IN_FRONT show only once an actor has been behind them. */
static void process_update_list(int count)
{
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    int masked = 0;     /* v74: kept from one object to the next */
    int k, i, j;

    for (k = 0; k < count; k++) {
        int a = s_update[k], prio = act(a, ACTOR_PRIORITY), kind;
        int x1, y1, fx, fy, right, bottom;

        if (prio < 0) {
            act_set(a, ACTOR_PRIORITY, abs(prio));
            continue;
        }
        act_set(a, ACTOR_PRIORITY, 3);
        kind = act(a, ACTOR_KIND);
        if (kind == 1 || kind == 4) {
            act_set(a, ACTOR_PRIORITY, 1);
            continue;
        }
        act_set(a, ACTOR_FIELD_938, 1);
        act_set(a, ACTOR_BEHIND_SET, 0);
        x1 = act(a, ACTOR_X1);
        y1 = act(a, ACTOR_Y1);
        fx = x1 + act(a, ACTOR_X2);
        fy = y1 + act(a, ACTOR_Y2);
        bottom = act(a, ACTOR_RECT + 12) + y1 + 4;
        right = x1 + act(a, ACTOR_RECT + 8);
        if (chapter == 11 && a != g_world.player) {
            bottom += 20;
        }

        for (i = 0; i < scene_object_count(&g_world.file); i++) {
            u8 *o = scene_object(&g_world.file, i);
            int ox = rd_s32(o + OBJ_X), oy = rd_s32(o + OBJ_Y), oprio = rd_s32(o + OBJ_PRIORITY);
            u32 f;

            if (!object_on_screen(o)) {
                continue;
            }
            f = rd_u32(o + OBJ_FLAGS);
            if (!world_rects_meet(ox, oy, ox + rd_s32(o + OBJ_RECT + 8), oy + rd_s32(o + OBJ_RECT + 12), x1, y1,
                            right, bottom)) {
                if ((f & OBJECT_ONLY_IN_FRONT) && !(f & OBJECT_IN_FRONT)) {
                    wr_u32(o + OBJ_FLAGS, f | OBJECT_HIDDEN);
                }
                continue;
            }
            if (f & OBJECT_MASK_BY_LINE) {
                masked = !below_line(fx, fy, rd_s32(o + OBJ_MASK_LINE), rd_s32(o + OBJ_MASK_LINE + 4),
                                     rd_s32(o + OBJ_MASK_LINE + 8), rd_s32(o + OBJ_MASK_LINE + 12));
            } else if (f & OBJECT_MASK_BY_POLYGON) {
                const u8 *poly = scene_polygon(&g_world.file, rd_s32(o + OBJ_MASK_POLYGON));

                masked = poly != NULL && polygon_contains(poly, fx, fy);
            }
            if ((f & OBJECT_IN_FRONT) || masked) {
                if (f & OBJECT_ONLY_IN_FRONT) {
                    f = (f & ~(u32)OBJECT_HIDDEN) | OBJECT_IN_FRONT;
                    wr_u32(o + OBJ_FLAGS, f);
                }
            } else if (f & OBJECT_ONLY_IN_FRONT) {
                f |= OBJECT_HIDDEN;
                wr_u32(o + OBJ_FLAGS, f);
            }

            if (f & OBJECT_MASKS_ACTORS) {
                if (masked) {
                    if (act(a, ACTOR_FLAGS) & ACTOR_MASKED) {
                        san_log("Assigning mask to masked character!\n");
                    } else {
                        act_set(a, ACTOR_MASK_OBJECT, i);
                        act_set(a, ACTOR_FLAGS, act(a, ACTOR_FLAGS) | ACTOR_MASKED);
                    }
                }
            } else if (masked) {
                if (act(a, ACTOR_PRIORITY) < oprio) {
                    act_set(a, ACTOR_BEHIND_SET, 1);
                    act_set(a, ACTOR_PRIORITY, oprio + 3);
                    for (j = 0; j < k; j++) {
                        int b = s_update[j];

                        if ((chapter != 2 || act(b, ACTOR_KIND) != 1)
                            && act(b, ACTOR_PRIORITY) == act(a, ACTOR_PRIORITY)) {
                            act_set(a, ACTOR_PRIORITY, act(a, ACTOR_PRIORITY) - 1);
                        }
                    }
                }
            } else if (act(a, ACTOR_PRIORITY) > oprio || act(a, ACTOR_PRIORITY) == 1) {
                act_set(a, ACTOR_BEHIND_SET, 1);
                act_set(a, ACTOR_PRIORITY, oprio - 1);
                /* The original takes the rect of actors 0, 1 ... and the
                 * priority of the list's actors in the same steps. */
                for (j = 0; j < k; j++) {
                    int b = s_update[j], bk = act(b, ACTOR_KIND);
                    int rx = act(j, ACTOR_X1), ry = act(j, ACTOR_Y1);

                    if (bk != 1 && bk != 4
                        && world_rects_meet(rx, ry, rx + act(j, ACTOR_RECT + 8), ry + act(j, ACTOR_RECT + 12), x1,
                                      y1, right, bottom)
                        && act(b, ACTOR_PRIORITY) == act(a, ACTOR_PRIORITY)) {
                        act_set(a, ACTOR_PRIORITY, act(a, ACTOR_PRIORITY) - 1);
                    }
                }
            }
        }

        /* The other actors, by index; the original stops at `count`. */
        for (j = 0; j < count; j++) {
            int bk = act(j, ACTOR_KIND), bx, by, bfeet;

            if (!(act(j, ACTOR_FLAGS) & ACTOR_VISIBLE) || bk == 1 || bk == 4 || j == a) {
                continue;
            }
            bx = act(j, ACTOR_X1);
            by = act(j, ACTOR_Y1);
            if (!world_rects_meet(bx, by, bx + act(j, ACTOR_RECT + 8), by + act(j, ACTOR_RECT + 12), x1, y1, right,
                            bottom)) {
                continue;
            }
            bfeet = by + act(j, ACTOR_Y2);
            if (bfeet > fy && act(a, ACTOR_PRIORITY) <= act(j, ACTOR_PRIORITY)) {
                if (act(a, ACTOR_BEHIND_SET) || act(j, ACTOR_BEHIND_SET)) {
                    if (!act(j, ACTOR_BEHIND_SET)) {
                        act_set(j, ACTOR_PRIORITY, act(a, ACTOR_PRIORITY) - 1);
                    }
                } else {
                    act_set(a, ACTOR_PRIORITY, act(j, ACTOR_PRIORITY) + 1);
                }
            }
            if (bfeet < fy && act(a, ACTOR_PRIORITY) >= act(j, ACTOR_PRIORITY)) {
                if (act(a, ACTOR_BEHIND_SET) || act(j, ACTOR_BEHIND_SET)) {
                    if (!act(j, ACTOR_BEHIND_SET)) {
                        act_set(j, ACTOR_PRIORITY, act(a, ACTOR_PRIORITY) + 1);
                    }
                } else {
                    act_set(a, ACTOR_PRIORITY, act(j, ACTOR_PRIORITY) - 1);
                }
            }
        }
        if (act(a, ACTOR_HAS_REFLECTION)) {
            act_set(act(a, ACTOR_REFLECTED_BY), ACTOR_PRIORITY, -act(a, ACTOR_PRIORITY));
        }
    }

    /* From the front: an actor overlapping one nearer the front, with no
     * higher priority, goes behind it. */
    for (k = count - 1; k > 0; k--) {
        int a = s_update[k], kind = act(a, ACTOR_KIND);
        int x1, y1;

        if (!(act(a, ACTOR_FLAGS) & ACTOR_VISIBLE) || kind == 1 || kind == 4) {
            continue;
        }
        x1 = act(a, ACTOR_X1);
        y1 = act(a, ACTOR_Y1);
        for (j = k - 1; j >= 0; j--) {
            int b = s_update[j], bk = act(b, ACTOR_KIND);

            if (bk == 1 || bk == 4 || act(b, ACTOR_PRIORITY) > act(a, ACTOR_PRIORITY)) {
                continue;
            }
            if (world_rects_meet(x1, y1, x1 + act(a, ACTOR_RECT + 8), y1 + act(a, ACTOR_RECT + 12),
                           act(b, ACTOR_X1), act(b, ACTOR_Y1), act(b, ACTOR_X1) + act(b, ACTOR_RECT + 8),
                           act(b, ACTOR_Y1) + act(b, ACTOR_RECT + 12))) {
                act_set(b, ACTOR_PRIORITY, act(a, ACTOR_PRIORITY) + 1);
            }
        }
    }
}

/* The count shown on an item (the player's numberFlag01,
 * numberString01 and its place): set while the items are out, drawn
 * over the scene. */
static struct {
    int on, x, y, width;
    char text[12];
} s_count;

/* sntrm.exe 0x40E050 Actor_draw. The original clears the masked flag after
 * drawing; the scene update sets it again each frame. */
static void draw_actors(void)
{
    int i, n = scene_actor_count(&g_world.file);

    for (i = 0; i < n; i++) {
        u8 *a = scene_actor(&g_world.file, i);
        u32 flags = rd_u32(a + ACTOR_FLAGS);
        int frame = rd_s32(a + ACTOR_FRAME), count = rd_s32(a + ACTOR_FRAME_COUNT);
        int x, y;

        if (!(flags & ACTOR_VISIBLE)) {
            continue;
        }
        x = view_x(rd_s32(a + ACTOR_X1)) + rd_s32(a + ACTOR_X);
        y = view_y(rd_s32(a + ACTOR_Y1)) + rd_s32(a + ACTOR_Y);
        if (frame >= count) {
            frame = 2 * count - frame - 1;
        }
        if (flags & ACTOR_MASKED) {
            const u8 *o = scene_object(&g_world.file, rd_s32(a + ACTOR_MASK_OBJECT));

            screen_queue_add_masked(rd_u32(a + ACTOR_RESOURCE), frame, x, y,
                                    rd_u32(o + OBJ_RESOURCE), view_x(rd_s32(o + OBJ_X)),
                                    view_y(rd_s32(o + OBJ_Y)), actor_graphic_flags(a),
                                    rd_s32(a + ACTOR_PRIORITY));
            wr_u32(a + ACTOR_FLAGS, flags & ~(u32)ACTOR_MASKED);
        } else {
            screen_queue_add(rd_u32(a + ACTOR_RESOURCE), frame, x, y, actor_graphic_flags(a),
                             rd_s32(a + ACTOR_TRANSPARENCY), rd_s32(a + ACTOR_PRIORITY));
        }
    }
}

static void draw_items(void);

#define RAIN_TILE text_own(0x8001003Au)

/* sntrm.exe 0x40AD80 Scene_drawRain: tile RAIN_TILE, 64 x 64, over
 * the view at (x, y), w x h, moving with an eighth of the camera; a
 * frame further each call. The original covers 704 x 512 from the
 * screen's corner; here the whole view, clipped to it. */
void world_draw_rain(int x, int y, int w, int h)
{
    static int frame;
    resource_id id = RAIN_TILE;
    int dx = x - world_camera_x() % 64 / 8, dy = y - world_camera_y() % 64 / 8, i, j, n;

    if (g_world.skip_draw) {
        return;
    }
    screen_set_clip(x, y, x + w - 1, y + h - 1);
    for (j = 0; j < h + 64; j += 64) {
        for (i = 0; i < w + 64; i += 64) {
            screen_draw(id, frame, dx + i, dy + j, 0);
        }
    }
    screen_reset_clip();
    n = graphic_frame_count(id);
    frame = n > 0 ? (frame + 1) % n : 0;
}

void world_draw(void)
{
    struct graphic_frame bg;
    int w, h, room;

    if (puzzle_current() >= 0) {
        screen_clear(0);
        puzzle_draw();
        return;
    }
    /* sntrm.exe 0x40DD30 Scene_drawScene: nothing while a script says so
     * (g_skipDrawSceneFlag, opcode 0x4F): black. */
    if (g_world.skip_draw) {
        screen_clear(0);
        return;
    }
    if (!graphic_frame(rd_u32(g_world.file.world + WS_BACKGROUND), 0, &bg)) {
        return;
    }
    /* A background smaller than the view (the last chapter is exactly
     * 640 x 480) is centred, with black or extension art around it. */
    g_world.view_x = bg.width < g_screen.width ? (g_screen.width - bg.width) / 2 : 0;
    g_world.view_y = bg.height < g_screen.height ? (g_screen.height - bg.height) / 2 : 0;
    w = SAN_MIN(bg.width, g_screen.width);
    room = room_width();
    if (room > 0 && room < w) {
        g_world.view_x = (g_screen.width - room) / 2;
        w = room;
    }
    h = SAN_MIN(bg.height, g_screen.height);
    screen_clear(0);
    screen_draw_frame_region(rd_u32(g_world.file.world + WS_BACKGROUND), 0, world_camera_x(),
                             world_camera_y(), w, h, g_world.view_x, g_world.view_y);
    if (bg.width < g_screen.width) {
        /* A background narrower than the view: its extension art. */
        extension_draw(rd_u32(g_world.file.world + WS_BACKGROUND), 0, g_world.view_x, g_world.view_y, w);
    }
    screen_queue_clear();
    process_update_list(build_update_list());
    if (rd_u32(g_world.file.world + WS_CHAPTER) == 11) {
        chapter11_priorities();
    }
    draw_objects();
    draw_actors();
    {
        int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

        if (status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10) {
            draw_items();
        } else {
            s_count.on = 0;
        }
    }
    screen_queue_draw();
    if (room > 0 && room == w) {
        /* The room's sides: nothing of the rooms beside it. */
        screen_fill_rect(0, 0, g_world.view_x, g_screen.height, 0);
        screen_fill_rect(g_world.view_x + w, 0, g_screen.width - g_world.view_x - w, g_screen.height, 0);
    }
    /* Scene_update, after Scene_drawScene: the count in font 1. */
    if (s_count.on) {
        text_load_font(rd_u32(g_world.file.world + WS_FONT1));
        text_draw_centered(view_x(s_count.x), view_y(s_count.y), s_count.width, s_count.text);
    }
    /* Scene_update's end: rain in chapter 5 while GAME_FLAG_RAIN is set. */
    if (rd_u32(g_world.file.world + WS_CHAPTER) == 5 && game_flag_get(GAME_FLAG_RAIN)) {
        world_draw_rain(g_world.view_x, g_world.view_y, w, h);
    }
    {
        const u8 *p = scene_actor(&g_world.file, g_world.player);

        speech_draw(rd_s32(p + ACTOR_Y1) - world_camera_y());
    }
    encounter_draw();
    /* Screen_drawWideScreenBars (0x407190): across the whole view, not
     * only the 640 middle. */
    {
        int bars = SAN_MAX(g_world.matte > 0 ? g_world.matte_bars : 0, g_world.script_bars), top, bottom;

        if (bars > 0) {
            /* Sized like the movie's own bars (movie_bars). */
            movie_bars(bars, &top, &bottom);
            screen_fill_rect(0, 0, g_screen.width, top, 0);
            screen_fill_rect(0, g_screen.height - bottom, g_screen.width, bottom, 0);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Hit tests                                                           */

int world_action_at(int x, int y)
{
    return world_find_action_area(2, x, y);
}

void world_outline_action(int index, u8 colour)
{
    const u8 *poly = scene_polygon(&g_world.file,
                                   rd_s32(scene_action(&g_world.file, index) + ACTION_POLYGON));
    int n, i;

    if (poly == NULL) {
        return;
    }
    n = (int)(rd_u32(poly) & 0xFFFF);
    for (i = 0; i < n; i++) {
        int j = (i + 1) % n;

        screen_draw_line(view_x(rd_s32(poly + 4 + 8 * i)), view_y(rd_s32(poly + 8 + 8 * i)),
                         view_x(rd_s32(poly + 4 + 8 * j)), view_y(rd_s32(poly + 8 + 8 * j)),
                         colour);
    }
}

/* ------------------------------------------------------------------ */
/* Sound in the scene                                                  */

int world_sound_volume(int x, int y, int attenuation, int delta)
{
    int v;

    if (attenuation == 0) {
        return -(delta * delta);
    }
    {
        int dx, dy;

        if (g_world.object_x == -1) {
            const u8 *p = scene_actor(&g_world.file, g_world.player);

            dx = x - rd_s32(p + ACTOR_X1) - rd_s32(p + ACTOR_X2);
            dy = y - rd_s32(p + ACTOR_Y1) - rd_s32(p + ACTOR_Y2);
        } else {
            dx = x - g_world.object_x;
            dy = y - g_world.object_y;
        }
        v = sound_isqrt((u32)(dx * dx + dy * dy));
    }
    v = 100 / attenuation != 0 ? v / (100 / attenuation) : delta;
    v = (v - delta) * (v - delta);
    return v <= 10000 ? -v : SOUND_SILENCE;
}

int world_sound_pan(int x, int y)
{
    int reversed = rd_s32(g_world.file.world + WS_STEREO_REVERSED) != 0;
    int v = x - world_view43_x(), side;

    (void)y;
    if (v < 0) {
        return reversed ? 10000 : -10000;
    }
    if (v >= SCREEN_BASE_WIDTH) {
        return reversed ? -10000 : 10000;
    }
    if (v > 320) {
        v -= 320;
        side = reversed ? -1 : 1;
    } else {
        v = 320 - v;
        side = reversed ? 1 : -1;
    }
    v /= 6;
    return SAN_MIN(v * v, 10000) * side;
}

/* sntrm.exe 0x409BA0 Scene_updateAmbientSounds (the "Performance"
 * setting above 3, its default) */
void world_update_ambient(void)
{
    u8 *w = g_world.file.world;
    int n = SAN_MIN(rd_s32(w + WS_AMBIENT_COUNT), AMBIENT_MAX), i, k;

    for (i = 0; i < n; i++) {
        const u8 *a = w + WS_AMBIENT + AMBIENT_RECORD_SIZE * i;
        resource_id id = rd_u32(a + AMBIENT_RESOURCE);
        int positional = rd_s32(a + AMBIENT_POSITIONAL) != 0;
        int x = rd_s32(a + AMBIENT_X), y = rd_s32(a + AMBIENT_Y);
        int delta = rd_s32(a + AMBIENT_DELTA), attenuation = rd_s32(a + AMBIENT_ATTENUATION);
        s32 flags[6];
        int flag = a[AMBIENT_FLAGS], volume, pan;

        for (k = 0; k < 6; k++) {
            flags[k] = rd_s32(a + AMBIENT_GAME_FLAGS + 4 * k);
        }
        if (!game_flags_match(flags, 6)) {
            if (sound_is_playing(id)) {
                sound_stop(id);
            }
            continue;
        }
        if (sound_is_playing(id)) {
            if (positional) {
                volume = g_sound_ambient_volume + world_sound_volume(x, y, attenuation, delta);
                sound_set_volume(id, SAN_MIN(SAN_MAX(volume, SOUND_SILENCE), 0));
            }
            continue;
        }
        pan = positional ? world_sound_pan(x, y) : 0;
        volume = g_sound_ambient_volume
                 + (positional ? world_sound_volume(x, y, attenuation, delta) : -(delta * delta));
        if (flag & AMBIENT_LOOP) {
            sound_play(id, 1, volume, pan);
        } else if (flag & AMBIENT_RANDOM) {
            if (game_rand() % 10000 < 10) {
                if (positional) {
                    sound_play(id, 0, volume, pan);
                } else {
                    int step = game_rand() % 500;
                    int v = step * (game_rand() % 100 >= 50 ? -1 : 1) + volume;

                    v = SAN_MIN(SAN_MAX(v, SOUND_SILENCE), 0);
                    sound_play(id, 0, v, game_rand() % 20001 - 10000);
                }
            }
        } else if (flag & AMBIENT_TIMED) {
            if (g_world.ambient_next[i] < g_world.tick) {
                int delay = rd_s32(a + AMBIENT_DELAY);

                g_world.ambient_next[i] = delay >= 0 ? g_world.tick + 60000u * (u32)delay
                                                     : g_world.tick + 1000u * (u32)-delay;
                sound_play(id, 0, volume, pan);
            }
        } else if ((flag & AMBIENT_ONCE) && !g_world.ambient_done[i]) {
            sound_play(id, 0, volume, pan);
            g_world.ambient_done[i] = 1;
        }
    }
}

static resource_id music_id(int entry)
{
    return RESOURCE_ID(2, entry) | RESOURCE_HIGH_BIT;
}

void world_change_music(int music, int how)
{
    u8 *w = g_world.file.world;

    if (music != rd_s32(w + WS_MUSIC_CURRENT)) {
        wr_s32(w + WS_MUSIC_NEXT, music);
        wr_s32(w + WS_MUSIC_NEXT_STATUS, how);
        wr_s32(w + WS_MUSIC_CHANGE, 1);
    }
}

static void music_done(u8 *w)
{
    wr_s32(w + WS_MUSIC_NEXT, MUSIC_NONE);
    wr_s32(w + WS_MUSIC_NEXT_STATUS, 0);
    wr_s32(w + WS_MUSIC_CHANGE, 0);
}

/* sntrm.exe 0x409EF0 Scene_updateMusic: a change, at once or as a fade
 * out to -2500 and in again, 150 a frame. */
static void update_music(void)
{
    u8 *w = g_world.file.world;
    int next = rd_s32(w + WS_MUSIC_NEXT), have = resource_pack_exists(2);

    if (rd_s32(w + WS_MUSIC_CHANGE) == 0) {
        return;
    }
    if (rd_s32(w + WS_MUSIC_CURRENT) == MUSIC_NONE) {
        if (next == MUSIC_NONE) {
            wr_s32(w + WS_MUSIC_CHANGE, 0);
        } else if (rd_s32(w + WS_MUSIC_NEXT_STATUS) == 1) {
            wr_s32(w + WS_MUSIC_CURRENT, next);
            w[WS_MUSIC_STATUS] = 1;
            if (have) {
                sound_play_music(music_id(next), g_sound_music_volume);
            }
            music_done(w);
        } else if (rd_s32(w + WS_MUSIC_NEXT_STATUS) == 2) {
            g_world.music_volume = SOUND_SILENCE;
            sound_set_music_volume(SOUND_SILENCE);
            wr_s32(w + WS_MUSIC_CURRENT, next);
            w[WS_MUSIC_STATUS] = 8;
            if (have) {
                sound_play_music(music_id(next), SOUND_SILENCE);
            }
        }
        return;
    }
    switch (w[WS_MUSIC_STATUS]) {
    case 1:
        if (next == MUSIC_NONE) {
            wr_s32(w + WS_MUSIC_CURRENT, MUSIC_NONE);
            w[WS_MUSIC_STATUS] = 0;
            sound_play_music(0, 0);
        } else {
            wr_s32(w + WS_MUSIC_CURRENT, next);
            w[WS_MUSIC_STATUS] = (u8)rd_s32(w + WS_MUSIC_NEXT_STATUS);
            if (have) {
                sound_play_music(music_id(next), g_sound_music_volume);
            }
        }
        music_done(w);
        break;
    case 2:
        g_world.music_volume = sound_music_volume();
        w[WS_MUSIC_STATUS] = 4;
        break;
    case 4:
        g_world.music_volume -= 150;
        if (g_world.music_volume > -2500) {
            sound_set_music_volume(g_world.music_volume);
            break;
        }
        g_world.music_volume = SOUND_SILENCE;
        if (next == MUSIC_NONE) {
            wr_s32(w + WS_MUSIC_CURRENT, MUSIC_NONE);
            w[WS_MUSIC_STATUS] = 0;
            sound_play_music(0, 0);
            music_done(w);
            break;
        }
        w[WS_MUSIC_STATUS] = 8;
        sound_play_music(0, 0);
        wr_s32(w + WS_MUSIC_CURRENT, next);
        g_world.music_volume = -2500;
        if (have) {
            sound_play_music(music_id(next), -2500);
        }
        break;
    case 8:
        g_world.music_volume += 150;
        if (g_world.music_volume >= g_sound_music_volume) {
            sound_set_music_volume(g_sound_music_volume);
            w[WS_MUSIC_STATUS] = (u8)rd_s32(w + WS_MUSIC_NEXT_STATUS);
            music_done(w);
        } else {
            sound_set_music_volume(g_world.music_volume);
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* The inventory                                                       */

/* sntrm.exe 0x41BAD0 Game_initSinCosTables(8, 80.0, 40, 40): for 1 .. 8
 * items, item i at 90 + i * (360 / n) degrees on a circle of 80 pixels,
 * less half the icon's size. 0x56DA40, 36 pairs. */
static int s_ring[36][2];

static void make_ring(void)
{
    int n, i, k = 0;

    for (n = 1; n <= 8; n++) {
        int angle = 90;

        for (i = 0; i < n; i++, k++) {
            double r = (double)(angle % 360) * 3.141592653589 * 0.005555555555555556;

            s_ring[k][0] = (int)(cos(r) * 80.0 - 20.0);
            s_ring[k][1] = (int)(sin(r) * 80.0 + 20.0);
            angle += 360 / n;
        }
    }
}

int world_item_count(void)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int n = 0;

    while (n < 8 && rd_s32(p + ACTOR_REACTIONS + 4 * n) != 0) {
        n++;
    }
    return n;
}

/* sntrm.exe 0x41BBB0 Game_getSinCosValues; chapter 11 always uses the
 * ring of 8, from its fourth place. */
void world_item_place(int i, int n, int *x, int *y)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int k;

    if (s_ring[0][1] == 0) {
        make_ring();
    }
    if (rd_u32(g_world.file.world + WS_CHAPTER) == 11) {
        k = 8 * 7 / 2 + 3 + i;
    } else {
        k = n * (n - 1) / 2 + i;
    }
    k = SAN_MIN(SAN_MAX(k, 0), 35);
    *x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2) + s_ring[k][0];
    *y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2) / 2 - s_ring[k][1];
}

static int item_at(int i, int n, int x, int y)
{
    int ix, iy;

    world_item_place(i, n, &ix, &iy);
    return x >= ix && x <= ix + 40 && y >= iy && y <= iy + 40;
}

/* sntrm.exe 0x426D40 Actor_updateNumbers: in chapter 4, item 2 shows
 * how many the player has. */
static void item_count(int item, int x, int y, int width, int height)
{
    if (item == 1) {
        s_count.x = x;
        s_count.y = height / 2 + y - 12;
        s_count.width = width;
        sprintf(s_count.text, "%d",
                (int)rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_COUNT_VALUE));
        s_count.on = 1;
    }
}

/* sntrm.exe 0x40DE20 Actor_updateAndDraw: the item icons, the one under
 * the pointer lit, its line said (chapter_reaction), and chapter 4's
 * count. */
static void draw_items(void)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    u8 *w = g_world.file.world;
    int n = world_item_count(), i, lit = 0;

    for (i = 0; i < n; i++) {
        int item = rd_s32(p + ACTOR_REACTIONS + 4 * i), x, y;
        resource_id id;

        if (item < 0 || item > 16) {
            continue;
        }
        world_item_place(i, n, &x, &y);
        if (g_world.pointer_x >= 0 ? item_at(i, n, g_world.pointer_x, g_world.pointer_y)
                                   : g_world.item_focus == i) {
            if (rd_s32(w + WS_ITEM_HOVER) != i + 1) {
                sound_play(SOUND_ITEM_HOVER, 0, g_sound_sfx_volume, 0);
                chapter_reaction(item - 1);
            }
            wr_s32(w + WS_ITEM_HOVER, i + 1);
            lit = 1;
            id = rd_u32(w + WS_ITEM_ICONS_LIT + 4 * (u32)item);
        } else {
            id = rd_u32(w + WS_ITEM_ICONS + 4 * (u32)item);
        }
        screen_queue_add(id, 0, view_x(x), view_y(y), 0, 0, 1);
        if (rd_u32(w + WS_CHAPTER) == 4) {
            item_count(item - 1, x, y, 40, 40);
        }
    }
    if (!lit) {
        wr_s32(w + WS_ITEM_HOVER, 0);
    }
}

/* sntrm.exe 0x40FC00 Scene_event_playerReaction: a click while the
 * items are out takes the one under the pointer into the player's hand
 * (ACTOR_FIELD_638, what a script then asks for), or nothing; the items
 * go away either way. Chapter 9's first three run scripts instead. */
static void pick_item(int x, int y)
{
    int n = world_item_count(), i;

    for (i = 0; i < n; i++) {
        if (item_at(i, n, x, y)) {
            break;
        }
    }
    world_pick_item(i < n ? i : -1);
}

void world_pick_item(int i)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int n = world_item_count();

    wr_s32(p + ACTOR_FIELD_638, 0);
    if (i >= 0 && i < n) {
        static const int chapter9[3] = { 2206, 2207, 2208 };

        sound_play(SOUND_ITEM_CHOSEN, 0, g_sound_sfx_volume, 0);
        if (rd_u32(g_world.file.world + WS_CHAPTER) == 9 && i < 3) {
            int k = world_action_index(chapter9[i]);

            if (k >= 0) {
                script_queue(rd_s32(scene_action(&g_world.file, k) + ACTION_SCRIPT), g_world.player);
            }
        } else {
            wr_s32(p + ACTOR_FIELD_638, rd_s32(p + ACTOR_REACTIONS + 4 * i));
        }
    }
    actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    sound_play(SOUND_COMMON_5, 0, g_sound_sfx_volume, 0);
}

/* sntrm.exe 0x4341E0 Scene_hitTestPixel: whether (x, y), relative to
 * the graphic's origin, lands on a non zero pixel of the frame. A
 * mirrored frame is mirrored in the graphic's widest frame, as
 * actors are drawn (the mirror axis -1). */
int world_hit_pixel(resource_id id, int frame, int x, int y, int mirrored)
{
    struct graphic_frame f;
    int left, right, column;

    if (x < 0 || y < 0 || !graphic_frame(id, frame, &f)) {
        return 0;
    }
    if (mirrored) {
        left = graphic_max_width(id) - f.x - f.width;
        right = graphic_max_width(id) - f.x;
    } else {
        left = f.x;
        right = f.x + f.width;
    }
    if (x < left || y < f.y || x >= right || y >= f.y + f.height) {
        return 0;
    }
    column = mirrored ? left + f.width - 1 - x : x - left;
    return f.pixels[(size_t)(y - f.y) * (size_t)f.width + (size_t)column] != 0;
}

static int actor_frame_shown(const u8 *a)
{
    int frame = rd_s32(a + ACTOR_FRAME), count = rd_s32(a + ACTOR_FRAME_COUNT);

    return frame >= count ? 2 * count - frame - 1 : frame;
}

static int hit_actor_pixels(const u8 *a, int x, int y)
{
    return world_hit_pixel(rd_u32(a + ACTOR_RESOURCE), actor_frame_shown(a),
                     x - rd_s32(a + ACTOR_X1) - rd_s32(a + ACTOR_X),
                     y - rd_s32(a + ACTOR_Y1) - rd_s32(a + ACTOR_Y),
                     rd_s32(a + ACTOR_DIRECTION) >= 5);
}

static int hit_object_pixels(const u8 *o, int x, int y)
{
    return world_hit_pixel(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x - rd_s32(o + OBJ_X),
                     y - rd_s32(o + OBJ_Y), rd_u32(o + OBJ_FLAGS) & OBJECT_MIRROR);
}

/* A background point on an object's current frame, the nearest to its
 * centre, where a click hits it; 0 when the frame is empty. */
int world_object_point(int index, int *out_x, int *out_y)
{
    const u8 *o = scene_object(&g_world.file, index);
    struct graphic_frame f;
    int ox = rd_s32(o + OBJ_X), oy = rd_s32(o + OBJ_Y), best = -1, x, y;

    if (!graphic_frame(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), &f)) {
        return 0;
    }
    for (y = 0; y < f.height; y += 2) {
        for (x = 0; x < f.width; x += 2) {
            int bx = ox + f.x + x, by = oy + f.y + y;
            int d = abs(x - f.width / 2) + abs(y - f.height / 2);

            if ((best < 0 || d < best) && hit_object_pixels(o, bx, by)) {
                best = d;
                *out_x = bx;
                *out_y = by;
            }
        }
    }
    return best >= 0;
}

/* sntrm.exe 0x40EAA0 Scene_hitTestObject: the last object drawn first. */
static int hit_object(int x, int y)
{
    int i;

    for (i = scene_object_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *o = scene_object(&g_world.file, i);

        if (object_on_screen(o) && rd_u32(o + OBJ_ACTION_FLAGS) != 0 && hit_object_pixels(o, x, y)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x40F010 Scene_hitTestActionArea */
static int hit_action_area(int x, int y)
{
    int i = world_find_action_area(2, x, y);

    if (i == -1 || !(rd_u32(scene_action(&g_world.file, i) + ACTION_TYPE) & 0x17)) {
        return -1;
    }
    return i;
}

/* A box around an actor's first frame, grown by `margin`. */
static int hit_actor_box(const u8 *a, resource_id id, int x, int y, int margin)
{
    struct graphic_frame f;

    x -= rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X);
    y -= rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y);
    if (!graphic_frame(id, 0, &f)) {
        return 0;
    }
    return f.x - margin < x && x < f.x + f.width + margin && f.y - margin < y
           && y < f.y + f.height + margin;
}

/* sntrm.exe 0x40EB40 Scene_hitTestActor. Chapter 11 tries actor 1 and
 * actors 10 .. 14 by a box around their first frame, chapter 8 actors
 * 1 .. 6 by a fixed box, chapter 2 the creatures and the big one (see
 * chapter2_hit_actor), then every actor by its pixels, last first. */
static int hit_actor(int x, int y)
{
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    int n = scene_actor_count(&g_world.file), i;

    if (chapter == 2) {
        int i2 = chapter2_hit_actor(x, y);

        if (i2 >= 0) {
            return i2;
        }
    }
    if (chapter == 11 && n > 14) {
        const u8 *a = scene_actor(&g_world.file, 1);

        if (actor_on_screen(1, 1) && rd_u32(a + ACTOR_ACTION_FLAGS) != 0
            && hit_actor_box(a, rd_u32(a + ACTOR_RESOURCE), x, y, 10)) {
            return 1;
        }
        for (i = 10; i < 15; i++) {
            a = scene_actor(&g_world.file, i);
            if (actor_on_screen(i, 1) && rd_u32(a + ACTOR_ACTION_FLAGS) != 0
                && hit_actor_box(a, rd_u32(a + ACTOR_RESOURCE), x, y, 10)) {
                return i;
            }
        }
    } else if (chapter == 8 && n > 6) {
        for (i = 1; i < 7; i++) {
            const u8 *a = scene_actor(&g_world.file, i);
            int dx = x - rd_s32(a + ACTOR_X1) - rd_s32(a + ACTOR_X);
            int dy = y - rd_s32(a + ACTOR_Y1) - rd_s32(a + ACTOR_Y);

            if ((rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE) && rd_u32(a + ACTOR_ACTION_FLAGS) != 0
                && dx > 300 && dx < 340 && dy > 220 && dy < 260) {
                return i;
            }
        }
    }
    for (i = n - 1; i >= 0; i--) {
        const u8 *a = scene_actor(&g_world.file, i);

        if (actor_on_screen(i, 1) && rd_u32(a + ACTOR_ACTION_FLAGS) != 0 && hit_actor_pixels(a, x, y)) {
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x40EA50 Scene_hitTest: an object, else an action area, else
 * an actor. */
int world_hit_test(int x, int y, int *type)
{
    int i = hit_object(x, y);

    *type = WORLD_HIT_OBJECT;
    if (i == -1) {
        i = hit_action_area(x, y);
        *type = WORLD_HIT_AREA;
        if (i == -1) {
            i = hit_actor(x, y);
            *type = WORLD_HIT_ACTOR;
        }
    }
    return i;
}

/* sntrm.exe 0x40E8A0 Scene_hitTestScene: what a click may use while the
 * player holds something (ACTOR_FIELD_638): only things with action flag
 * 8. Objects and actors are tried first to last; actors whether on
 * screen or not. */
static int hit_scene(int x, int y, int *type)
{
    int i = world_find_action_area(2, x, y), n;

    if (i != -1 && (rd_u32(scene_action(&g_world.file, i) + ACTION_TYPE) & HOTSPOT_TAKES_ITEMS)) {
        *type = WORLD_HIT_AREA;
        return i;
    }
    n = scene_object_count(&g_world.file);
    for (i = 0; i < n; i++) {
        const u8 *o = scene_object(&g_world.file, i);

        if (object_on_screen(o) && (rd_u32(o + OBJ_ACTION_FLAGS) & HOTSPOT_TAKES_ITEMS) && hit_object_pixels(o, x, y)) {
            *type = WORLD_HIT_OBJECT;
            return i;
        }
    }
    n = scene_actor_count(&g_world.file);
    for (i = 0; i < n; i++) {
        const u8 *a = scene_actor(&g_world.file, i);

        if ((rd_u32(a + ACTOR_ACTION_FLAGS) & HOTSPOT_TAKES_ITEMS) && hit_actor_pixels(a, x, y)) {
            *type = WORLD_HIT_ACTOR;
            return i;
        }
    }
    return -1;
}

/* sntrm.exe 0x40E7F0 Scene_hitTestPlayer */
int world_hit_player(int x, int y)
{
    return hit_actor_pixels(scene_actor(&g_world.file, g_world.player), x, y);
}

/* sntrm.exe 0x40F050 Scene_handleHit: queues what was clicked's script
 * for the player, unless it runs already, stops the sound of what was
 * clicked, and calls the chapter's hooks (sceneHitActionAreaFuncs at
 * 0x4450D8: chapters 2, 7 and 11; sceneHitCharacterFuncs at 0x445118:
 * 2 and 11; the others hold an empty function, 0x426C50). */
void world_handle_hit(int index, int type)
{
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    int script;

    if (type == WORLD_HIT_AREA) {
        script = rd_s32(scene_action(&g_world.file, index) + ACTION_SCRIPT);
        if (!script_in_queue(script)) {
            script_queue(script, g_world.player);
        }
        if (chapter == 2) {
            chapter2_hit_area(rd_s32(scene_action(&g_world.file, index) + ACTION_ID));
        } else if (chapter == 7) {
            chapter7_hit_area(rd_s32(scene_action(&g_world.file, index) + ACTION_ID));
        } else if (chapter == 11) {
            chapter11_hit_area(rd_s32(scene_action(&g_world.file, index) + ACTION_ID));
        }
    } else if (type == WORLD_HIT_OBJECT) {
        u8 *o = scene_object(&g_world.file, index);

        if (rd_u32(o + OBJ_SOUND) != 0 && sound_is_playing(rd_u32(o + OBJ_SOUND))) {
            sound_stop(rd_u32(o + OBJ_SOUND));
            wr_u32(o + OBJ_SOUND, 0);
        }
        script = rd_s32(o + OBJ_SCRIPT);
        if (!script_in_queue(script)) {
            script_queue(script, g_world.player);
        }
        /* sceneHitObjectFuncs (0x445098) holds only empty functions. */
    } else if (type == WORLD_HIT_ACTOR) {
        u8 *a = scene_actor(&g_world.file, index);
        u32 flags = rd_u32(a + ACTOR_ACTION_FLAGS);

        /* With flag 2 alone the actor's speech also stops. */
        if (!(flags & 0x11) && (flags & 2) && rd_u32(a + ACTOR_SOUND) != 0
            && sound_is_playing(rd_u32(a + ACTOR_SOUND))) {
            if (rd_s32(a + ACTOR_STATUS) != ACTOR_STATUS_ENABLED) {
                actor_update_status(index, ACTOR_STATUS_ENABLED);
            }
            sound_stop(rd_u32(a + ACTOR_SOUND));
            wr_u32(a + ACTOR_SOUND, 0);
        }
        if (flags & 0x11 || flags & 2) {
            script = rd_s32(a + ACTOR_SCRIPT);
            if (!script_in_queue(script)) {
                script_queue(script, g_world.player);
            }
        }
        if (chapter == 2) {
            chapter2_hit_actor_script(index);
        } else if (chapter == 11) {
            chapter11_hit_actor(index);
        }
    }
}

static void toggle_inventory(int status)
{
    int open = status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10;

    sound_play(open ? SOUND_COMMON_2 : SOUND_COMMON_5, 0, g_sound_sfx_volume, 0);
    actor_update_status(g_world.player, open ? ACTOR_STATUS_ENABLED : ACTOR_STATUS_6);
}

/* sntrm.exe 0x40F8A0 Scene_event_clickDown, the left button: a click on
 * something runs its script; a click on the player (who carries items)
 * opens the inventory, and a click while it is open (status 6 or 10)
 * picks from it. `walking` is the right button held (Cursor_getState()
 * & 2), which makes left clicks do nothing. Returns what was hit, or -1. */
int world_click(int x, int y, int walking, int *type)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS), i;

    wr_s32(p + ACTOR_LAST_UPDATE, (int)g_world.frames);
    *type = 0;
    if (walking) {
        return -1;
    }
    speech_stop();      /* a click cuts the line playing */
    if (status == ACTOR_STATUS_DISABLED) {
        return -1;
    }
    if (rd_s32(p + ACTOR_FIELD_638) != 0) {
        i = hit_scene(x, y, type);
        if (world_hit_player(x, y)) {
            wr_s32(p + ACTOR_FIELD_638, 0);
            return -1;
        }
        if (i == -1) {
            san_log("click: nothing to use it on (Speech_playIndexed(2))\n");
            return -1;
        }
        world_handle_hit(i, *type);
        return i;
    }
    if (!world_hit_player(x, y) || status >= ACTOR_STATUS_11 || rd_s32(p + ACTOR_REACTIONS) == 0) {
        if (status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10) {
            pick_item(x, y);
            return -1;
        }
        i = world_hit_test(x, y, type);
        if (i != -1) {
            world_handle_hit(i, *type);
        }
        return i;
    }
    toggle_inventory(status);
    return -1;
}

int world_inventory_open(void)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

    return status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10;
}

int world_toggle_inventory(void)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS);

    /* As a click on the player in Scene_event_clickDown. */
    wr_s32(p + ACTOR_LAST_UPDATE, (int)g_world.frames);
    if (status == ACTOR_STATUS_DISABLED || rd_s32(p + ACTOR_FIELD_638) != 0) {
        return 0;
    }
    if (!world_inventory_open() && (status >= ACTOR_STATUS_11 || rd_s32(p + ACTOR_REACTIONS) == 0)) {
        return 0;
    }
    toggle_inventory(status);
    return 1;
}

/* ------------------------------------------------------------------ */
/* The cursor                                                          */

static void set_cursor(int slot, resource_id id, enum cursor_anim anim, int always)
{
    struct cursor_info c;

    cursor_get_info(&c);
    if (id == 0) {
        id = rd_u32(g_world.file.world + WS_CURSORS + 4 * (u32)slot);
    }
    if (always || c.id != id || (anim == CURSOR_ANIM_BOUNCE && slot >= 9 && c.anim != anim)) {
        /* The last frame is the old cursor's frame count, as in the
         * original (cursor_set keeps it in the new one's frames). */
        cursor_set(id, 0, c.id != 0 ? graphic_frame_count(c.id) : 0, 0, anim);
    }
}

int world_hotspot_cursor(u32 action_type)
{
    if (action_type & HOTSPOT_LOOK) return CURSOR_SLOT_LOOK;
    if (action_type & HOTSPOT_USE) return CURSOR_SLOT_USE;
    if (action_type & HOTSPOT_TALK) return CURSOR_SLOT_TALK;
    if (action_type & HOTSPOT_TALK_OTHER) return CURSOR_SLOT_TALK_OTHER;
    return -1;
}

static u32 hit_action_type(int index, int type)
{
    switch (type) {
    case WORLD_HIT_AREA: return rd_u32(scene_action(&g_world.file, index) + ACTION_TYPE);
    case WORLD_HIT_OBJECT: return rd_u32(scene_object(&g_world.file, index) + OBJ_ACTION_FLAGS);
    case WORLD_HIT_ACTOR: return rd_u32(scene_actor(&g_world.file, index) + ACTOR_ACTION_FLAGS);
    default: return 0;
    }
}

/* sntrm.exe 0x40D580 Scene_updateCursor, with the direction that
 * Scene_updateMouse (0x40D190) works out: the cursor's shape for what
 * is under the pointer at background (x, y). `walking`: the right
 * button is held (Cursor_getState() & 2). */
void world_update_cursor(int x, int y, int walking)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS), held = rd_s32(p + ACTOR_FIELD_638);
    int l, t, r, b, on_player, hit, type = 0, other;

    player_rect(&l, &t, &r, &b);
    on_player = x >= l && x <= r - 10 && y >= t && y <= b && world_hit_player(x, y);
    other = rd_u32(g_world.file.world + WS_CHAPTER) == 2 && g_world.player == 10;
    if (g_world.encounter) {
        set_cursor(CURSOR_SLOT_TALK, 0, CURSOR_ANIM_BOUNCE, 0);
        return;
    }
    if (walking) {
        int dir = pointer_direction(x, y);

        if ((status == ACTOR_STATUS_WALKING || status == ACTOR_STATUS_12) && dir >= 0) {
            set_cursor(CURSOR_SLOT_WALK + dir, 0, CURSOR_ANIM_BOUNCE, 0);
        }
        return;
    }
    if (status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10) {
        set_cursor(CURSOR_SLOT_USE, 0, CURSOR_ANIM_BOUNCE, 0);
        return;
    }
    if (held > 0 && held <= 16) {
        if (on_player || hit_scene(x, y, &type) == -1) {
            set_cursor(0, rd_u32(g_world.file.world + WS_ITEM_CURSORS + 4 * (u32)held), CURSOR_ANIM_NONE, 0);
        } else {
            resource_id id = rd_u32(g_world.file.world + WS_ITEM_CURSORS_ACTIVE + 4 * (u32)held);
            int count = graphic_frame_count(id);
            struct cursor_info c;

            cursor_get_info(&c);
            if (c.id != id) {
                cursor_set(id, 0, count, 0, count > 1 ? CURSOR_ANIM_BOUNCE : CURSOR_ANIM_NONE);
            }
        }
        return;
    }
    hit = world_hit_test(x, y, &type);
    if (on_player && rd_s32(p + ACTOR_REACTIONS) != 0) {
        set_cursor(CURSOR_SLOT_ITEMS, 0, CURSOR_ANIM_BOUNCE, 0);
        return;
    }
    {
        int slot = hit == -1 ? -1 : world_hotspot_cursor(hit_action_type(hit, type));
        struct cursor_info c;

        if (slot >= 0) {
            set_cursor(slot, 0, CURSOR_ANIM_BOUNCE, 0);
            return;
        }
        /* Nothing: the still arrow (or chapter 2's other player's). */
        slot = other ? CURSOR_SLOT_TALK_OTHER : CURSOR_SLOT_LOOK;
        cursor_get_info(&c);
        if (c.id != rd_u32(g_world.file.world + WS_CURSORS + 4 * (u32)slot) || c.anim != CURSOR_ANIM_NONE) {
            set_cursor(slot, 0, CURSOR_ANIM_NONE, 1);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Hotspots for the direct controls (not in the original)              */

static int area_enabled(const u8 *a)
{
    int k;

    for (k = 0; k < 10; k++) {
        s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

        if (flag != 0 && (flag > 0 ? !game_flag_get(flag) : game_flag_get(-flag))) {
            return 0;
        }
    }
    return 1;
}

/* A point of action area i that the hit test gives to it, as near the
 * middle of its polygon's rect as can be; cached for the scene. */
static struct {
    int scene, frames;
    short x[512], y[512];
    u8 done[512];
} s_area_points;

static int area_point(int i, int *out_x, int *out_y)
{
    const u8 *poly;
    int l, t, r, b, cx, cy, best = -1, x, y, step;

    if (i < 0 || i >= 512) {
        return 0;
    }
    if (s_area_points.scene != g_world.scene || s_area_points.frames > (int)g_world.frames) {
        memset(&s_area_points, 0, sizeof(s_area_points));
        s_area_points.scene = g_world.scene;
    }
    s_area_points.frames = (int)g_world.frames;
    if (s_area_points.done[i]) {
        *out_x = s_area_points.x[i];
        *out_y = s_area_points.y[i];
        return s_area_points.done[i] == 1;
    }
    poly = scene_polygon(&g_world.file, rd_s32(scene_action(&g_world.file, i) + ACTION_POLYGON));
    s_area_points.done[i] = 2;
    if (poly == NULL) {
        return 0;
    }
    l = rd_s32(poly + POLYGON_RECT);
    t = rd_s32(poly + POLYGON_RECT + 4);
    r = rd_s32(poly + POLYGON_RECT + 8);
    b = rd_s32(poly + POLYGON_RECT + 12);
    cx = (l + r) / 2;
    cy = (t + b) / 2;
    step = SAN_MAX(2, SAN_MAX(r - l, b - t) / 48);
    for (y = t; y <= b; y += step) {
        for (x = l; x <= r; x += step) {
            int d = abs(x - cx) + abs(y - cy);

            if ((best < 0 || d < best) && polygon_contains(poly, x, y)) {
                best = d;
                s_area_points.x[i] = (short)x;
                s_area_points.y[i] = (short)y;
            }
        }
    }
    if (best < 0) {
        return 0;
    }
    s_area_points.done[i] = 1;
    *out_x = s_area_points.x[i];
    *out_y = s_area_points.y[i];
    return 1;
}

static int on_view(int x, int y)
{
    return x >= world_camera_x() && x < world_camera_x() + world_visible_width() && y >= world_camera_y()
           && y < world_camera_y() + g_screen.height;
}

/* What a click could use now, in the order Scene_hitTest tries them (or
 * Scene_hitTestScene while the player holds an item: only flag 8), with
 * a point on screen where it lies. */
int world_hotspots(struct world_hotspot *out, int max)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    u32 need = rd_s32(p + ACTOR_FIELD_638) != 0 ? HOTSPOT_TAKES_ITEMS
                                                : HOTSPOT_LOOK | HOTSPOT_TALK | HOTSPOT_USE | HOTSPOT_TALK_OTHER;
    int n = 0, i, count;

    count = scene_object_count(&g_world.file);
    for (i = count - 1; i >= 0 && n < max; i--) {
        const u8 *o = scene_object(&g_world.file, i);
        u32 flags = rd_u32(o + OBJ_ACTION_FLAGS);
        int x, y;

        if (object_on_screen(o) && (need == HOTSPOT_TAKES_ITEMS ? (flags & HOTSPOT_TAKES_ITEMS) : flags != 0)
            && world_object_point(i, &x, &y) && on_view(x, y)) {
            struct graphic_frame f;

            graphic_frame(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), &f);
            out[n].index = i;
            out[n].type = WORLD_HIT_OBJECT;
            out[n].x = x;
            out[n].y = y;
            out[n].left = rd_s32(o + OBJ_X) + f.x;
            out[n].top = rd_s32(o + OBJ_Y) + f.y;
            out[n].right = out[n].left + f.width - 1;
            out[n].bottom = out[n].top + f.height - 1;
            out[n].action = flags;
            n++;
        }
    }
    count = scene_action_count(&g_world.file);
    for (i = count - 1; i >= 0 && n < max; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        u32 type = rd_u32(a + ACTION_TYPE);
        int x, y;

        if ((type & need) && area_enabled(a) && area_point(i, &x, &y) && on_view(x, y)) {
            const u8 *poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));

            out[n].index = i;
            out[n].type = WORLD_HIT_AREA;
            out[n].x = x;
            out[n].y = y;
            out[n].left = rd_s32(poly + POLYGON_RECT);
            out[n].top = rd_s32(poly + POLYGON_RECT + 4);
            out[n].right = rd_s32(poly + POLYGON_RECT + 8);
            out[n].bottom = rd_s32(poly + POLYGON_RECT + 12);
            out[n].action = type;
            n++;
        }
    }
    count = scene_actor_count(&g_world.file);
    for (i = count - 1; i >= 0 && n < max; i--) {
        const u8 *a = scene_actor(&g_world.file, i);
        u32 flags = rd_u32(a + ACTOR_ACTION_FLAGS);
        struct graphic_frame f;
        int x, y;

        if (i == g_world.player || !actor_on_screen(i, 1) || !(need == HOTSPOT_TAKES_ITEMS ? (flags & HOTSPOT_TAKES_ITEMS) : flags != 0)
            || !graphic_frame(rd_u32(a + ACTOR_RESOURCE), actor_frame_shown(a), &f)) {
            continue;
        }
        x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X) + f.x + f.width / 2;
        y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y) + f.y + f.height / 2;
        if (on_view(x, y)) {
            out[n].index = i;
            out[n].type = WORLD_HIT_ACTOR;
            out[n].x = x;
            out[n].y = y;
            out[n].left = x - f.width / 2;
            out[n].top = y - f.height / 2;
            out[n].right = out[n].left + f.width - 1;
            out[n].bottom = out[n].top + f.height - 1;
            out[n].action = flags;
            n++;
        }
    }
    return n;
}

/* A on a hotspot: what a left click on it does (Scene_event_clickDown),
 * without the hit test. */
void world_use_hotspot(int index, int type)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS);

    wr_s32(p + ACTOR_LAST_UPDATE, (int)g_world.frames);
    speech_stop();      /* as a left click (Scene_event_clickDown) */
    if (status == ACTOR_STATUS_DISABLED || world_inventory_open()) {
        return;
    }
    world_handle_hit(index, type);
}

int world_actor_box(int index, int *l, int *t, int *r, int *b)
{
    const u8 *a = scene_actor(&g_world.file, index);
    struct graphic_frame f;

    if (!(rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE)
        || !graphic_frame(rd_u32(a + ACTOR_RESOURCE), actor_frame_shown(a), &f)) {
        return 0;
    }
    *l = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X) + f.x;
    *t = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y) + f.y;
    *r = *l + f.width;
    *b = *t + f.height;
    return 1;
}

void world_drop_item(void)
{
    wr_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_FIELD_638, 0);
}
