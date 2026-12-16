/*
 * chapter12.c - chapter 12's code (SCN.016): twelve objects that, once
 * past their second frame with their flag set, start area 1971's script
 * (Spec_chapter12), and the items' line (Reaction_chapter12, shared
 * with chapter 13).
 */

#include "chapter_int.h"
#include "game.h"
#include "scene.h"
#include "script.h"
#include "speech.h"
#include "world.h"

#define AREA_STRIKE 1971

/* sntrm.exe 0x41F410 Spec_chapter12 (Actor_update_41F410_UNUSED in the
 * IDB; g_specFunctions[12]). Its sound half calls an empty routine. */
void chapter12_spec(const u8 *o, int actor)
{
    static const int flags[][2] = {
        { 2484, 809 }, { 2483, 810 }, { 2476, 794 }, { 2475, 795 },
        { 2474, 796 }, { 2473, 797 }, { 2477, 792 }, { 2481, 791 },
        { 2482, 790 }, { 2451, 761 }, { 2429, 760 }, { 2427, 759 }
    };
    size_t k;
    int id;

    if (actor != -1 || o == NULL) {
        return;
    }
    id = rd_s32(o + OBJ_ID);
    for (k = 0; k < sizeof(flags) / sizeof(flags[0]); k++) {
        if (flags[k][0] == id) {
            if (rd_s32(o + OBJ_FRAME) > 1 && game_flag_get(flags[k][1])) {
                int area = world_action_index(AREA_STRIKE);

                if (area >= 0) {
                    script_queue(rd_s32(scene_action(&g_world.file, area) + ACTION_SCRIPT), 0);
                }
                game_flag_clear(flags[k][1]);
            }
            return;
        }
    }
}

/* sntrm.exe 0x41F8F0 Reaction_chapter12 (chapters 12 and 13): no line. */
void chapter12_reaction(int n)
{
    (void)n;
    speech_reaction(0);
}
