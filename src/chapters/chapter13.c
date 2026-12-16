/*
 * chapter13.c - chapter 13's code (SCN.017): a countdown object and
 * nine switches that, each while Max stands on one of its areas, start
 * a script (Spec_chapter13). Its items' line is chapter 12's.
 */

#include "chapter_int.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "script.h"
#include "world.h"

enum {
    FLAG_DONE = 1122,       /* the countdown is over (or stopped) */
    FLAG_TIME_UP = 1121,
    OBJECT_COUNTDOWN = 2859,
    AREA_TIME_UP = 2578
};

/* sntrm.exe 0x4468F8 .. 0x446AF0: for each switch object, the areas
 * (by id, 0 ended in the exe) where Max sets it off, and the area whose
 * script it starts. */
static const struct {
    int object, script_area;
    int areas[15];
} s_switches[9] = {
    { 2876, 2237, { 2292, 2299, 2301, 2302, 2303, 2304, 2306, 2307, 2310, 2311, 2312, 2313, 2314 } },
    { 2877, 2237, { 2291, 2294, 2295, 2296, 2297, 2298, 2300, 2301, 2306, 2309, 2311, 2313, 2316 } },
    { 2878, 2237, { 2292, 2296, 2297, 2299, 2302, 2303, 2304, 2305, 2307, 2309, 2310 } },
    { 2892, 2329, { 2291, 2292, 2294, 2295, 2299, 2302, 2303, 2305, 2309, 2311, 2312, 2315 } },
    { 2893, 2329, { 2293, 2294, 2296, 2297, 2298, 2300, 2302, 2306, 2307, 2309, 2311, 2313, 2316 } },
    { 2894, 2329, { 2296, 2297, 2299, 2300, 2302, 2304, 2305, 2307, 2309, 2310, 2314, 2315 } },
    { 2895, 2331, { 2295, 2297, 2298, 2300, 2302, 2304, 2305, 2309, 2310, 2312, 2313, 2314 } },
    { 2896, 2331, { 2292, 2293, 2294, 2295, 2296, 2301, 2302, 2303, 2304, 2305, 2306, 2313, 2314, 2315 } },
    { 2897, 2331, { 2293, 2296, 2297, 2298, 2299, 2300, 2302, 2304, 2306, 2307, 2309, 2310, 2311 } }
};

static void queue_area(int id)
{
    int area = world_action_index(id);

    if (area >= 0) {
        script_queue(rd_s32(scene_action(&g_world.file, area) + ACTION_SCRIPT), 0);
    }
}

/* sntrm.exe 0x41F900 Spec_chapter13 (Actor_update_41F900_UNUSED in the
 * IDB; g_specFunctions[13]). Its sound half calls an empty routine. */
void chapter13_spec(u8 *o, int actor)
{
    int id, k;

    if (actor != -1 || o == NULL || game_flag_get(FLAG_DONE)) {
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id == OBJECT_COUNTDOWN) {
        /* Every 50 frames (g_sceneFrameCounter) a step; at 59 time is up:
         * the scene's own script is taken off the queue (Script_
         * updateQueue with the script's index, as the original does). */
        if (g_world.frames % 50 != 0) {
            return;
        }
        if (rd_s32(o + OBJ_FRAME) >= 59) {
            game_flag_set(FLAG_TIME_UP);
            wr_s32(o + OBJ_FRAME, 0);
            script_unlink(rd_s32(g_world.file.world + WS_SCENE_SCRIPT));
            queue_area(AREA_TIME_UP);
        } else if (rd_s32(o + OBJ_FRAME) < graphic_frame_count(rd_u32(o + OBJ_RESOURCE))) {
            wr_s32(o + OBJ_FRAME, rd_s32(o + OBJ_FRAME) + 1);
        }
        return;
    }
    for (k = 0; k < 9; k++) {
        if (s_switches[k].object == id) {
            int area, here, a;

            if (rd_s32(o + OBJ_FRAME) != 0) {
                return;
            }
            /* actors[0].actionIdx3: the area actor 0 is in. */
            area = rd_s32(scene_actor(&g_world.file, 0) + ACTOR_AREA);
            if (area < 0) {
                return;
            }
            here = rd_s32(scene_action(&g_world.file, area) + ACTION_ID);
            for (a = 0; a < 15 && s_switches[k].areas[a] != 0; a++) {
                if (s_switches[k].areas[a] == here) {
                    queue_area(s_switches[k].script_area);
                    return;
                }
            }
            return;
        }
    }
}
