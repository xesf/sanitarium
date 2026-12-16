/*
 * chapter.c - each chapter's own code (see chapter.h).
 */

#include "chapter.h"
#include "chapter2.h"
#include "actor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* Utils_getRandomBool's chance, and the "Performance" setting (4). */
#define PERFORMANCE 4

/* sntrm.exe 0x414E30 Utils_getRandomBool */
int rarely(void)
{
    return game_rand() % 10000 < 30;
}

void chapter_play_sound(resource_id id, int attenuation, int who, int is_actor)
{
    int x, y, volume = g_sound_voice_volume;

    if (!is_actor) {
        int index = world_object_index(who);
        u8 *o = world_object_by_id(who);
        struct graphic_frame f;

        if (o == NULL) {
            return;
        }
        /* A few objects speak from a point of their own. */
        if (who == 1580) {
            x = 175;
            y = 617;
        } else if (who == 1084) {
            x = 1376;
            y = 1148;
        } else if (who == 1011) {
            x = 1382;
            y = 1041;
        } else if (who == 1013) {
            x = 1646;
            y = 1220;
        } else {
            x = rd_s32(o + OBJ_X);
            y = rd_s32(o + OBJ_Y);
            if (graphic_frame(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), &f)) {
                x += f.width / 2;
                y += f.height / 2;
            }
        }
        (void)index;
        volume += world_sound_volume(x, y, attenuation, 0);
        wr_u32(o + OBJ_SOUND, id);
        wr_s32(o + OBJ_SOUND_ATTENUATION, attenuation);
    } else {
        u8 *a = scene_actor(&g_world.file, who);

        volume += world_sound_volume(rd_s32(a + ACTOR_X1), rd_s32(a + ACTOR_Y1), attenuation, 0);
        wr_u32(a + ACTOR_SOUND, id);
        wr_s32(a + ACTOR_SOUND_ATTENUATION, attenuation);
        x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2);
        y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
    }
    sound_play(id, 0, volume, world_sound_pan(x, y));
}

/* sntrm.exe 0x41BF40 Spec_playSoundChapter1: now and then, objects 441,
 * 405, 1582 and 1584 mutter one of their lines. The original also tests
 * actors 1582 and 1584, which do not exist (object ids passed as actor
 * indices): that half never runs. */
static void sound_chapter1(const u8 *o)
{
    int id = rd_s32(o + OBJ_ID);

    if (id == 441) {
        if (rarely()) chapter_play_sound(0x80040737u, 14, id, 0);
    } else if (id == 405) {
        if (rarely()) chapter_play_sound(0x8004075Fu, 14, id, 0);
    } else if (id == 1582) {
        if (rarely()) chapter_play_sound(0x80040761u + (u32)(game_rand() % 3), 14, id, 0);
    } else if (id == 1584) {
        if (rarely()) chapter_play_sound(0x80040784u + (u32)(game_rand() % 3), 14, id, 0);
    }
}

/* sntrm.exe 0x41BE10 Spec_chapter1, for an object. */
static void object_chapter1(int index)
{
    u8 *o = scene_object(&g_world.file, index);
    resource_id sound = rd_u32(o + OBJ_SOUND);
    int id = rd_s32(o + OBJ_ID);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter1(o);
    }
    if (id == 101) {
        if (rd_s32(o + OBJ_FRAME) == 2) {
            /* (char)rand() % (char)0xFE: odd, either sign, picks 38. */
            signed char r = (signed char)game_rand();
            resource_id s = rd_u32(g_world.file.world + WS_RESOURCES + 4 * (r % 2 != 0 ? 38 : 37));

            wr_u32(o + OBJ_FRAME_SOUNDS, s);
        }
    } else if (id == 112) {
        if (rd_s32(o + OBJ_FRAME) == 5) {
            speech_play_player(81);
        }
    } else if (id == 434) {
        if (rd_s32(o + OBJ_FRAME) == 23) {
            speech_play_player(82);
        }
    }
}

static void not_yet(int chapter)
{
    static u32 said;

    if (chapter >= 0 && chapter < 32 && !(said & (1u << chapter))) {
        said |= 1u << chapter;
        san_log("chapter %d: its Spec_ code is not written yet\n", chapter);
    }
}

void chapter_object(int index)
{
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);

    switch (chapter) {
    case 0: break;
    case 1: object_chapter1(index); break;
    case 2: chapter2_spec(scene_object(&g_world.file, index), -1); break;
    default: not_yet(chapter); break;
    }
}

/* Spec_chapter1 with an actor: its sound half never runs (see
 * sound_chapter1) and the rest is for objects. */
void chapter_actor(int index)
{
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);

    (void)index;
    switch (chapter) {
    case 0:
    case 1:
    case 9:     /* Actor_update skips chapter 9 */
        break;
    case 2:
        chapter2_spec(NULL, index);
        break;
    default:
        not_yet(chapter);
        break;
    }
}
