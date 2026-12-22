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
#include "text.h"

/* SCN.009's objects in the chain (their names in the scene). */
enum {
    OBJ_BUBBLES = 1185,
    OBJ_GLOW = 1186,
    OBJ_DOME = 1187,
    OBJ_RED_LIGHT = 1188,
    OBJ_RING = 1189,
    OBJ_BALL_MOVES_UPRIGHT = 1190,
    OBJ_GEARS_LIGHT_UP = 1191
};

/* The flags that pass along the chain: each is the turn of the object
 * it is named for. */
enum {
    FLAG_GEARS_LIT = 243,
    FLAG_BUBBLES_TURN = 244,
    FLAG_GLOW_TURN = 245,
    FLAG_DOME_TURN = 246,
    FLAG_RED_LIGHT_TURN = 247,
    FLAG_RING_TURN = 248
};

#define PALETTE_LIGHTNING text_own(0x8001003Bu)   /* the scene in the flash */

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
    lightning(PALETTE_LIGHTNING, rd_u32(g_world.file.world + WS_PALETTE));
    if (actor != -1) {
        return;
    }
    switch (rd_s32(o + OBJ_ID)) {
    case OBJ_BUBBLES:
        if (game_flag_get(FLAG_BUBBLES_TURN) && at_last_frame(o)) {
            game_flag_clear(FLAG_BUBBLES_TURN);
            game_flag_set(FLAG_GLOW_TURN);
            start(OBJ_GLOW);
        }
        break;
    case OBJ_GLOW:
        if (!game_flag_get(FLAG_GLOW_TURN)) {
            if (rd_s32(o + OBJ_FRAME) == 1) {
                silence_first_frame(o);
            }
        } else if (at_last_frame(o)) {
            game_flag_clear(FLAG_GLOW_TURN);
            game_flag_set(FLAG_DOME_TURN);
            start(OBJ_DOME);
        }
        break;
    case OBJ_DOME:
        if (game_flag_get(FLAG_DOME_TURN) && at_last_frame(o)) {
            game_flag_clear(FLAG_DOME_TURN);
            game_flag_set(FLAG_RED_LIGHT_TURN);
            start(OBJ_RED_LIGHT);
        }
        break;
    case OBJ_RED_LIGHT:
        if (game_flag_get(FLAG_RED_LIGHT_TURN) && at_last_frame(o)) {
            game_flag_clear(FLAG_RED_LIGHT_TURN);
            game_flag_set(FLAG_RING_TURN);
            start(OBJ_RING);
        }
        break;
    case OBJ_RING:
        if (game_flag_get(FLAG_RING_TURN) && at_last_frame(o)) {
            game_flag_clear(FLAG_RING_TURN);
            start(OBJ_BALL_MOVES_UPRIGHT);
        }
        break;
    case OBJ_BALL_MOVES_UPRIGHT:
        if (rd_s32(o + OBJ_FRAME) == 7) {
            start(OBJ_GEARS_LIGHT_UP);
        } else if (rd_s32(o + OBJ_FRAME) == 1) {
            silence_first_frame(o);
        }
        break;
    case OBJ_GEARS_LIGHT_UP:
        if (at_last_frame(o)) {
            game_flag_set(FLAG_GEARS_LIT);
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
