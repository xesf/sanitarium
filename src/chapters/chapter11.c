/*
 * chapter11.c - chapter 11's code (SCN.015): the fight in the dark.
 *
 * Max (actor 0) walks through a field where creatures rise: actors 10
 * to 13 come out of the ground near him (status 12), wait (14), close
 * in, and bite (15); actors 2 to 8, 16 and 17 drop from above and burst
 * where they land. A click on a creature in reach swings at it (the
 * player's status 15); three bites (WS_HITS) and Max falls (17), the
 * scene fades, and he wakes again (actor 1, the spec's actor half).
 * Object 1899 runs it all each frame while flag 708 is set.
 */

#include <math.h>
#include <stdlib.h>

#include "chapter_int.h"
#include "chapter11.h"
#include "actor.h"
#include "cursor.h"
#include "game.h"
#include "polygon.h"
#include "scene.h"
#include "script.h"
#include "sound.h"
#include "speech.h"
#include "walk.h"
#include "world.h"

/* Chapter 11's part of the world record (g_scene at 0x45AB20 in the
 * IDB; these are g_scene + offset). */
enum {
    WS_HITS = 0xE848C,          /* field_E848C: bites taken, 3 is a fall */
    WS_WAKE_TIMER = 0xE8490,    /* field_E8490: -666 unset, else ms */
    WS_LIGHT_CYCLE = 0xE8494,   /* field_E8494: 0 .. 2, which light next */
    WS_TARGET = 0xE849C,        /* field_E849C: the actor clicked, 666 area */
    WS_TICKS = 0xE84A0,         /* tickValueArray[n]: when actor n moves */
    WS_SWINGS = 0xE8518,        /* field_E8518: swings at area 1670 */
    WS_FALL_TICKS = 0xE851C,    /* tickCountArray[n]: when a faller drops */
    WS_FALL_Y = 0xE8594,        /* field_E8594[n]: where a faller lands */
    WS_WAKE_AT = 0xE865C        /* tickCount01: when Max wakes up */
};

#define UNSET -666
#define TARGET_AREA 666     /* WS_TARGET: area 1670 was clicked */
#define REACH 75            /* a bite or a swing lands within this */

/* Flags */
enum {
    FLAG_AWAKE = 560,
    FLAG_STAGGER = 561,
    FLAG_STAGGER_BLOCK = 562,
    FLAG_LIGHT_NEXT = 565,
    FLAG_LIGHT_FADE = 566,
    FLAG_LIGHT_0 = 567,
    FLAG_LIGHT_1 = 568,
    FLAG_LIGHT_2 = 569,
    FLAG_LIGHT_FLICKER = 570,
    FLAG_LIGHT_FLAP = 572,
    FLAG_SWING = 582,
    FLAG_SWING_AREA = 583,
    FLAG_FIELD = 708,
    FLAG_ITEMS = 1099,
    FLAG_564 = 564,             /* set by script 4; cleared as the flicker ends */
    FLAG_596 = 596,             /* set as OBJECT_FADE plays through */
    FLAG_DEAD_10 = 563,         /* a rising creature struck: actors 10 .. 13 */
    FLAG_DEAD_11 = 724,
    FLAG_DEAD_12 = 727,
    FLAG_DEAD_13 = 730
};

/* Actors, by their roles here */
enum {
    ACTOR_MAX = 0,
    ACTOR_GETTING_UP = 1,       /* Max getting up after a fall */
    ACTOR_DROPPER_FIRST = 2,    /* 2 .. 8, 16 and 17 drop from above */
    ACTOR_DROPPER_LAST = 8,
    ACTOR_ITEMS = 9,            /* holds the items */
    ACTOR_RISER_FIRST = 10,     /* 10 .. 15 come out of the ground */
    ACTOR_RISER_LAST = 15,
    ACTOR_DROPPER_16 = 16,
    ACTOR_DROPPER_17 = 17
};

/* Objects and areas */
enum {
    OBJECT_FIELD = 1899,
    OBJECT_SWING = 1997,
    OBJECT_FADE = 1958,
    OBJECT_FLICKER_END = 1956,
    OBJECT_LIGHTS = 1959,
    OBJECT_BEAM_0 = 1960,
    OBJECT_BEAM_1 = 1961,
    OBJECT_BEAM_2 = 1962,
    OBJECT_FLAP = 1957,
    AREA_BEAM_0 = 1591,
    AREA_BEAM_1 = 1590,
    AREA_BEAM_2 = 1589,
    AREA_WAKE = 1574,
    AREA_SWING = 1670
};

