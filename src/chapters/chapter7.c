/*
 * chapter7.c - chapter 7's code: two sounds (Spec_playSoundChapter7),
 * object 1261 giving the player back after a line, object 1337 opening
 * the items for a choice (flags 1021 to 1023), actors 1 and 2 kept at
 * the player's side (Spec_chapter7), and the items' lines
 * (Reaction_chapter7). Its puzzles are in puzzles/writings.c,
 * puzzles/morguedoor.c and puzzles/timemachine.c; puzzle 10, the
 * furnace, was cut (docs/discarded.txt).
 */

#include "actor.h"
#include "chapter.h"
#include "chapter_int.h"
#include "game.h"
#include "cursor.h"
#include "scene.h"
#include "script.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* The game flags this chapter's code uses. */
enum {
    FLAG_1261_WAITS = 1009,     /* object 1261: free the player after the line */
    FLAG_ITEMS_ASKED = 1021,    /* object 1337: open the items */
    FLAG_ITEMS_NONE = 1022,     /* no item (or none taken): area 2445's script */
    FLAG_ITEMS_OPEN = 1023,     /* the items are out, waiting for a choice */
    FLAG_COMPANION_GONE = 1108, /* actors 1 and 2 no longer follow */
    FLAG_405 = 405,             /* set by script 20: drawers 3 silent */
    FLAG_423 = 423              /* set by scripts 59 and 60: drawers 3 sound */
};

/* SCN.011's objects and actors named here (their names in the scene). */
enum {
    OBJ_GLOBE = 1261,
    OBJ_DRAWERS_3 = 1276,
    OBJ_FREEZER_HALL = 1337,    /* "Freezer Hall Interior" */
    OBJ_OLD_MAN_3 = 1377,
    AREA_COMPANION_STOP = 2504, /* the 21st click on it */
    ACTOR_BREATH_FRONT = 1,     /* the companion, from the front */
    ACTOR_BREATH_BEHIND = 2     /* and from behind */
};

#define SND_DRAWERS_3 0x80040749u
#define SND_OLD_MAN_3 0x8004074Au

/* The action areas whose scripts object 1337 runs. */
enum {
    AREA_NO_ITEM = 2445,
    AREA_ITEM_3 = 2447,         /* item 3 taken */
    AREA_OTHER_ITEM = 2448
};

/* sntrm.exe 0x42AE60 Spec_playSoundChapter7: 20 in 100 (rand, not
 * Utils_getRandomBool). */
static void sound_chapter7(const u8 *o, int actor)
{
    int id;

    if (actor != -1) {
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id == OBJ_DRAWERS_3) {
        if (!game_flag_get(FLAG_405) && game_flag_get(FLAG_423) && game_rand() % 100 < 20) {
            chapter_play_sound(SND_DRAWERS_3, 18, id, 0);
        }
    } else if (id == OBJ_OLD_MAN_3) {
        if (game_rand() % 100 < 20) {
            chapter_play_sound(SND_OLD_MAN_3, 18, id, 0);
        }
    }
}

static void queue_area(int area_id)
{
    int area = world_action_index(area_id);

    if (area >= 0) {
        script_queue(rd_s32(scene_action(&g_world.file, area) + ACTION_SCRIPT), g_world.player);
    }
}

/* Object 1337: the items come out (as a click on the player), a choice
 * runs area 2447's or 2448's script, none 2445's. */
