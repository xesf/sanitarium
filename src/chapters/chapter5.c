/*
 * chapter5.c - chapter 5's code (SCN.009): the lightning over the
 * scene, a chain of objects that start one another (Spec_chapter5), and
 * item 1's line (Reaction_chapter5). Its puzzles, the wheel and the
 * three boards, are in puzzles/wheel.c and puzzles/boards.c.
 */

#include "chapter.h"
#include "chapter_int.h"
#include "chapter5.h"
#include "game.h"
#include "scene.h"
#include "screen.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

/* g_special_palette_flag (0x456960), g_special_chapter5_counter
 * (0x456964), g_special_paletteTick2 (0x456968) and _Tick1 (0x45696C),
 * all 0 in the exe. */
static struct {
    int thunder;        /* the flash is over, the thunder to come */
    int counter;        /* counts calls from the flash's start */
    u32 thunder_tick;
    u32 next_tick;
} s;

void chapter5_lightning_reset(void)
{
    s.thunder = 0;
    s.counter = 0;
    s.thunder_tick = 0;
    s.next_tick = 0;
}

/* sntrm.exe 0x4290F0 Spec_setPaletteGamma: lightning. Every 5 s, one
 * chance in 5 that the scene flashes to `flash`; the count goes on with
 * each call (each object and actor, each frame) and the palette changes
 * at 500, 1000 and 1500. 1 to 2 s later, a thunder (ambient sound 2 to
 * 6). */
static void lightning(resource_id flash, resource_id normal)
{
    if (s.thunder) {
        if (s.thunder_tick < g_world.tick) {
            int k = game_rand() % 5 + 2;

            s.thunder = 0;
            sound_play(rd_u32(g_world.file.world + WS_AMBIENT + (u32)k * AMBIENT_RECORD_SIZE
                              + AMBIENT_RESOURCE),
                       0, g_sound_ambient_volume, 0);
            s.next_tick = g_world.tick + 5000;
        }
        return;
    }
    switch (s.counter) {
    case 500:
        screen_load_palette(normal);
        s.counter++;
        break;
    case 1000:
        screen_load_palette(flash);
        s.counter++;
        break;
    case 1500:
        screen_load_palette(normal);
        s.counter = 0;
        s.thunder = 1;
        s.thunder_tick = g_world.tick + (u32)(game_rand() % 1000) + 1000;
        break;
    default:
        if (s.counter > 0) {
            s.counter++;
        } else if (s.next_tick < g_world.tick) {
            if (game_rand() % 100 >= 20) {
                s.next_tick = g_world.tick + 5000;
            } else {
                screen_load_palette(flash);
                s.counter = 1;
            }
        }
        break;
    }
}

static int at_last_frame(const u8 *o)
{
    return rd_s32(o + OBJ_FRAME) == rd_s32(o + OBJ_FRAME_COUNT) - 1;
}

static void start(int id)
{
    world_object_start(id, rd_u32(world_object_by_id(id) + OBJ_FLAGS));
}

/* Frame 1: the object's first frame sound forgotten (its resource,
 * frame and flag fields), so it sounds once only. */
static void silence_first_frame(u8 *o)
{
    wr_u32(o + OBJ_FRAME_SOUNDS, 0);
    wr_u32(o + OBJ_FRAME_SOUNDS + 4, 0);
    wr_u32(o + OBJ_FRAME_SOUNDS + 8, 0);
}

/* sntrm.exe 0x428DC0 Spec_chapter5. Its sounds (a null routine) play
 * nothing. Objects 1185 to 1190 each start the next at their last frame
 * while flags 244 to 248 pass along; 1190 starts 1191 at frame 7, and
 * 1191's last frame sets flag 243. */
void chapter5_spec(u8 *o, int actor)
{
    lightning(0x8001003Bu, rd_u32(g_world.file.world + WS_PALETTE));
    if (actor != -1) {
        return;
    }
    switch (rd_s32(o + OBJ_ID)) {
    case 1185:
        if (game_flag_get(244) && at_last_frame(o)) {
            game_flag_clear(244);
            game_flag_set(245);
            start(1186);
        }
        break;
    case 1186:
        if (!game_flag_get(245)) {
            if (rd_s32(o + OBJ_FRAME) == 1) {
                silence_first_frame(o);
            }
        } else if (at_last_frame(o)) {
            game_flag_clear(245);
            game_flag_set(246);
            start(1187);
        }
        break;
    case 1187:
        if (game_flag_get(246) && at_last_frame(o)) {
            game_flag_clear(246);
            game_flag_set(247);
            start(1188);
        }
        break;
    case 1188:
        if (game_flag_get(247) && at_last_frame(o)) {
            game_flag_clear(247);
            game_flag_set(248);
            start(1189);
        }
        break;
    case 1189:
        if (game_flag_get(248) && at_last_frame(o)) {
            game_flag_clear(248);
            start(1190);
        }
        break;
    case 1190:
        if (rd_s32(o + OBJ_FRAME) == 7) {
            start(1191);
        } else if (rd_s32(o + OBJ_FRAME) == 1) {
            silence_first_frame(o);
        }
        break;
    case 1191:
        if (at_last_frame(o)) {
            game_flag_set(243);
        }
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x429270 Reaction_chapter5 */
void chapter5_reaction(int n)
{
    speech_reaction(n == 0 ? 197 : 0);
}
