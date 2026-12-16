/*
 * chapter9.c - chapter 9's code (SCN.013): the three players and the
 * change between them (status 21), the six flags that start one of seven
 * scripts (Spec_chapter9), and the items' lines (Reaction_chapter9).
 */

#include <string.h>

#include "chapter9.h"
#include "chapter_int.h"
#include "actor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "speech.h"
#include "world.h"

/* The scene's graphics (graphicResourceIds) of the change: 3 .. 5 play
 * forwards, 6 .. 8 backwards; 0 .. 2 are the three players' palettes. */
enum {
    G_PALETTE = 0,          /* + player - 1 */
    G_TO_3_FROM_2 = 3,
    G_TO_1_FROM_2 = 4,
    G_TO_1_FROM_3 = 5,
    G_TO_2_FROM_3 = 6,
    G_TO_2_FROM_1 = 7,
    G_TO_3_FROM_1 = 8
};

/* Flags 635, 636, 637: which of them is the player. */
#define FLAG_PLAYER1 635

/* Objects 2514 .. 2519 at frame 3: as many of flags 776 .. 781 as are
 * set pick the area whose script runs. */
#define FLAG_COUNTED 776
#define OBJ_BODY_FIRST 2514     /* "body slides 1" .. "body 6" */
#define OBJ_BODY_LAST 2519
static const int counted_area[7] = { 2524, 2518, 2519, 2520, 2521, 2522, 2523 };

static resource_id graphic(int n)
{
    return rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)n);
}

static void palette(int player)
{
    resource_id id = graphic(G_PALETTE + player - 1);

    wr_u32(g_world.file.world + WS_PALETTE, id);
    screen_load_palette(id);
}

/* Actor `a` shows the change in `g`, from its first frame or (`last`)
 * from its last. */
static void change_graphic(int a, int g, int last)
{
    u8 *p = scene_actor(&g_world.file, a);
    int count = graphic_frame_count(graphic(g));

    wr_u32(p + ACTOR_RESOURCE, graphic(g));
    wr_s32(p + ACTOR_FRAME_COUNT, count);
    wr_s32(p + ACTOR_FRAME, last ? count - 1 : 0);
}

/* sntrm.exe 0x409270 Actor_updatePlayerChapter9 (read from the
 * disassembly: the pseudocode loses actor 2's field at 0x502BDC and
 * passes the player to GraphicResource_getFrameCount, where the code
 * passes the new graphic). */
void chapter9_change_player(int next)
{
    int player = g_world.player;

    if (rd_u32(g_world.file.world + WS_CHAPTER) != 9) {
        return;
    }
    g_world.next_player = next;
    if (player == 1 && (next == 2 || next == 3)) {
        change_graphic(1, next == 2 ? G_TO_2_FROM_1 : G_TO_3_FROM_1, 1);
    } else if (player == 2 && (next == 1 || next == 3)) {
        change_graphic(2, next == 1 ? G_TO_1_FROM_2 : G_TO_3_FROM_2, 0);
    } else if (player == 3 && (next == 1 || next == 2)) {
        change_graphic(3, next == 1 ? G_TO_1_FROM_3 : G_TO_2_FROM_3, next == 2);
    }
    actor_update_status(player, ACTOR_STATUS_21);
}

/* sntrm.exe 0x40C250 Actor_updateStatus21: the forward changes switch
 * the palette half way, the backward ones on every frame (and again half
 * way); at the end the new one is the player. */
void chapter9_status21(int index)
{
    u8 *p = scene_actor(&g_world.file, index);
    resource_id g = rd_u32(p + ACTOR_RESOURCE);
    int frame = rd_s32(p + ACTOR_FRAME), count = rd_s32(p + ACTOR_FRAME_COUNT);

    if (g == graphic(G_TO_3_FROM_2) || g == graphic(G_TO_1_FROM_2) || g == graphic(G_TO_1_FROM_3)) {
        if (frame < count - 1) {
            wr_s32(p + ACTOR_FRAME, ++frame);
            if (frame == count / 2) {
                palette(g_world.next_player);
            }
            return;
        }
    } else if (frame > 0) {
        wr_s32(p + ACTOR_FRAME, --frame);
        palette(g_world.next_player);
        return;
    }
    world_change_player(g_world.next_player);
    actor_update_status(index, ACTOR_STATUS_ENABLED);
    g_world.next_player = -1;
}

void chapter9_take_place(int index)
{
    const u8 *from = scene_actor(&g_world.file, g_world.player);
    u8 *to = scene_actor(&g_world.file, index);
    int k;

    actor_set_position(index, rd_s32(from + ACTOR_X1) + rd_s32(from + ACTOR_X2),
                       rd_s32(from + ACTOR_Y1) + rd_s32(from + ACTOR_Y2),
                       rd_s32(from + ACTOR_DIRECTION), 0);
    script_actor_hide(g_world.player);
    memmove(to + ACTOR_REACTIONS, from + ACTOR_REACTIONS, 8 * 4);
    if (index >= 1 && index <= 3) {
        palette(index);
        for (k = 1; k <= 3; k++) {
            if (k == index) {
                game_flag_set(FLAG_PLAYER1 + k - 1);
            } else {
                game_flag_clear(FLAG_PLAYER1 + k - 1);
            }
        }
    }
    script_actor_show(index);
    g_world.player = index;
}

/* sntrm.exe 0x42FBA0 Spec_chapter9: its sound half is an empty routine
 * (nullsub_2). */
void chapter9_spec(const u8 *o, int actor)
{
    int id, k, n = 0;

    if (actor != -1) {
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id < OBJ_BODY_FIRST || id > OBJ_BODY_LAST || rd_s32(o + OBJ_FRAME) != 3) {
        return;
    }
    for (k = 0; k < 6; k++) {
        n += game_flag_get(FLAG_COUNTED + k) != 0;
    }
    k = world_action_index(counted_area[n]);
    if (k >= 0) {
        script_queue(rd_s32(scene_action(&g_world.file, k) + ACTION_SCRIPT), 0);
    }
}

/* sntrm.exe 0x42FD10 Reaction_chapter9 */
void chapter9_reaction(int n)
{
    static const int line[10] = { 284, 285, 286, 329, 330, 331, 332, 322, 0, 465 };

    speech_reaction(n >= 0 && n < 10 ? line[n] : 0);
}