static void items_choice(void)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);

    if (game_flag_get(FLAG_ITEMS_ASKED)) {
        if (rd_s32(p + ACTOR_REACTIONS) != 0) {
            int status = rd_s32(p + ACTOR_STATUS), open = status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10;

            sound_play(open ? SOUND_COMMON_2 : SOUND_COMMON_5, 0, g_sound_sfx_volume, 0);
            actor_update_status(g_world.player, open ? ACTOR_STATUS_ENABLED : ACTOR_STATUS_6);
            game_flag_set(FLAG_ITEMS_OPEN);
        } else {
            game_flag_set(FLAG_ITEMS_NONE);
        }
        game_flag_clear(FLAG_ITEMS_ASKED);
    }
    if (game_flag_get(FLAG_ITEMS_OPEN)) {
        int held = rd_s32(p + ACTOR_FIELD_638);

        if (held != 0) {
            queue_area(held == 3 ? AREA_ITEM_3 : AREA_OTHER_ITEM);
            game_flag_clear(FLAG_ITEMS_OPEN);
        } else if (rd_s32(p + ACTOR_STATUS) != ACTOR_STATUS_6) {
            game_flag_clear(FLAG_ITEMS_OPEN);
            game_flag_set(FLAG_ITEMS_NONE);
        }
    }
    if (game_flag_get(FLAG_ITEMS_NONE)) {
        game_flag_clear(FLAG_ITEMS_NONE);
        queue_area(AREA_NO_ITEM);
    }
}

/* Actors 1 and 2 are one companion seen from two sides, kept beside
 * actor 0 by its direction. */
static void companion(int actor)
{
    const u8 *a0 = scene_actor(&g_world.file, 0);
    int dir = rd_s32(a0 + ACTOR_DIRECTION), x = rd_s32(a0 + ACTOR_X1), y = rd_s32(a0 + ACTOR_Y1);
    u8 *a = scene_actor(&g_world.file, actor);

    if (actor == ACTOR_BREATH_FRONT) {
        if (dir < 2 || dir == 7) {
            script_actor_hide(ACTOR_BREATH_FRONT);
            script_actor_show(ACTOR_BREATH_BEHIND);
        } else if (dir == 2 || dir == 3) {
            wr_s32(a + ACTOR_X1, x);
            wr_s32(a + ACTOR_Y1, y - 15);
        } else if (dir == 6 || dir == 5) {
            wr_s32(a + ACTOR_X1, x + 20);
            wr_s32(a + ACTOR_Y1, y - 15);
        } else {
            wr_s32(a + ACTOR_X1, x + 5);
            wr_s32(a + ACTOR_Y1, y - 10);
        }
    } else if (actor == ACTOR_BREATH_BEHIND) {
        if (dir <= 2 || dir >= 7) {
            wr_s32(a + ACTOR_X1, x + 10);
            wr_s32(a + ACTOR_Y1, y - 10);
        } else {
            script_actor_hide(ACTOR_BREATH_BEHIND);
            script_actor_show(ACTOR_BREATH_FRONT);
        }
    }
}

/* sntrm.exe 0x42AB00 Spec_chapter7 */
void chapter7_spec(const u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND)
                                    : rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter7(o, actor);
    }
    if (actor != -1) {
        if (!game_flag_get(FLAG_COMPANION_GONE)) {
            companion(actor);
        }
        return;
    }
    switch (rd_s32(o + OBJ_ID)) {
    case OBJ_GLOBE:
        if (game_flag_get(FLAG_1261_WAITS) && !sound_is_playing(speech_sound())) {
            game_flag_clear(FLAG_1261_WAITS);
            cursor_show();
            game_global_flag1_set(0);
        }
        break;
    case OBJ_FREEZER_HALL:
        items_choice();
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x42AF00 Reaction_chapter7 */
void chapter7_reaction(int n)
{
    static const int line[8] = { 239, 234, 249, 259, 260, 272, 237, 262 };

    speech_reaction(n >= 0 && n < 8 ? line[n] : 0);
}

/* sntrm.exe 0x42AA90 Scene_hitAreaChapter7: from the 21st click on area
 * 2504 (dword_45729C, never reset), the companion stops following and
 * stands at (570, 225). Area 1088 with Control held sets flag 1144 in
 * the original, a key the engine does not see (left out). */
void chapter7_hit_area(int id)
{
    static int clicks;

    if (id == AREA_COMPANION_STOP && clicks++ >= 20) {
        game_flag_set(FLAG_COMPANION_GONE);
        actor_set_position(ACTOR_BREATH_FRONT, 570, 225, 0, 0);
        script_actor_show(ACTOR_BREATH_FRONT);
    }
}
