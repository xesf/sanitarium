/*
 * chapter8.c - chapter 8's code (SCN.012): the objects' and actors'
 * sounds (Spec_playSoundChapter8), six lights that fade in and out on
 * their own (Spec_checkFlags), seven wheels that turn by quarters until
 * they show the right faces (flag 866), object 2500 handing the player
 * item 1 and back the control, and the items' lines
 * (Reaction_chapter8). Its puzzle, the fisherman, is in
 * puzzles/fisherman.c.
 */

#include "actor.h"
#include "chapter.h"
#include "chapter_int.h"
#include "cursor.h"
#include "game.h"
#include "scene.h"
#include "script.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* Six lights (Spec_checkFlags), their state in the world record
 * (g_scene.field_E8610, _E8628, _E8660; 6 s32 each, cleared with
 * Puzzle_Fisherman_reset). Checked: Spec_chapter8 pushes 0x543130 +
 * 4k, 0x543148 + 4k and 0x543180 + 4k, g_scene being at 0x45AB20. */
enum {
    WS_LIGHT_TIMER = 0xE8610,   /* when the light last changed, ms; 0 unset */
    WS_LIGHT_STEP = 0xE8628,    /* 0 .. 8 through a fade */
    WS_LIGHT_OTHER = 0xE8660    /* set to 0 as a light comes on */
};

#define LIGHTS 6
#define LIGHT_WAIT_MS 10000u    /* between two changes */
#define LIGHT_STEPS 8

/* The game flags this chapter's code uses. */
enum {
    FLAG_GOT_ITEM_1 = 815,      /* object 2500 gave item 1 */
    FLAG_WHEELS_RIGHT = 866,    /* the seven wheels show the right faces */
    FLAG_LIGHT_2_ALT = 881,     /* light 2 is object 2634, not 2580 */
    FLAG_2674_DONE = 897,       /* object 2674 played through, no speech */
    FLAG_AMBIENT_5_FADES = 937, /* object 2445 fades ambient sound 5 too */
    FLAG_WHEEL_TURN = 612,      /* 612 .. 618: turn wheel 0 .. 6 a step */
    FLAG_ACTORS_QUIET = 528,    /* while set, actors 1 to 6 do not hum */
    FLAG_553 = 553              /* while set, the widow's statue is silent */
};

/* The objects. */
enum {
    OBJ_WHEEL_FIRST = 2113,     /* 2113 .. 2119 (Scene_world_setWheelObjecs) */
    OBJ_LIGHTS = 2129,          /* runs the lights */
    OBJ_FADER = 2445,           /* fades ambient sounds 4 and 5 out */
    OBJ_GIVER = 2500,           /* gives item 1, then the player back */
    OBJ_2674 = 2674,
    OBJ_WIDOW_STATUE = 1786,    /* "Fisherman's Widow Statu" */
    OBJ_LIGHT_2_ALT = 2634      /* "Ghost 2 b" */
};

#define SND_WIDOW_STATUE 0x8004074Eu
#define SFX_WHEELS_RIGHT 6      /* the scene's sound */

#define WHEELS 7

/* A wheel's frame where it is right (Spec_chapter8's last test). */
static const int wheel_right[WHEELS] = { 0, 4, 8, 12, 16, 23, 27 };

/* Each light's object and flags, in the order of Spec_chapter8's
 * calls: Spec_checkFlags(object, on, done, hold, shown, .., wake, ..). */
static const struct {
    int object, on, done, hold, shown, wake;
} lights[LIGHTS] = {
    { 2579, 543, 544, 545, 875, 1062 },
    { 2580, 816, 817, 818, 876, 1063 },     /* 2634 with FLAG_LIGHT_2_ALT */
    { 2581, 819, 820, 821, 877, 1064 },
    { 2582, 822, 823, 824, 878, 1065 },
    { 2583, 825, 826, 827, 879, 1066 },
    { 2584, 828, 829, 830, 880, 1067 }
};

/* Objects whose animation stops while the scene's sounds 0 to 5 are
 * silent (Spec_updateObjectFlags), in Spec_chapter8's order. */
static const int quiet_objects[] = { 2593, 2590, 2594, 2596, 2591, 2592 };

static u8 *world(void)
{
    return g_world.file.world;
}

static s32 light_get(int field, int k)
{
    return rd_s32(world() + (u32)field + 4u * (u32)k);
}

static void light_set(int field, int k, s32 v)
{
    wr_s32(world() + (u32)field + 4u * (u32)k, v);
}

static void set_transparency(int object, int value)
{
    wr_s32(world_object_by_id(object) + OBJ_TRANSPARENCY, value);
}

/* sntrm.exe 0x42F110 Spec_checkFlags: every 10 s (from a random start
 * up to 2 s early) the light fades in over 8 calls (translucency 4 to
 * 6) or, once on, out (6 to 4), then turns off. `hold` keeps it as it
 * is; `wake` starts it at once when it is off. */
