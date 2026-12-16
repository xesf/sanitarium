/*
 * chapter1.c - chapter 1's code (Spec_chapter1): the patients mutter, a
 * few objects make sounds or have Max speak.
 */

#include "chapter.h"
#include "chapter_int.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* SCN.005's objects (their names in the scene). */
enum {
    OBJ_HEADBANGER = 101,
    OBJ_ANGEL_FLARES = 112,
    OBJ_GUY_WOBBLES = 405,
    OBJ_GUY_FALLS = 434,
    OBJ_ROCKER = 441,
    OBJ_PRE_ALPHA_NUT = 1582,
    OBJ_PRE_ALPHA_NUT_2 = 1584
};

/* Their lines (sounds in the resource pack). */
#define SND_ROCKER 0x80040737u
#define SND_GUY_WOBBLES 0x8004075Fu
#define SND_PRE_ALPHA_NUT 0x80040761u       /* and the two after it */
#define SND_PRE_ALPHA_NUT_2 0x80040784u     /* and the two after it */

/* The headbanger's two knocks, in the scene's resources. */
#define RES_KNOCK_1 37
#define RES_KNOCK_2 38

/* sntrm.exe 0x41BF40 Spec_playSoundChapter1: now and then, objects 441,
 * 405, 1582 and 1584 mutter one of their lines. The original also tests
 * actors 1582 and 1584, which do not exist (object ids passed as actor
 * indices): that half never runs. */
static void sound_chapter1(const u8 *o)
{
    int id = rd_s32(o + OBJ_ID);

    if (id == OBJ_ROCKER) {
        if (rarely()) chapter_play_sound(SND_ROCKER, 14, id, 0);
    } else if (id == OBJ_GUY_WOBBLES) {
        if (rarely()) chapter_play_sound(SND_GUY_WOBBLES, 14, id, 0);
    } else if (id == OBJ_PRE_ALPHA_NUT) {
        if (rarely()) chapter_play_sound(SND_PRE_ALPHA_NUT + (u32)(game_rand() % 3), 14, id, 0);
    } else if (id == OBJ_PRE_ALPHA_NUT_2) {
        if (rarely()) chapter_play_sound(SND_PRE_ALPHA_NUT_2 + (u32)(game_rand() % 3), 14, id, 0);
    }
}

/* sntrm.exe 0x41BE10 Spec_chapter1, for an object. */
void chapter1_object(int index)
{
    u8 *o = scene_object(&g_world.file, index);
    resource_id sound = rd_u32(o + OBJ_SOUND);
    int id = rd_s32(o + OBJ_ID);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter1(o);
    }
    if (id == OBJ_HEADBANGER) {
        if (rd_s32(o + OBJ_FRAME) == 2) {
            /* (char)rand() % (char)0xFE: odd, either sign, picks RES_KNOCK_2. */
            signed char r = (signed char)game_rand();
            resource_id s = rd_u32(g_world.file.world + WS_RESOURCES + 4 * (r % 2 != 0 ? RES_KNOCK_2 : RES_KNOCK_1));

            wr_u32(o + OBJ_FRAME_SOUNDS, s);
        }
    } else if (id == OBJ_ANGEL_FLARES) {
        if (rd_s32(o + OBJ_FRAME) == 5) {
            speech_play_player(81);
        }
    } else if (id == OBJ_GUY_FALLS) {
        if (rd_s32(o + OBJ_FRAME) == 23) {
            speech_play_player(82);
        }
    }
}

/* sntrm.exe 0x41C090 Reaction_chapter1: items 1 and 2 have a line. */
void chapter1_reaction(int n)
{
    speech_reaction(n == 0 ? 61 : n == 1 ? 69 : 0);
}
