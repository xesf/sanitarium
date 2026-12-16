/*
 * chapter3.c - chapter 3's code: sounds (Spec_chapter3) and the items'
 * lines (Reaction_chapter3). Its puzzle, the pipes, is in
 * puzzles/pipes.c.
 */

#include "actor.h"
#include "chapter.h"
#include "chapter_int.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* sntrm.exe 0x426380 Spec_playSoundChapter3 */
static void sound_chapter3(const u8 *o, int actor)
{
    if (actor == -1) {
        int id = rd_s32(o + OBJ_ID);

        switch (id) {
        case 816:
        case 825:
            if (rarely()) chapter_play_sound(0x80040767u, 17, id, 0);
            break;
        case 803:
            /* abs(rand()) & 1, with the sign of rand() (never negative). */
            if (rarely()) chapter_play_sound(0x80040768u + (u32)(game_rand() & 1), 14, id, 0);
            break;
        case 802:
        case 861:
            if (rarely()) chapter_play_sound(0x8004076Au, 18, id, 0);
            break;
        case 838:
        case 844:
            if (rarely()) chapter_play_sound(0x8004076Bu, 15, id, 0);
            break;
        case 839:
        case 845:
            if (rarely()) chapter_play_sound(0x8004076Cu, 15, id, 0);
            break;
        case 840:
            if (rarely()) chapter_play_sound(0x8004076Du, 8, id, 0);
            break;
        default:
            break;
        }
        return;
    }
    switch (actor) {
    case 1:
        if (actor_idle_with_line(1) && rd_s32(scene_actor(&g_world.file, 1) + ACTOR_FRAME) == 0) {
            chapter_play_sound(0x80040745u, 22, 1, 1);
        }
        break;
    case 2:
        if (actor_idle_with_line(2) && rd_s32(scene_actor(&g_world.file, 2) + ACTOR_FRAME) == 1) {
            chapter_play_sound(0x80040764u, 16, 2, 1);
        }
        break;
    case 3:
        if (rarely()) chapter_play_sound(0x80040765u, 17, 3, 1);
        break;
    case 4:
        if (rarely()) chapter_play_sound(0x80040766u, 17, 4, 1);
        break;
    case 5:
        if (rarely()) chapter_play_sound(0x8004076Eu, 15, 5, 1);
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x426320 Spec_chapter3: only the sounds. */
void chapter3_spec(const u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND)
                                    : rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound)) && PERFORMANCE > 2) {
        sound_chapter3(o, actor);
    }
}

/* sntrm.exe 0x426620 Reaction_chapter3: the line for item n. Past the
 * list the original plays line n itself. */
void chapter3_reaction(int n)
{
    static const int line[6] = { 170, 182, 181, 172, 171, 169 };

    speech_reaction(n >= 0 && n < 6 ? line[n] : n);
}