static void check_light(int k, int object)
{
    u32 timer;

    if (game_flag_get(lights[k].wake) && !game_flag_get(lights[k].done)
        && !game_flag_get(lights[k].on)) {
        game_flag_clear(lights[k].wake);
        light_set(WS_LIGHT_TIMER, k, 1);
    }
    timer = (u32)light_get(WS_LIGHT_TIMER, k);
    if (timer == 0) {
        light_set(WS_LIGHT_TIMER, k, (s32)(g_world.tick - (u32)(game_rand() % 2000)));
        return;
    }
    if (game_flag_get(lights[k].hold)) {
        light_set(WS_LIGHT_TIMER, k, (s32)g_world.tick);
        return;
    }
    if (g_world.tick - timer <= LIGHT_WAIT_MS) {
        return;
    }
    if (game_flag_get(lights[k].done)) {
        /* Fading out. */
        game_flag_clear(lights[k].shown);
        game_flag_clear(lights[k].wake);
        if (light_get(WS_LIGHT_STEP, k) >= LIGHT_STEPS) {
            light_set(WS_LIGHT_STEP, k, 0);
            light_set(WS_LIGHT_TIMER, k, 0);
            game_flag_clear(lights[k].on);
            set_transparency(object, 0);
            game_flag_clear(lights[k].done);
        } else {
            int step = light_get(WS_LIGHT_STEP, k) + 1;

            light_set(WS_LIGHT_STEP, k, step);
            set_transparency(object, 6 - step / 4);
        }
    } else {
        /* Coming on. */
        game_flag_set(lights[k].on);
        light_set(WS_LIGHT_OTHER, k, 0);
        if (light_get(WS_LIGHT_STEP, k) >= LIGHT_STEPS) {
            set_transparency(object, 0);
            light_set(WS_LIGHT_STEP, k, 0);
            light_set(WS_LIGHT_TIMER, k, 0);
            game_flag_set(lights[k].done);
            game_flag_set(lights[k].shown);
        } else {
            int step = light_get(WS_LIGHT_STEP, k) + 1;

            light_set(WS_LIGHT_STEP, k, step);
            set_transparency(object, step / 4 + 4);
        }
    }
}

/* sntrm.exe 0x42FB50 Spec_updateObjectFlags */
static void stop_when_quiet(int object)
{
    int i;
    u8 *o;

    for (i = 0; i < 6; i++) {
        if (sound_is_playing(rd_u32(world() + WS_SOUNDS + 4u * (u32)i))) {
            return;
        }
    }
    o = world_object_by_id(object);
    wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~(u32)OBJECT_ANIMATING);
}

/* Spec_chapter8's wheels (objects 2113 .. 2119): flag 612 + n turns
 * wheel n a frame; from there it turns on by itself until it rests,
 * below frame 17 on a multiple of 4, from 17 on a frame of 3 mod 4. */
static void turn_wheel(int n)
{
    u8 *o = world_object_by_id(OBJ_WHEEL_FIRST + n);
    int frame;

    if (game_flag_get(FLAG_WHEEL_TURN + n)) {
        wr_s32(o + OBJ_FRAME, rd_s32(o + OBJ_FRAME) + 1);
        game_flag_clear(FLAG_WHEEL_TURN + n);
    }
    frame = rd_s32(o + OBJ_FRAME);
    if (frame >= 17 ? (frame + 1) % 4 != 0 : frame % 4 != 0) {
        wr_s32(o + OBJ_FRAME, frame + 1);
    }
    if (rd_s32(o + OBJ_FRAME) >= rd_s32(o + OBJ_FRAME_COUNT)) {
        wr_s32(o + OBJ_FRAME, 0);
    }
}

/* Spec_chapter8's last test: all seven wheels right, once. */
static void check_wheels(void)
{
    int i;

    if (game_flag_get(FLAG_WHEELS_RIGHT)) {
        return;
    }
    for (i = 0; i < WHEELS; i++) {
        const u8 *o = world_object_by_id(OBJ_WHEEL_FIRST + i);

        if (rd_s32(o + OBJ_FRAME) != wheel_right[i]) {
            return;
        }
    }
    game_flag_set(FLAG_WHEELS_RIGHT);
    sound_play(rd_u32(world() + WS_SOUNDS + 4u * SFX_WHEELS_RIGHT), 0, g_sound_sfx_volume - 10, 0);
}