/* Scene sounds (WS_SOUNDS) */
enum {
    SOUND_FALL = 0,
    SOUND_BURST = 1,
    SOUND_SWING = 2,
    SOUND_HUM_0 = 3,    /* 3 .. 5: by WS_HITS */
    SOUND_RISE = 6
};

/* sntrm.exe 0x446820 actorRects: where each creature may rise or land
 * (left, top, right, bottom). */
static const int s_rects[13][4] = {
    { 1100, 150, 1130, 245 }, { 848, 161, 884, 216 }, { 861, 334, 884, 413 },
    { 600, 193, 621, 229 },   { 805, 156, 957, 225 }, { 641, 162, 791, 226 },
    { 695, 159, 808, 213 },   { 925, 158, 1054, 224 }, { 1158, 162, 1293, 248 },
    { 1319, 218, 1469, 351 }, { 430, 351, 508, 407 }, { 762, 339, 864, 398 },
    { 962, 328, 1080, 373 }
};

/* g_actor_tickCount (0x4468F0, -1): when actor 1 stands up after a fall. */
static int s_rise_at = -1;
/* dword_4563A0: object 1957's step, +1 or -1 (0 until Game_reset). */
static int s_flap_step;

static u8 *world(void) { return g_world.file.world; }
static int ws(int off) { return rd_s32(world() + off); }
static void ws_set(int off, int v) { wr_s32(world() + off, v); }
static int get(int i, int off) { return rd_s32(scene_actor(&g_world.file, i) + off); }
static void set(int i, int off, int v) { wr_s32(scene_actor(&g_world.file, i) + off, v); }
static int visible(int i) { return (get(i, ACTOR_FLAGS) & ACTOR_VISIBLE) != 0; }
static int feet_x(int i) { return get(i, ACTOR_X1) + get(i, ACTOR_X2); }
static int feet_y(int i) { return get(i, ACTOR_Y1) + get(i, ACTOR_Y2); }
static int now(void) { return (int)g_world.tick; }
static int flag_clear(int f) { return !game_flag_get(f); }
/* Game_getTick() > t, unsigned as the original compares: -666 (unset)
 * is never due. */
static int due(int t) { return (u32)now() > (u32)t; }

static resource_id scene_sound(int n)
{
    return rd_u32(world() + WS_SOUNDS + 4 * (u32)n);
}

static void sfx(int n, int quieter)
{
    sound_play(scene_sound(n), 0, g_sound_sfx_volume - quieter, 0);
}

/* sntrm.exe 0x420040 Actor_distance */
static int distance(int x1, int y1, int x2, int y2)
{
    return (int)sqrt((double)((y1 - y2) * (y1 - y2) + (x1 - x2) * (x1 - x2)));
}

static int player_status(void)
{
    return get(g_world.player, ACTOR_STATUS);
}

/* A bite: Max staggers (16), the hum stops, and he cries out. */
static void bitten(void)
{
    int n;

    actor_update_status(ACTOR_MAX, ACTOR_STATUS_16);
    ws_set(WS_HITS, ws(WS_HITS) + 1);
    for (n = SOUND_HUM_0; n < SOUND_HUM_0 + 3; n++) {
        sound_stop(scene_sound(n));
    }
    speech_play_player(131);
}

/* sntrm.exe 0x41F230 Actor_updateCoordinates: unless actor 1 is up, a
 * creature drifts up or down towards (x, y) by up to 5 pixels. */
static void drift(int x, int y, int i)
{
    int ax = feet_x(i), ay = feet_y(i), dy = abs(ay - y), dir;

    (void)x;
    if (visible(ACTOR_GETTING_UP)) {
        return;
    }
    if (dy > 5) {
        dy = 5;
    }
    if (ay - y > 0) {
        dir = 0;
    } else if (y - ay > 0) {
        dir = 4;
    } else {
        return;
    }
    if (actor_can_move(i, ax, ay, dir, dy + 3, 0)) {
        set(i, ACTOR_X1, get(i, ACTOR_X1) + walk_delta[dir][0] * (dy - 1));
        set(i, ACTOR_Y1, get(i, ACTOR_Y1) + walk_delta[dir][1] * (dy - 1));
    }
}

