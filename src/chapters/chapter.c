/*
 * chapter.c - which chapter's code runs (see chapter.h), and what the
 * chapters share. Each chapter is in its own chapterN.c.
 */

#include "chapter.h"
#include "chapter_int.h"
#include "chapter2.h"
#include "actor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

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
    case 1: chapter1_object(index); break;
    case 2: chapter2_spec(scene_object(&g_world.file, index), -1); break;
    case 3: chapter3_spec(scene_object(&g_world.file, index), -1); break;
    case 4: chapter4_spec(scene_object(&g_world.file, index), -1); break;
    case 5: chapter5_spec(scene_object(&g_world.file, index), -1); break;
    case 6: chapter6_spec(scene_object(&g_world.file, index), -1); break;
    case 7: chapter7_spec(scene_object(&g_world.file, index), -1); break;
    case 8: chapter8_spec(scene_object(&g_world.file, index), -1); break;
    case 9: chapter9_spec(scene_object(&g_world.file, index), -1); break;
    case 10: break;     /* Spec_chapter10: nothing (discarded.txt) */
    case 11: chapter11_spec(scene_object(&g_world.file, index), -1); break;
    case 12: chapter12_spec(scene_object(&g_world.file, index), -1); break;
    case 13: chapter13_spec(scene_object(&g_world.file, index), -1); break;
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
    case 10:    /* Spec_chapter10: nothing (discarded.txt) */
        break;
    case 2:
        chapter2_spec(NULL, index);
        break;
    case 3:
        chapter3_spec(NULL, index);
        break;
    case 4:
        chapter4_spec(NULL, index);
        break;
    case 5:
        chapter5_spec(NULL, index);
        break;
    case 6:
        chapter6_spec(NULL, index);
        break;
    case 7:
        chapter7_spec(NULL, index);
        break;
    case 8:
        chapter8_spec(NULL, index);
        break;
    case 11:
        chapter11_spec(NULL, index);
        break;
    case 12:
        chapter12_spec(NULL, index);
        break;
    case 13:
        chapter13_spec(NULL, index);
        break;
    default:
        not_yet(chapter);
        break;
    }
}

/* g_reaction_functions (0x445198): the player names an item. */
void chapter_reaction(int item)
{
    switch (rd_u32(g_world.file.world + WS_CHAPTER)) {
    case 1:
        chapter1_reaction(item);
        break;
    case 2:
        chapter2_reaction(item);
        break;
    case 3:
        chapter3_reaction(item);
        break;
    case 4:
        chapter4_reaction(item);
        break;
    case 5:
        chapter5_reaction(item);
        break;
    case 6:
        chapter6_reaction(item);
        break;
    case 7:
        chapter7_reaction(item);
        break;
    case 8:
        chapter8_reaction(item);
        break;
    case 9:
        chapter9_reaction(item);
        break;
    case 10:
        chapter10_reaction(item);
        break;
    case 11:
        chapter11_reaction(item);
        break;
    case 12:
    case 13:    /* the same routine, 0x41F8F0 */
        chapter12_reaction(item);
        break;
    default:
        san_log("item %d: the chapter's Reaction_ not written yet\n", item + 1);
        break;
    }
}
