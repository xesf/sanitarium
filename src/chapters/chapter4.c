/*
 * chapter4.c - chapter 4's code: sounds and two objects that set and
 * clear flag 387 (Spec_chapter4), the items' lines (Reaction_chapter4),
 * and the count drawn on item 2 (Actor_updateNumbers).
 */

#include "chapter.h"
#include "chapter_int.h"
#include "game.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* sntrm.exe 0x426750 Spec_playSoundChapter4 */
static void sound_chapter4(const u8 *o, int actor)
{
    /* Objects, their sound and attenuation; `always` plays every frame
     * the last one stopped (no Utils_getRandomBool). */
    static const struct {
        int id;
        u32 sound;
        int attenuation, always;
    } objects[] = {
        { 1250, 0x8004076Fu, 14, 0 }, { 1254, 0x80040770u, 14, 0 }, { 1256, 0x80040770u, 14, 0 },
        { 1344, 0x80040757u, 16, 0 }, { 1391, 0x8004075Cu, 14, 0 }, { 1402, 0x8004075Du, 16, 1 },
        { 1449, 0x8004075Du, 16, 1 }, { 1450, 0x8004075Du, 16, 1 }, { 1405, 0x8004075Eu, 16, 0 },
        { 1408, 0x80040771u, 12, 0 }, { 1424, 0x80040772u, 12, 1 }, { 1428, 0x80040773u, 10, 0 },
        { 1432, 0x80040774u, 12, 0 }, { 1434, 0x80040775u, 12, 0 }, { 1437, 0x80040779u, 10, 0 },
        { 1439, 0x8004077Au, 9, 0 },  { 1440, 0x8004077Au, 9, 0 },  { 1444, 0x8004077Bu, 15, 0 },
        { 1451, 0x8004077Cu, 10, 0 }, { 1456, 0x8004077Du, 10, 0 }, { 1461, 0x8004077Fu, 14, 0 },
        { 1462, 0x80040780u, 14, 0 }, { 1465, 0x80040781u, 20, 0 }, { 1468, 0x80040783u, 16, 0 }
    };
    size_t k;
    int id;

    if (actor != -1) {
        if (actor >= 1 && actor <= 3 && rarely()) {
            chapter_play_sound(0x80040776u + (u32)(actor - 1), 14, actor, 1);
        }
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id == 1455) {
        if (!game_flag_get(358) && rarely()) {
            chapter_play_sound(0x8004077Eu, 10, id, 0);
        }
        return;
    }
    if (id == 1470) {
        /* Two chances, two sounds. */
        if (rarely()) chapter_play_sound(0x8004073Cu, 15, id, 0);
        if (rarely()) chapter_play_sound(0x80040746u, 15, id, 0);
        return;
    }
    for (k = 0; k < sizeof(objects) / sizeof(objects[0]); k++) {
        if (objects[k].id == id) {
            if (objects[k].always || rarely()) {
                chapter_play_sound(objects[k].sound, objects[k].attenuation, id, 0);
            }
            return;
        }
    }
}

/* sntrm.exe 0x4266B0 Spec_chapter4 */
void chapter4_spec(const u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND)
                                    : rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter4(o, actor);
    }
    if (actor == -1) {
        int id = rd_s32(o + OBJ_ID), frame = rd_s32(o + OBJ_FRAME);

        if (id == 1338 && frame == 15) {
            game_flag_set(387);
        } else if (id == 1343 && frame == 6) {
            game_flag_clear(387);
        }
    }
}

/* sntrm.exe 0x426C60 Reaction_chapter4. Item 2's line says whether
 * there is one of it or more. */
void chapter4_reaction(int n)
{
    static const int line[9] = { 61, 64, 66, 67, 68, 69, 70, 78, 77 };
    int k = 0;

    if (n == 1) {
        k = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_COUNT_VALUE) != 1 ? 65 : 64;
    } else if (n >= 0 && n < 9) {
        k = line[n];
    }
    speech_reaction(k);
}