/* sntrm.exe 0x41EDD0 Actor_updateStatus12_Chapter11_Distance (named
 * _UNUSED in the IDB; object 1899 calls it): a creature of 10 .. 13
 * rises somewhere in `r`, at least 40 from Max, once its time comes. */
static void rise(int i, int when, int risen, int dead, const int *r)
{
    int x, y;

    if (!game_flag_get(when) || !flag_clear(dead) || game_flag_get(risen)
        || !due(ws(WS_TICKS + 4 * (i + 10)))) {
        return;
    }
    set(i, ACTOR_X1, r[0] + game_rand() % (r[2] - r[0]) - get(i, ACTOR_X2));
    set(i, ACTOR_Y1, r[1] + game_rand() % (r[3] - r[1]) - get(i, ACTOR_Y2));
    x = feet_x(i);
    y = feet_y(i);
    if (distance(feet_x(g_world.player), feet_y(g_world.player), x, y) > 40) {
        ws_set(WS_TICKS + 4 * (i + 10), 0);
        script_actor_show(i);
        actor_update_status(i, ACTOR_STATUS_12);
        set(i, ACTOR_FRAME, 0);
        game_flag_set(risen);
    }
}

/* sntrm.exe 0x41EF20 Actor_updateStatus12_Chapter11_Distance2 (named
 * _UNUSED in the IDB; object 1899 calls it): a creature of 2 .. 8, 16
 * and 17 drops into `r` from 160 above, falls 27 a frame, and bursts
 * where it lands, biting Max if he is within 30. */
static void drop(int i, int ready, int start, int fallen, int landed, const int *r)
{
    if (!flag_clear(ready) || !game_flag_get(start)) {
        return;
    }
    if (flag_clear(fallen)) {
        int y;

        ws_set(WS_FALL_TICKS + 4 * i, now() + 1500);
        set(i, ACTOR_X1, r[0] + game_rand() % (r[2] - r[0]) - get(i, ACTOR_X2));
        y = game_rand() % (r[3] - r[1]) - get(i, ACTOR_Y2) + r[1];
        set(i, ACTOR_Y1, y);
        ws_set(WS_FALL_Y + 4 * i, y);
        set(i, ACTOR_Y1, y - 160);
        actor_update_status(i, ACTOR_STATUS_14);
        sfx(SOUND_FALL, 10);
        game_flag_set(fallen);
        script_actor_show(i);
        return;
    }
    if (!due(ws(WS_FALL_TICKS + 4 * i))) {
        return;
    }
    if (flag_clear(landed)) {
        game_flag_set(landed);
        set(i, ACTOR_FRAME, 0);
        actor_update_status(i, ACTOR_STATUS_12);
        if (i >= ACTOR_DROPPER_LAST && i <= ACTOR_ITEMS) {
            set(i, ACTOR_KIND, 1);
        }
        set(i, ACTOR_Y1, 0);
        return;
    }
    if (get(i, ACTOR_Y1) <= ws(WS_FALL_Y + 4 * i)) {
        set(i, ACTOR_Y1, get(i, ACTOR_Y1) + 27);
        set(i, ACTOR_FRAME, (get(i, ACTOR_FRAME) + 1) % get(i, ACTOR_FRAME_COUNT));
    } else if (get(i, ACTOR_STATUS) == ACTOR_STATUS_15) {
        int f = (get(i, ACTOR_FRAME) + 1) % get(i, ACTOR_FRAME_COUNT);

        set(i, ACTOR_FRAME, f);
        if (f == get(i, ACTOR_FRAME_COUNT) - 1) {
            script_actor_hide(i);
        }
    } else {
        set(i, ACTOR_KIND, 3);
        sfx(SOUND_BURST, 10);
        actor_update_status(i, ACTOR_STATUS_15);
        set(i, ACTOR_FRAME, 4);
        if (distance(feet_x(g_world.player), feet_y(g_world.player), feet_x(i), feet_y(i)) < 30) {
            bitten();
        }
    }
}

/* Objects 1960 .. 1962: while a beam is on (its object animating), Max
 * in its area is struck; at frame 15 the next light comes on. */
