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
void chapter1_object(int index)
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

/* sntrm.exe 0x41C090 Reaction_chapter1: items 1 and 2 have a line. */
void chapter1_reaction(int n)
{
    speech_reaction(n == 0 ? 61 : n == 1 ? 69 : 0);
}