/* sntrm.exe 0x42ECB0 Spec_playSoundChapter8 */
static void sound_chapter8(const u8 *o, int actor)
{
    /* The objects' voices: `chance` 0 every time, 1 Utils_getRandomBool,
     * 30 rand() % 100 < 30. */
    static const struct {
        int id;
        u32 sound;
        int attenuation, chance;
    } objects[] = {
        { 703, 0x80040752u, 10, 1 },  { 726, 0x80040753u, 10, 1 },  { 743, 0x80040782u, 10, 1 },
        { 1778, 0x80040747u, 16, 1 }, { 1782, 0x80040750u, 15, 1 }, { 2123, 0x80040751u, 15, 30 },
        { 2541, 0x8004074Fu, 15, 1 }, { 2543, 0x8004074Du, 17, 30 }, { 2578, 0x80040748u, 3, 0 },
        { 2884, 0x80040754u, 10, 1 }, { 2885, 0x80040756u, 10, 1 }, { 2886, 0x80040755u, 10, 1 }
    };
    /* Actors 1 .. 6, while FLAG_ACTORS_QUIET is clear: the scene's sound each
     * hums. The original tests sound 14 for actor 6 but plays 7. */
    static const int hum_test[6] = { 8, 7, 11, 12, 13, 14 };
    static const int hum_play[6] = { 8, 7, 11, 12, 13, 7 };
    size_t k;
    int id;

    if (actor != -1) {
        if (!game_flag_get(FLAG_ACTORS_QUIET) && actor >= 1 && actor <= 6
            && !sound_is_playing(rd_u32(world() + WS_SOUNDS + 4u * (u32)hum_test[actor - 1]))) {
            chapter_play_sound(rd_u32(world() + WS_SOUNDS + 4u * (u32)hum_play[actor - 1]), 15, actor, 1);
        }
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id == OBJ_WIDOW_STATUE) {
        if (!game_flag_get(FLAG_553) && !sound_is_playing(speech_sound())) {
            chapter_play_sound(SND_WIDOW_STATUE, 10, id, 0);
        }
        return;
    }
    for (k = 0; k < sizeof(objects) / sizeof(objects[0]); k++) {
        if (objects[k].id == id) {
            int play = objects[k].chance == 0   ? 1
                       : objects[k].chance == 1 ? rarely()
                                                : game_rand() % 100 < objects[k].chance;

            if (play) {
                chapter_play_sound(objects[k].sound, objects[k].attenuation, id, 0);
            }
            return;
        }
    }
}

/* Object 2500, at its frames 23 (item 1, once) and 50 (gone, the player
 * back, facing down-left). */
static void giver(int frame)
{
    if (frame == 23) {
        if (!game_flag_get(FLAG_GOT_ITEM_1)) {
            script_add_item(0, 1, 0);
        }
        game_flag_set(FLAG_GOT_ITEM_1);
    }
    if (frame == 50) {
        u8 *o = world_object_by_id(OBJ_GIVER);

        /* sntrm.exe 0x407B60 Object_disableAndRemoveFromQueue */
        world_object_disable(OBJ_GIVER);
        wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) | OBJECT_DESTROYED);
        wr_s32(scene_actor(&g_world.file, 0) + ACTOR_DIRECTION, 4);
        cursor_show();
        cursor_show();
        wr_s32(world() + WS_MOTION, 1);
        game_global_flag1_set(0);
        script_actor_show(0);
    }
}

/* sntrm.exe 0x42E5E0 Spec_chapter8 */
void chapter8_spec(const u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND)
                                    : rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter8(o, actor);
    }
    if (actor == -1) {
        int id = rd_s32(o + OBJ_ID), i;

        if (id >= OBJ_WHEEL_FIRST && id < OBJ_WHEEL_FIRST + WHEELS) {
            turn_wheel(id - OBJ_WHEEL_FIRST);
        } else if (id == OBJ_LIGHTS) {
            for (i = 0; i < LIGHTS; i++) {
                check_light(i, i == 1 && game_flag_get(FLAG_LIGHT_2_ALT) ? OBJ_LIGHT_2_ALT : lights[i].object);
            }
            for (i = 0; i < (int)(sizeof(quiet_objects) / sizeof(quiet_objects[0])); i++) {
                stop_when_quiet(quiet_objects[i]);
            }
        } else if (id == OBJ_FADER) {
            u8 *a4 = world() + WS_AMBIENT + 4u * AMBIENT_RECORD_SIZE + AMBIENT_DELTA;
            u8 *a5 = world() + WS_AMBIENT + 5u * AMBIENT_RECORD_SIZE + AMBIENT_DELTA;

            if (rd_s32(a4) > -100) {
                wr_s32(a4, rd_s32(a4) - 5);
            }
            if (game_flag_get(FLAG_AMBIENT_5_FADES) && rd_s32(a5) > -100) {
                wr_s32(a5, rd_s32(a5) - 5);
            }
        } else if (id == OBJ_GIVER) {
            giver(rd_s32(o + OBJ_FRAME));
        } else if (id == OBJ_2674) {
            if (rd_s32(o + OBJ_FRAME) == rd_s32(o + OBJ_FRAME_COUNT) - 1
                && !sound_is_playing(speech_sound())) {
                game_flag_set(FLAG_2674_DONE);
            }
        }
    }
    check_wheels();
}

/* sntrm.exe 0x42F060 Reaction_chapter8 */
void chapter8_reaction(int n)
{
    static const int line[8] = { 58, 59, 60, 111, 75, 76, 77, 78 };

    speech_reaction(n >= 0 && n < 8 ? line[n] : 0);
}