static void beam(u8 *o, int area_id, int light, int needs_first)
{
    int area = world_action_index(area_id), frame;
    const u8 *poly = area >= 0
                         ? scene_polygon(&g_world.file,
                                         rd_s32(scene_action(&g_world.file, area) + ACTION_POLYGON))
                         : NULL;
    int s = player_status();

    if (poly != NULL && polygon_contains(poly, feet_x(g_world.player), feet_y(g_world.player)) > 0
        && (s == ACTOR_STATUS_12 || s == ACTOR_STATUS_15 || s == ACTOR_STATUS_14)) {
        bitten();
    }
    frame = rd_s32(o + OBJ_FRAME) + 1;
    wr_s32(o + OBJ_FRAME, frame);
    if (frame == 15 && (!needs_first || flag_clear(FLAG_LIGHT_0))) {
        u8 *lights = world_object_by_id(OBJECT_LIGHTS);

        if (lights != NULL) {
            wr_s32(lights + OBJ_FRAME, rd_s32(lights + OBJ_FRAME) + 1);
        }
    }
    if (rd_s32(o + OBJ_FRAME) >= rd_s32(o + OBJ_FRAME_COUNT)) {
        game_flag_clear(light);
        wr_s32(o + OBJ_FRAME, 0);
    }
}

static void field(void)
{
    static const struct {
        int actor, when, risen, dead, rect;
    } risers[4] = {
        { 10, 557, 558, 563, 0 }, { 11, 722, 723, 724, 1 },
        { 12, 725, 726, 727, 2 }, { 13, 728, 729, 730, 3 }
    };
    static const struct {
        int actor, ready, start, fallen, landed, rect;
    } droppers[9] = {
        { 2, 597, 598, 599, 600, 6 },  { 3, 684, 685, 686, 687, 7 },
        { 4, 688, 689, 690, 691, 8 },  { 5, 692, 693, 694, 695, 9 },
        { 6, 696, 697, 698, 699, 10 }, { 7, 700, 701, 702, 703, 11 },
        { 8, 704, 705, 706, 707, 12 }, { 16, 1054, 1055, 1056, 1057, 4 },
        { 17, 1058, 1059, 1060, 1061, 5 }
    };
    int k;

    if (visible(ACTOR_MAX) && game_flag_get(FLAG_FIELD)) {
        int hits = ws(WS_HITS);

        if (!sound_is_playing(speech_sound())) {
            game_flag_clear(GAME_FLAG_SPEECH_HELD);
        }
        if (hits >= 0 && hits <= 2 && !sound_is_playing(scene_sound(SOUND_HUM_0 + hits))) {
            sound_play(scene_sound(SOUND_HUM_0 + hits), 0, g_sound_sfx_volume, 0);
        }
    }
    if (flag_clear(FLAG_ITEMS)) {
        game_flag_set(FLAG_ITEMS);
        set(ACTOR_ITEMS, ACTOR_REACTIONS, 1);
        set(ACTOR_ITEMS, ACTOR_REACTIONS + 4, 2);
        set(ACTOR_ITEMS, ACTOR_REACTIONS + 8, 3);
    }
    if (game_flag_get(FLAG_STAGGER) && flag_clear(FLAG_STAGGER_BLOCK)) {
        int s = player_status();

        if (s != ACTOR_STATUS_16 && s != ACTOR_STATUS_17 && s != ACTOR_STATUS_15
            && s != ACTOR_STATUS_13) {
            actor_update_status(ACTOR_MAX, ACTOR_STATUS_15);
        }
        game_flag_clear(FLAG_STAGGER);
    }
    if (s_rise_at != -1 && due(s_rise_at)) {
        s_rise_at = -1;
        script_actor_show(ACTOR_GETTING_UP);
        set(ACTOR_GETTING_UP, ACTOR_X1, feet_x(ACTOR_MAX) - get(ACTOR_GETTING_UP, ACTOR_X2));
        set(ACTOR_GETTING_UP, ACTOR_Y1, feet_y(ACTOR_MAX) - get(ACTOR_GETTING_UP, ACTOR_Y2));
        actor_update_status(ACTOR_GETTING_UP, ACTOR_STATUS_12);
    }
    for (k = 0; k < 4; k++) {
        rise(risers[k].actor, risers[k].when, risers[k].risen, risers[k].dead,
             s_rects[risers[k].rect]);
    }
    for (k = 0; k < 9; k++) {
        drop(droppers[k].actor, droppers[k].ready, droppers[k].start, droppers[k].fallen,
             droppers[k].landed, s_rects[droppers[k].rect]);
    }
}

