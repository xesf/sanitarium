/*
 * chapter6.c - chapter 6's code: sounds (Spec_chapter6), the first
 * ambient sound following actor 2 or 3, and the items' lines
 * (Reaction_chapter6). Its puzzles, the hive machine and its control,
 * are in puzzles/hivemachine.c and puzzles/hivecontrol.c.
 */

#include "chapter.h"
#include "chapter_int.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* sntrm.exe 0x42A760 Spec_playSoundChapter6 */
static void sound_chapter6(const u8 *o, int actor)
{
    static const struct {
        int id;
        u32 sound;
        int attenuation;
    } objects[] = {
        { 2324, 0x80040758u, 14 }, { 2337, 0x80040758u, 14 }, { 2399, 0x80040759u, 12 },
        { 2410, 0x8004075Au, 12 }, { 2418, 0x8004075Bu, 12 }, { 2469, 0x8004074Cu, 12 },
        { 2504, 0x8004074Bu, 12 }
    };
    size_t k;
    int id;

    if (actor != -1) {
        return;
    }
    id = rd_s32(o + OBJ_ID);
    for (k = 0; k < sizeof(objects) / sizeof(objects[0]); k++) {
        if (objects[k].id == id) {
            if (rarely()) {
                chapter_play_sound(objects[k].sound, objects[k].attenuation, id, 0);
            }
            return;
        }
    }
}

/* sntrm.exe 0x42A6C0 Spec_chapter6 */
void chapter6_spec(const u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND)
                                    : rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter6(o, actor);
    }
    if (actor == 2 || actor == 3) {
        /* The first ambient sound comes from where this actor stands. */
        const u8 *a = scene_actor(&g_world.file, actor);
        u8 *s = g_world.file.world + WS_AMBIENT;

        wr_s32(s + AMBIENT_X, rd_s32(a + ACTOR_X2) + rd_s32(a + ACTOR_X1));
        wr_s32(s + AMBIENT_Y, rd_s32(a + ACTOR_Y2) + rd_s32(a + ACTOR_Y1));
    }
}

/* sntrm.exe 0x42A950 Reaction_chapter6 */
void chapter6_reaction(int n)
{
    static const int line[10] = { 59, 81, 60, 84, 88, 54, 74, 139, 97, 121 };

    speech_reaction(n >= 0 && n < 10 ? line[n] : 0);
}