/* sntrm.exe 0x41D900 Spec_chapter11 (Actor_updateStatus12_Chapter11_
 * Actor1_PARTIAL in the IDB). Its sound half calls an empty routine. */
void chapter11_spec(u8 *o, int actor)
{
    int frame;

    if (actor != -1) {
        /* Actor 1: Max getting up after a fall, while actor 0 is away. */
        if (actor == ACTOR_GETTING_UP && !visible(ACTOR_MAX)) {
            if (flag_clear(FLAG_AWAKE)) {
                set(ACTOR_GETTING_UP, ACTOR_FRAME, (get(ACTOR_GETTING_UP, ACTOR_FRAME) + 1) % get(ACTOR_GETTING_UP, ACTOR_FRAME_COUNT));
            }
            if (due(ws(WS_WAKE_AT)) && get(ACTOR_GETTING_UP, ACTOR_FRAME) == 0
                && flag_clear(FLAG_AWAKE)) {
                game_flag_set(FLAG_AWAKE);
                script_actor_hide(ACTOR_GETTING_UP);
                actor_update_status(ACTOR_GETTING_UP, ACTOR_STATUS_ENABLED);
                actor_update_status(ACTOR_MAX, ACTOR_STATUS_ENABLED);
                ws_set(WS_HITS, 0);
                script_queue(rd_s32(scene_action(&g_world.file, world_action_index(AREA_WAKE))
                                    + ACTION_SCRIPT), 1);
            }
        }
        return;
    }
    frame = rd_s32(o + OBJ_FRAME);
    switch (rd_s32(o + OBJ_ID)) {
    case OBJECT_FIELD:
        field();
        break;
    case OBJECT_SWING:
        wr_s32(o + OBJ_FRAME, ++frame);
        if (frame == 4) {
            if (ws(WS_SWINGS) <= 2) {
                wr_s32(o + OBJ_FRAME, 0);
                game_flag_clear(FLAG_SWING);
                game_flag_set(FLAG_LIGHT_NEXT);
            } else {
                game_flag_clear(FLAG_SWING);
                game_flag_set(FLAG_LIGHT_FADE);
            }
        }
        break;
    case OBJECT_FADE:
        if (frame == rd_s32(o + OBJ_FRAME_COUNT) - 1) {
            game_flag_clear(FLAG_LIGHT_FADE);
            game_flag_set(FLAG_596);
        } else if (frame == 40) {
            game_flag_set(GAME_FLAG_SPEECH_HELD);
            speech_play_player(134);
        }
        break;
    case OBJECT_FLICKER_END:
        wr_s32(o + OBJ_FRAME, ++frame);
        if (frame >= rd_s32(o + OBJ_FRAME_COUNT)) {
            game_flag_clear(FLAG_564);
            speech_play_player(0);
            wr_s32(o + OBJ_FRAME, 0);
            game_flag_set(FLAG_LIGHT_NEXT);
            ws_set(WS_WAKE_TIMER, UNSET);
        }
        break;
    case OBJECT_LIGHTS:
        if (frame != 9) {
            wr_s32(o + OBJ_FRAME, ++frame);
        }
        if (frame == 8) {
            int cycle = ws(WS_LIGHT_CYCLE);

            sound_play(rd_u32(o + OBJ_FRAME_SOUNDS), 0, g_sound_sfx_volume, 0);
            switch (cycle) {
            case 0: game_flag_set(FLAG_LIGHT_0); break;
            case 1: game_flag_set(FLAG_LIGHT_1); break;
            case 3:
                game_flag_set(FLAG_LIGHT_0);
                game_flag_set(FLAG_LIGHT_1);
                game_flag_set(FLAG_LIGHT_2);
                break;
            case 2: game_flag_set(FLAG_LIGHT_2); break;
            default: break;
            }
            ws_set(WS_LIGHT_CYCLE, cycle + 1 > 2 ? 0 : cycle + 1);
        }
        if (rd_s32(o + OBJ_FRAME) >= rd_s32(o + OBJ_FRAME_COUNT)) {
            game_flag_clear(FLAG_LIGHT_FLICKER);
            wr_s32(o + OBJ_FRAME, 0);
            game_flag_set(FLAG_LIGHT_NEXT);
        }
        break;
    case OBJECT_BEAM_0:
        beam(o, AREA_BEAM_0, FLAG_LIGHT_0, 0);
        break;
    case OBJECT_BEAM_1:
        beam(o, AREA_BEAM_1, FLAG_LIGHT_1, 1);
        break;
    case OBJECT_BEAM_2:
        beam(o, AREA_BEAM_2, FLAG_LIGHT_2, 1);
        break;
    case OBJECT_FLAP:
        game_flag_set(FLAG_LIGHT_FLAP);
        frame += s_flap_step;
        wr_s32(o + OBJ_FRAME, frame);
        if (frame >= rd_s32(o + OBJ_FRAME_COUNT)) {
            wr_s32(o + OBJ_FRAME, rd_s32(o + OBJ_FRAME_COUNT) - 1);
            s_flap_step = -1;
        }
        if (rd_s32(o + OBJ_FRAME) < 0) {
            wr_s32(o + OBJ_FRAME, 0);
            s_flap_step = 1;
        }
        if (ws(WS_WAKE_TIMER) == UNSET) {
            ws_set(WS_WAKE_TIMER, now() + 3000);
        }
        if (due(ws(WS_WAKE_TIMER))) {
            ws_set(WS_WAKE_TIMER, UNSET);
            if (game_flag_get(FLAG_LIGHT_FLAP)) {
                game_flag_clear(FLAG_LIGHT_NEXT);
                game_flag_set(FLAG_LIGHT_FLICKER);
            }
        }
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x41E6C0 Reaction_chapter11 */
void chapter11_reaction(int n)
{
    speech_reaction(n == 0 ? 69 : n == 1 ? 70 : n == 2 ? 78 : 0);
}

/* sntrm.exe 0x41D8E0 Scene_hitAreaChapter11 */
void chapter11_hit_area(int id)
{
    if (id == AREA_SWING) {
        ws_set(WS_TARGET, TARGET_AREA);
    }
}

/* sntrm.exe 0x41E6A0 Scene_hitActorChapter11: the creature to swing at,
 * while Max still stands. */
void chapter11_hit_actor(int index)
{
    if (ws(WS_HITS) < 3) {
        ws_set(WS_TARGET, index);
    }
}

/* sntrm.exe 0x41F220 Actor_reset (_UNUSED in the IDB; it is chapter
 * 11's entry in the Game_reset table, 0x4463EC). */
void chapter11_reset(void)
{
    s_flap_step = 1;
    s_rise_at = -1;
}

/* sntrm.exe 0x41E700 Actor_updateStatus12_Chapter11: a creature of
 * 10 .. 15 comes out of the ground, then waits (14). */
static void rise_up(int i)
{
    int f;

    if (get(i, ACTOR_FRAME) == 0) {
        sfx(SOUND_RISE, 0);
    }
    f = get(i, ACTOR_FRAME) + 1;
    set(i, ACTOR_FRAME, f);
    if (f >= get(i, ACTOR_FRAME_COUNT)) {
        set(i, ACTOR_FRAME, 0);
        actor_update_status(i, ACTOR_STATUS_14);
        ws_set(WS_TICKS + 4 * i, now() + game_rand() % 4000);
    }
    drift(feet_x(ACTOR_MAX), feet_y(ACTOR_MAX) - 5, i);
}

/* sntrm.exe 0x41E7F0 Actor_updateStatus14_Chapter11: a creature
 * watches Max, drifts towards him and, when its time comes and he is
 * near, bites (15). */
static void wait_bite(int i)
{
    int px = feet_x(ACTOR_MAX), py = feet_y(ACTOR_MAX) - 5;

    if (ws(WS_TICKS + 4 * i) == UNSET) {
        ws_set(WS_TICKS + 4 * i, now() + game_rand() % 4000);
    }
    world_face(i, 0, 2);    /* kDirectionFromActor */
    drift(px, py, i);
    if (due(ws(WS_TICKS + 4 * i))) {
        if (distance(px, py, feet_x(i), feet_y(i)) >= REACH) {
            ws_set(WS_TICKS + 4 * i, now() + game_rand() % 1000 + 2000);
        } else {
            int s = get(ACTOR_MAX, ACTOR_STATUS);

            if (s == ACTOR_STATUS_12 || s == ACTOR_STATUS_14 || s == ACTOR_STATUS_15) {
                actor_update_status(i, ACTOR_STATUS_15);
            }
            ws_set(WS_TICKS + 4 * i, UNSET);
        }
    }
}

/* sntrm.exe 0x41E940 Actor_updateStatus15_Chapter11: the bite, which
 * lands at frame 14 if Max is still in reach. */
static void bite(int i)
{
    int px = feet_x(ACTOR_MAX), py = feet_y(ACTOR_MAX) - 5, f;

    drift(px, py, i);
    f = get(i, ACTOR_FRAME) + 1;
    set(i, ACTOR_FRAME, f);
    if (f >= get(i, ACTOR_FRAME_COUNT)) {
        actor_update_status(i, ACTOR_STATUS_14);
    }
    if (get(i, ACTOR_FRAME) == 14 && distance(px, py, feet_x(i), feet_y(i)) < REACH) {
        bitten();
    }
}

/* sntrm.exe 0x41EB40 Actor_updateStatus15_Chapter11_Player: Max's
 * swing. At frame 17 it hits the creature clicked (in reach and
 * waiting or biting: it dies, 17) or, at area 1670, the thing there. */
static void swing(void)
{
    int p = g_world.player, f = get(p, ACTOR_FRAME) + 1;

    set(p, ACTOR_FRAME, f);
    if (f == 17) {
        int t = ws(WS_TARGET);

        speech_play_player(130);
        if (t >= TARGET_AREA) {
            if (game_flag_get(FLAG_SWING_AREA)) {
                game_flag_set(FLAG_SWING);
                game_flag_clear(FLAG_LIGHT_NEXT);
                ws_set(WS_SWINGS, ws(WS_SWINGS) + 1);
                sfx(SOUND_SWING, 0);
            }
        } else if (t >= 0 && t < scene_actor_count(&g_world.file)
                   && distance(feet_x(t), feet_y(t), feet_x(p), feet_y(p)) < REACH
                   && (get(t, ACTOR_STATUS) == ACTOR_STATUS_15
                       || get(t, ACTOR_STATUS) == ACTOR_STATUS_14)) {
            static const int dead[4] = { FLAG_DEAD_10, FLAG_DEAD_11, FLAG_DEAD_12, FLAG_DEAD_13 };

            sfx(SOUND_SWING, 0);
            if (t >= ACTOR_RISER_FIRST && t <= ACTOR_RISER_FIRST + 3) {
                game_flag_set(dead[t - ACTOR_RISER_FIRST]);
            }
            actor_update_status(t, ACTOR_STATUS_17);
        }
    }
    if (get(p, ACTOR_FRAME) >= get(p, ACTOR_FRAME_COUNT)) {
        cursor_show();
        game_global_flag1_set(0);
        set(p, ACTOR_FRAME, 0);
        actor_update_status(p, ACTOR_STATUS_14);
    }
}

/* sntrm.exe 0x41EA60 Actor_updateStatus16_Chapter11_Player: Max
 * staggers from a bite (held at frame 5 while the lights flicker); the
 * third one fells him (17). */
static void stagger(void)
{
    int p = g_world.player;

    cursor_show();
    game_global_flag1_set(0);
    if (get(p, ACTOR_FRAME) != 5 || flag_clear(FLAG_LIGHT_FLICKER)) {
        set(p, ACTOR_FRAME, get(p, ACTOR_FRAME) + 1);
    }
    if (get(p, ACTOR_FRAME) > get(p, ACTOR_FRAME_COUNT) - 1) {
        if (ws(WS_HITS) >= 3) {
            set(p, ACTOR_FRAME, 0);
            actor_update_status(ACTOR_MAX, ACTOR_STATUS_17);
            s_rise_at = now() + 2000;
        } else {
            actor_update_status(ACTOR_MAX, ACTOR_STATUS_14);
        }
    }
}

/* sntrm.exe 0x41EB10 Actor_resetActors: Max is down; actor 1 takes over
 * in 3 s. */
static void fall_done(void)
{
    cursor_hide();
    script_actor_hide(ACTOR_MAX);
    set(1, ACTOR_FRAME, 0);
    ws_set(WS_WAKE_AT, now() + 3000);
}

/* sntrm.exe 0x41ED50 Actor_updateStatus17 (named _Chapter2 in the IDB;
 * only chapter 11 calls it): a creature dies, and now and then Max
 * says so. */
static void die(int i)
{
    int f = get(i, ACTOR_FRAME) + 1;

    set(i, ACTOR_FRAME, f);
    if (f >= get(i, ACTOR_FRAME_COUNT)) {
        set(i, ACTOR_FRAME, 0);
        actor_update_status(i, ACTOR_STATUS_14);
        script_actor_hide(i);
        if (abs(game_rand()) % 2 == 1) {
            game_flag_set(GAME_FLAG_SPEECH_HELD);
            speech_play_player(133);
        }
    }
}

int chapter11_update(int i)
{
    int s = get(i, ACTOR_STATUS);

    switch (s) {
    case ACTOR_STATUS_12:
        if (i == ACTOR_GETTING_UP) {
            chapter11_spec(NULL, ACTOR_GETTING_UP);
        } else if (i >= ACTOR_RISER_FIRST && i <= ACTOR_RISER_LAST) {
            rise_up(i);
        } else if (!(i >= ACTOR_DROPPER_FIRST && i <= ACTOR_DROPPER_LAST)) {
            return 0;   /* walks as usual */
        }
        return 1;       /* Actor_update returns: no spec, no area */
    case ACTOR_STATUS_14:
        if (i >= ACTOR_RISER_FIRST && i <= ACTOR_RISER_LAST) {
            wait_bite(i);
        }
        break;
    case ACTOR_STATUS_15:
        if (i >= ACTOR_RISER_FIRST && i <= ACTOR_RISER_LAST) {
            bite(i);
        }
        if (i == g_world.player) {
            swing();
        }
        break;
    case ACTOR_STATUS_16:
        if (i == g_world.player) {
            stagger();
        }
        break;
    case ACTOR_STATUS_17:
        if (i == g_world.player) {
            if (get(i, ACTOR_FRAME) <= get(i, ACTOR_FRAME_COUNT) - 1) {
                set(i, ACTOR_FRAME, get(i, ACTOR_FRAME) + 1);
            } else {
                fall_done();
            }
        }
        if (i >= ACTOR_RISER_FIRST) {
            die(i);
        }
        break;
    default:
        break;
    }
    return 0;
}

/* sntrm.exe 0x41F300 Scene_adjustActorPriority: an actor that overlaps
 * Max's box (4 below his feet) and is drawn in front of him puts him
 * in front too. */
static void adjust_priority(int i)
{
    int x0 = get(ACTOR_MAX, ACTOR_X1), y0 = get(ACTOR_MAX, ACTOR_Y1), xi = get(i, ACTOR_X1), yi = get(i, ACTOR_Y1);

    if (world_rects_meet(x0, y0, x0 + get(ACTOR_MAX, ACTOR_RECT + 8), y0 + get(ACTOR_MAX, ACTOR_RECT + 12) + 4,
                         xi, yi, xi + get(i, ACTOR_RECT + 8), yi + get(i, ACTOR_RECT + 12))
        && get(i, ACTOR_PRIORITY) < get(ACTOR_MAX, ACTOR_PRIORITY)) {
        set(ACTOR_MAX, ACTOR_PRIORITY, get(i, ACTOR_PRIORITY));
    }
}

/* sntrm.exe 0x41F3C0 Scene_checkVisibleActorsPriority: the falling
 * creatures (2 .. 8, 16, 17). */
void chapter11_priorities(void)
{
    int i;

    for (i = ACTOR_DROPPER_FIRST; i <= ACTOR_DROPPER_LAST; i++) {
        if (visible(i)) {
            adjust_priority(i);
        }
    }
    for (i = ACTOR_DROPPER_16; i <= ACTOR_DROPPER_17 && i < scene_actor_count(&g_world.file); i++) {
        if (visible(i)) {
            adjust_priority(i);
        }
    }
}
