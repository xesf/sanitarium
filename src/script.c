/*
 * script.c - the scene scripts (see script.h).
 *
 * Opcode names follow decomp/scripts/sanityscene.py where it has one.
 * What the engine cannot do yet (sound, speech, movies, encounters,
 * puzzles, the menu) is logged once, and the command then behaves as if
 * the sound had ended or the encounter were over, so scripts go on.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "script.h"
#include "chapters/chapter9.h"
#include "puzzles/puzzle.h"
#include "encounter.h"
#include "sound.h"
#include "speech.h"
#include "walk.h"
#include "world.h"

struct script_queue g_scripts;
int g_script_headless;

/* ------------------------------------------------------------------ */
/* The queue                                                           */

/* sntrm.exe 0x401020 Script_resetQueue: the entries, first and last; not
 * g_skipProcessing. */
/* g_flag2 (0x543790): set with g_flag1 (Game_setGlobalFlag1) by the
 * speech opcodes while a line plays that a click may cut. */
static int s_line_cut;

void script_reset(void)
{
    int i;

    s_line_cut = 0;     /* not in the original: no stale cut after a load */

    for (i = 0; i < SCRIPT_QUEUE_SIZE; i++) {
        g_scripts.entries[i].script = -1;
        g_scripts.entries[i].line = 0;
        g_scripts.entries[i].actor = 0;
        g_scripts.entries[i].next = g_scripts.entries[i].prev = 0;
    }
    g_scripts.first = g_scripts.last = 0;
}

/* sntrm.exe 0x401000 Script_isInQueue. Like the original, it looks at
 * entries 1 .. 9 whether they are linked or not. */
int script_in_queue(int script)
{
    int i;

    for (i = 1; i < SCRIPT_QUEUE_SIZE; i++) {
        if (g_scripts.entries[i].script == script) {
            return 1;
        }
    }
    return 0;
}

static u8 *record(int script)
{
    if (script < 0 || (u32)script >= g_world.file.script_count) {
        return NULL;
    }
    return g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE;
}

/* sntrm.exe 0x401050 Script_queueScript. A full queue drops the script,
 * as the original does. */
void script_queue(int script, int actor)
{
    struct script_entry *e;
    int i;

    if (g_scripts.skip) {
        return;
    }
    for (i = 1; i < SCRIPT_QUEUE_SIZE && g_scripts.entries[i].script != -1; i++) {
    }
    if (i == SCRIPT_QUEUE_SIZE) {
        return;
    }
    if (record(script) != NULL) {
        wr_u32(record(script) + SCRIPT_COUNTER, 0);
    }
    e = &g_scripts.entries[i];
    e->next = e->prev = 0;
    if (g_scripts.first != 0) {
        g_scripts.entries[g_scripts.last].next = i;
        e->prev = g_scripts.last;
    } else {
        g_scripts.first = i;
    }
    g_scripts.last = i;
    e->script = script;
    e->line = 0;
    e->actor = actor;
    san_log("script %d queued for actor %d\n", script, actor);
    if (g_script_watch != NULL) {
        g_script_watch(SCRIPT_EVENT_QUEUED, i, script, actor, 0, NULL);
    }
}

/* sntrm.exe 0x401100 Script_updateQueue: unlinks an entry that ended. */
static void unlink_entry(int i)
{
    struct script_entry *e = &g_scripts.entries[i];

    if (g_script_watch != NULL) {
        g_script_watch(SCRIPT_EVENT_ENDED, i, e->script, e->actor, e->line, NULL);
    }
    if (g_scripts.first == g_scripts.last) {
        g_scripts.first = g_scripts.last = 0;
    } else if (g_scripts.first == i) {
        g_scripts.first = e->next;
        g_scripts.entries[g_scripts.first].prev = 0;
    } else if (g_scripts.last == i) {
        g_scripts.last = e->prev;
        g_scripts.entries[g_scripts.last].next = 0;
    } else {
        g_scripts.entries[e->prev].next = e->next;
        g_scripts.entries[e->next].prev = e->prev;
    }
    e->script = -1;
}

void script_unlink(int entry)
{
    /* The original unlinks whatever it is given; an entry not in use
     * would break the queue's links, so it is left alone. */
    if (entry > 0 && entry < (int)SAN_ARRAY_SIZE(g_scripts.entries)
        && g_scripts.entries[entry].script != -1) {
        unlink_entry(entry);
    }
}

/* ------------------------------------------------------------------ */
/* What the commands work on                                           */

/* An actor by index; -1 is not resolved here, as in the original. A bad
 * index gets a scratch record where the original wrote out of bounds. */
static u8 *actor_at(int index)
{
    static u8 scratch[ACTOR_RECORD_SIZE];

    if (index < 0 || index >= scene_actor_count(&g_world.file)) {
        memset(scratch, 0, sizeof scratch);
        return scratch;
    }
    return scene_actor(&g_world.file, index);
}

static int player_if(int index)
{
    return index == -1 ? g_world.player : index;
}

static u8 *action_by_id(int id)
{
    static u8 scratch[ACTION_RECORD_SIZE];
    int i = world_action_index(id);

    if (i < 0) {
        memset(scratch, 0, sizeof scratch);
        return scratch;
    }
    return scene_action(&g_world.file, i);
}

static int get(const u8 *p, int field)
{
    return rd_s32(p + field);
}

static void set(u8 *p, int field, int value)
{
    wr_s32(p + field, value);
}

static int feet_x(int index)
{
    return get(actor_at(index), ACTOR_X1) + get(actor_at(index), ACTOR_X2);
}

static int feet_y(int index)
{
    return get(actor_at(index), ACTOR_Y1) + get(actor_at(index), ACTOR_Y2);
}

/* The action flags of an object (kind 0), an area (1) or an actor (2). */
static u8 *flags_of(int kind, int id)
{
    if (kind == 2) {
        return actor_at(id) + ACTOR_ACTION_FLAGS;
    }
    if (kind == 1) {
        return action_by_id(id) + ACTION_TYPE;
    }
    return world_object_by_id(id) + OBJ_ACTION_FLAGS;
}

/* The tests take the kind in param3, and 0x19 any kind <= 0 as an
 * object; the changes take it in param2. */
static int flag_clear(int kind, int id, u32 bit)
{
    return (rd_u32(flags_of(kind, id)) & bit) == 0;
}

static void flag_change(int kind, int id, u32 bit, int on)
{
    u8 *p = flags_of(kind, id);

    wr_u32(p, on ? rd_u32(p) | bit : rd_u32(p) & ~bit);
}

static int sound_playing(int id)
{
    return sound_is_playing((resource_id)id);
}

static void fade_black(int steps, int ms)
{
    if (!g_script_headless) {
        screen_fade_to_colour(0, steps, ms);
    }
}

static resource_id scene_resource(int n)
{
    return rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)n);
}

static void set_palette(resource_id id)
{
    wr_u32(g_world.file.world + WS_PALETTE, id);
    screen_load_palette(id);
}

/* sntrm.exe 0x401A20 Script_enableObject: the objects of param4 ..
 * param9 and the word after (the next command's line count) fade with
 * the first, and in some chapters a fixed set of others. */
static void fade_objects(const u8 *cmd, int step, int counter, int type)
{
    static const s32 ch8[] = { 2132, 2133, 2134, 2135, 2136, 2152, 2154, 2155, 2156, 2157,
                               2158, 2230, 2131, 0 };
    static const s32 ch7[] = { 1595, 3062, 1286, 0 };
    static const s32 ch3[] = { 659, 920, 0 };
    static const s32 ch4[] = { 1408, 1423, 1424, 1428, 1432, 1434, 1436, 1438, 1449, 1450, 0 };
    static const s32 ch6a[] = { 2478, 2480, 2555, 2587, 3061, 3065, 0 };
    static const s32 ch6b[] = { 2504, 2507, 2508, 2526, 2527, 2554, 2566, 2572, 0 };
    const s32 *more = NULL;
    int level, i, p1 = rd_s32(cmd + CMD_PARAM(1));
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    const u8 *end = g_world.file.scripts + g_world.file.script_count * SCRIPT_RECORD_SIZE;

    if (step == 0) {
        return;     /* the original divides by zero */
    }
    level = type == 0 ? counter / step + 4 : type == 1 ? 6 - counter / step : 0;
    if (type > 2 || type < 0) {
        return;
    }
    for (i = 0; i < 7; i++) {
        const u8 *p = cmd + CMD_PARAM(4 + i);
        int k;

        if (p + 4 > end) {
            break;
        }
        k = world_object_index(rd_s32(p));
        if (k > -1) {
            set(scene_object(&g_world.file, k), OBJ_TRANSPARENCY, level);
        }
    }
    switch (chapter) {
    case 8: more = p1 == 1795 ? ch8 : NULL; break;
    case 7: more = p1 == 1273 ? ch7 : NULL; break;
    case 3: more = p1 == 810 ? ch3 : NULL; break;
    case 4: more = p1 == 1232 ? ch4 : NULL; break;
    case 6: more = p1 == 1998 ? ch6a : p1 == 2003 ? ch6b : NULL; break;
    default: break;
    }
    for (; more != NULL && *more != 0; more++) {
        set(world_object_by_id(*more), OBJ_TRANSPARENCY, level);
    }
}

static void update_reflection(int index);

/* sntrm.exe 0x40A230 Actor_hide, with 0x414C30 Scene_EXPLODED_stopSound:
 * the actor's sound stops; the player's (index 0) is left. */
void script_actor_hide(int i)
{
    if (i != 0 && sound_playing(get(actor_at(i), ACTOR_SOUND))) {
        sound_stop((resource_id)get(actor_at(i), ACTOR_SOUND));
    }
    set(actor_at(i), ACTOR_FLAGS, get(actor_at(i), ACTOR_FLAGS) & ~ACTOR_VISIBLE);
    update_reflection(i);
}

/* sntrm.exe 0x40A210 Actor_show, without the clock that opcode 0x0A
 * also writes. */
void script_actor_show(int i)
{
    set(actor_at(i), ACTOR_FLAGS, get(actor_at(i), ACTOR_FLAGS) | ACTOR_VISIBLE);
    update_reflection(i);
}

/* sntrm.exe 0x41BC00, 0x41BCC0 and 0x41BDB0 (Actor_process_*): the
 * actor's 8 item slots (1 .. 16) and a count kept with them. */
int script_has_item(int index, int item, int count)
{
    const u8 *a = actor_at(index);
    int i;

    if (item > 16) {
        return 0;
    }
    for (i = 0; i < 8 && get(a, ACTOR_REACTIONS + 4 * i) != item; i++) {
    }
    if (i == 8) {
        return 0;
    }
    return count ? get(a, ACTOR_COUNT_VALUE) >= count : 1;
}

void script_add_item(int index, int item, int count)
{
    u8 *a = actor_at(index);
    int i;

    if (item > 16) {
        return;
    }
    for (i = 0; i < 8 && get(a, ACTOR_REACTIONS + 4 * i) != 0; i++) {
    }
    if (i == 8) {
        return;
    }
    if (!script_has_item(index, item, 0)) {
        set(a, ACTOR_REACTIONS + 4 * i, item);
    }
    if (count) {
        set(a, ACTOR_COUNT_VALUE, get(a, ACTOR_COUNT_VALUE) + count);
    }
    sound_play(SOUND_ITEM_ADDED, 0, g_sound_sfx_volume, 0);
}

void script_remove_item(int index, int item, int count)
{
    u8 *a = actor_at(index);
    int i;

    if (item > 16) {
        return;
    }
    if (count) {
        set(a, ACTOR_COUNT_VALUE, SAN_MAX(get(a, ACTOR_COUNT_VALUE) - count, 0));
    }
    if (count && get(a, ACTOR_COUNT_VALUE) != 0) {
        return;
    }
    for (i = 0; i < 8 && get(a, ACTOR_REACTIONS + 4 * i) != item; i++) {
    }
    if (i == 8) {
        return;
    }
    memmove(a + ACTOR_REACTIONS + 4 * i, a + ACTOR_REACTIONS + 4 * (i + 1), 28 - 4 * (u32)i);
    set(a, ACTOR_REACTIONS + 28, 0);
}

/* sntrm.exe 0x4069B0 Actor_process_4069B0: a place beside the actor for
 * the player to walk to, on the side the player comes from, and the
 * direction to face it. */
static int beside(int index, int *out_x, int *out_y, int *out_dir)
{
    const u8 *a = actor_at(index);
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    int d = chapter == 2 && index == 8 ? 65 : 40;
    int ax = get(a, ACTOR_X1) + get(a, ACTOR_X2), ay = get(a, ACTOR_Y1) + get(a, ACTOR_Y2);
    int dy = get(actor_at(g_world.player), ACTOR_Y1) - get(a, ACTOR_Y1);
    int dx = get(actor_at(g_world.player), ACTOR_X1) - get(a, ACTOR_X1);
    /* Up to three tries: (x offset, y offset, direction). */
    int tries[3][3], n, i;

    if (chapter == 2 && index == 1) {
        tries[0][0] = d; tries[0][1] = d; tries[0][2] = 5;
        n = 1;
    } else if (abs(dy) <= abs(dx)) {
        if (dx < 0) {
            int t[3][3] = { { -d, 0, 2 }, { -d, d, 3 }, { -d, -d, 1 } };
            memcpy(tries, t, sizeof t);
        } else {
            int t[3][3] = { { d, 0, 6 }, { d, d, 5 }, { d, -d, 7 } };
            memcpy(tries, t, sizeof t);
        }
        n = 3;
    } else if (dy >= 0) {
        int t[3][3] = { { 0, d, 4 }, { -d, d, 3 }, { d, d, 5 } };
        memcpy(tries, t, sizeof t);
        n = 3;
    } else {
        int t[3][3] = { { 0, -d, 0 }, { -d, -d, 1 }, { d, -d, 7 } };
        memcpy(tries, t, sizeof t);
        n = 3;
    }
    for (i = 0; i < n; i++) {
        int x = ax + tries[i][0], y = ay + tries[i][1];

        if (world_find_action_area(2, x, y) != -1) {
            if (!walk_find_path(g_world.player, x, y)) {
                return 0;
            }
            *out_x = x;
            *out_y = y;
            *out_dir = (tries[i][2] + 4) & 7;
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x401320 Actor_updateDirection: an actor that is another's
 * reflection follows it. Not yet: scenes with reflections. */
static void update_reflection(int index)
{
    actor_update_reflection(index);
}

/* The start of a camera pan, shared by opcodes 0x08 and 0x43: the target
 * kept inside the scene rect (and in the waiting form first inside the
 * background), and the step along the shorter axis. */
static void pan_clamp_rect(int *tx, int *ty)
{
    const u8 *w = g_world.file.world;
    int k = get(w, WS_SCENE_RECT) & 0xFF;
    const u8 *r = w + WS_SCENE_RECTS + 16 * k;

    if (*tx < get(r, 0)) {
        *tx = get(r, 0);
    }
    if (*ty < get(r, 4)) {
        *ty = get(r, 4);
    }
    if (*tx + 640 > get(r, 8)) {
        *tx = get(r, 8) - 640;
    }
    if (*ty + 480 > get(r, 12)) {
        *ty = get(r, 12) - 480;
    }
}

/* Returns the distance along the longer axis. */
static int pan_start(int tx, int ty, int speed)
{
    u8 *w = g_world.file.world;
    int x = world_view43_x(), y = world_camera_y(), step = speed, along;
    double num, den;

    set(w, WS_COORDS, tx);
    set(w, WS_COORDS + 4, ty);
    g_world.pan_index = 0.0f;
    g_world.pan_x = (float)x;
    g_world.pan_y = (float)y;
    g_world.pan_at = abs(x - tx) <= abs(y - ty) ? y : x;
    if (abs(x - tx) <= abs(y - ty)) {
        if (y > ty) {
            step = -speed;
        }
        num = (double)(tx - x);
        den = (double)(ty - y);
        along = abs(y - ty);
    } else {
        if (x > tx) {
            step = -speed;
        }
        num = (double)(ty - y);
        den = (double)(tx - x);
        along = abs(x - tx);
    }
    set(w, WS_COORDS + 8, step);
    /* With no distance the original divides by zero; the result is not
     * used then. */
    g_world.pan_add = den != 0.0 ? (float)((double)step / den * num) : 0.0f;
    return along;
}

/* ------------------------------------------------------------------ */
/* The interpreter                                                     */

static s32 param(const u8 *cmd, int n)
{
    return rd_s32(cmd + CMD_PARAM(n));
}

static void set_param(u8 *cmd, int n, s32 value)
{
    wr_s32(cmd + CMD_PARAM(n), value);
}

static int opcode_at(const u8 *rec, int line)
{
    if (line < 0 || line >= SCRIPT_LINES) {
        return -1;
    }
    return rd_s32(rec + (u32)line * SCRIPT_COMMAND_SIZE + CMD_OPCODE);
}

struct run {
    struct script_entry *e;
    u8 *rec;
    int yield;      /* _processNextEntry: wait here until next frame */
    int done;       /* the script ended */
};

/* A checked jump (goto_command): only to the end of a block, a RETURN,
 * from which the script goes on with the next line; any other target ends
 * the script. */
static void jump(struct run *r, int line)
{
    int op = opcode_at(r->rec, line);

    if (op != 0x10 && op != 0) {
        r->done = 1;
    } else {
        r->e->line = line;
    }
}

static void camera_to_point(struct run *r, u8 *cmd)
{
    u8 *w = g_world.file.world;
    int tx = param(cmd, 1), ty = param(cmd, 2), speed = param(cmd, 3);

    if (param(cmd, 3) < 1) {
        world_set_view43_x(param(cmd, 1));
        world_set_camera(world_camera_x(), param(cmd, 2));
        set(w, WS_MOTION, 3);
        return;
    }
    if (param(cmd, 4) == 0) {
        set(w, WS_MOTION, 5);
        pan_clamp_rect(&tx, &ty);
        pan_start(tx, ty, speed);
        return;
    }
    if (param(cmd, 5) != 0) {
        if (get(w, WS_MOTION) == 2) {
            r->yield = 1;
        } else {
            set_param(cmd, 5, 0);
        }
        return;
    }
    set_param(cmd, 5, 1);
    set(w, WS_MOTION, 2);
    if (tx + 640 > get(w, WS_WIDTH)) {
        tx = get(w, WS_WIDTH) - 640;
    }
    pan_clamp_rect(&tx, &ty);
    pan_start(tx, ty, speed);
    if (ty + 480 > get(w, WS_HEIGHT)) {
        set(w, WS_COORDS + 4, get(w, WS_HEIGHT) - 480);
    }
    r->yield = 1;
}

static void camera_to_actor(struct run *r, u8 *cmd)
{
    u8 *w = g_world.file.world;
    int index = player_if(param(cmd, 1));
    const u8 *a = actor_at(index);
    int tx = get(a, ACTOR_X1) + get(a, ACTOR_X2) / 2 - 320;
    int ty = get(a, ACTOR_Y1) + get(a, ACTOR_Y2) / 2 - 240;
    int along;

    if (param(cmd, 3) == 0) {
        set(w, WS_MOTION, 5);
        pan_clamp_rect(&tx, &ty);
        pan_start(tx, ty, param(cmd, 2));
        return;
    }
    if (param(cmd, 6) != 0) {
        if (get(w, WS_MOTION) == 2) {
            r->yield = 1;
        } else {
            set_param(cmd, 6, 0);
            set(w, WS_COORDS, -1);
        }
        return;
    }
    set_param(cmd, 6, 1);
    set(w, WS_MOTION, 2);
    if (tx + 640 > get(w, WS_WIDTH)) {
        tx = get(w, WS_WIDTH) - 640;
    }
    pan_clamp_rect(&tx, &ty);
    if (ty + 480 > get(w, WS_HEIGHT)) {
        ty = get(w, WS_HEIGHT) - 480;
    }
    along = pan_start(tx, ty, param(cmd, 2));
    if (along <= abs(param(cmd, 2))) {
        /* Already there: motion stays 2, as in the original. */
        set(w, WS_COORDS, -1);
        set_param(cmd, 6, 0);
        return;
    }
    r->yield = 1;
}

static void play_anim(struct run *r, u8 *cmd)
{
    int id = param(cmd, 1);
    u8 *o = world_object_by_id(id);
    u32 f = rd_u32(o + OBJ_FLAGS);

    if (param(cmd, 2) == 2) {
        if (world_object_playing(id)) {
            r->yield = 1;
        } else {
            set_param(cmd, 2, 1);
        }
        return;
    }
    if (param(cmd, 4)) {
        f = (f & ~(u32)OBJECT_ANIMATING) | OBJECT_LOOP;
    } else if (param(cmd, 3)) {
        f = (f & ~(u32)OBJECT_ANIMATING) | OBJECT_ONCE_BACK;
    } else if (f & OBJECT_ONCE_BACK) {
        f = (f | OBJECT_ONCE) & ~(u32)OBJECT_ONCE_BACK;
    } else if (!(f & OBJECT_ANIMATING)) {
        f |= OBJECT_ONCE;
    }
    wr_u32(o + OBJ_FLAGS, f);
    world_object_start(id, f);
    if (get(o, OBJ_TRACK) == 1) {
        if (rd_u32(o + OBJ_FLAGS) & OBJECT_MASKS_ACTORS) {
            g_world.object_x = get(o, OBJ_X);
            g_world.object_y = get(o, OBJ_Y);
        } else {
            struct graphic_frame fr;

            if (graphic_frame(rd_u32(o + OBJ_RESOURCE), get(o, OBJ_FRAME), &fr)) {
                g_world.object_x = fr.x + fr.width / 2 + get(o, OBJ_X);
                g_world.object_y = fr.y + fr.height / 2 + get(o, OBJ_Y);
            }
        }
    }
    if (param(cmd, 2)) {
        set_param(cmd, 2, 2);
        r->yield = 1;
    }
}

/* Opcode 0x0F: objects fade in or out over 3 * param2 frames. */
static void fade_barriers(struct run *r, u8 *cmd)
{
    u8 *o = world_object_by_id(param(cmd, 1));
    int step = param(cmd, 2), counter = get(r->rec, SCRIPT_COUNTER);

    if (counter == 0 && rd_u32(g_world.file.world + WS_CHAPTER) != 13) {
        sound_play(param(cmd, 3) ? SOUND_COMMON_6 : SOUND_COMMON_1, 0, g_sound_sfx_volume, 0);
    }
    if (counter >= 3 * step - 1) {
        set(r->rec, SCRIPT_COUNTER, 0);
        set(o, OBJ_TRANSPARENCY, 0);
        fade_objects(cmd, step, 0, 2);
        return;
    }
    counter++;
    set(r->rec, SCRIPT_COUNTER, counter);
    if (step != 0) {
        set(o, OBJ_TRANSPARENCY, param(cmd, 3) ? 3 - counter / step : counter / step + 1);
    }
    fade_objects(cmd, step, counter, param(cmd, 3) ? 1 : 0);
    r->yield = 1;
}

static void walk_actor(struct run *r, u8 *cmd)
{
    int index = player_if(param(cmd, 1));
    int status = get(actor_at(index), ACTOR_STATUS);
    int x = param(cmd, 2), y = param(cmd, 3);

    if (param(cmd, 5) == 2) {
        if (status == ACTOR_STATUS_WALKING_PATH || status == ACTOR_STATUS_13) {
            r->yield = 1;
            return;
        }
        set_param(cmd, 5, 1);
        if (feet_x(index) == x && feet_y(index) == y) {
            actor_update_from_direction(index, param(cmd, 4));
        }
        return;
    }
    if (status == ACTOR_STATUS_WALKING_PATH || status == ACTOR_STATUS_13) {
        return;
    }
    if (x == -1 || y == -1 || (feet_x(index) == x && feet_y(index) == y)) {
        actor_update_from_direction(index, param(cmd, 4));
        return;
    }
    actor_walk_to(index, x, y, param(cmd, 6));
    if (param(cmd, 5) == 1) {
        set_param(cmd, 5, 2);
        r->yield = 1;
    }
}

/* Opcode 0x56: the player walks beside an actor and they face. */
static void walk_to_actor(struct run *r, u8 *cmd)
{
    int p = g_world.player;

    if (param(cmd, 2) == 2) {
        int status = get(actor_at(p), ACTOR_STATUS);

        if (status == ACTOR_STATUS_WALKING_PATH || status == ACTOR_STATUS_13) {
            r->yield = 1;
            return;
        }
        set_param(cmd, 2, 1);
        if (feet_x(p) == param(cmd, 6) && feet_y(p) == param(cmd, 7)) {
            world_face(p, param(cmd, 1), 2);
            actor_update_from_direction(param(cmd, 1), (get(actor_at(p), ACTOR_DIRECTION) + 4) & 7);
        } else {
            r->e->line = param(cmd, 3);
        }
        return;
    }
    {
        int index = param(cmd, 1), status = get(actor_at(index), ACTOR_STATUS);
        int x, y, dir;

        if (status == ACTOR_STATUS_WALKING_PATH || status == ACTOR_STATUS_13) {
            return;
        }
        if (beside(index, &x, &y, &dir)) {
            set_param(cmd, 4, dir);
            actor_walk_to(p, x, y, dir);
            set_param(cmd, 6, x);
            set_param(cmd, 7, y);
            if (param(cmd, 2) == 1) {
                set_param(cmd, 2, 2);
                r->yield = 1;
            }
            return;
        }
        if (param(cmd, 4)) {
            speech_play_indexed(1);
        }
        r->e->line = param(cmd, 3);
    }
}

/* Opcode 0x2C: the entry's actor plays an animation (slots 30 + 5 *
 * param1), and with param1 2 the player steps back 3 steps after it. */
static void actor_anim(struct run *r, u8 *cmd)
{
    int dir = param(cmd, 2), index = r->e->actor, p = g_world.player;
    u8 *a = actor_at(index);

    if (dir == 8) {
        dir = get(actor_at(p), ACTOR_DIRECTION);
    }
    if (param(cmd, 3) == 2) {
        int status = get(a, ACTOR_STATUS);

        if (status != ACTOR_STATUS_7 && status != ACTOR_STATUS_20 && status != ACTOR_STATUS_16) {
            r->yield = 1;
            return;
        }
        if (status == ACTOR_STATUS_20) {
            actor_update_status(index, ACTOR_STATUS_14);
        } else if (status == ACTOR_STATUS_7) {
            actor_update_status(index, ACTOR_STATUS_ENABLED);
        }
        set_param(cmd, 3, 0);
        if (param(cmd, 1) == 2) {
            int back = (get(actor_at(p), ACTOR_DIRECTION) + 4) & 7;
            int x = feet_x(p), y = feet_y(p);

            if (actor_can_move(p, x, y, back, 3, 0)) {
                x += 3 * walk_delta[back][0];
                y += 3 * walk_delta[back][1];
                actor_set_position(p, x, y, get(actor_at(p), ACTOR_DIRECTION), 0);
            }
        }
        return;
    }
    if (param(cmd, 1) == 2
        && !actor_can_move(p, feet_x(p), feet_y(p), (get(actor_at(p), ACTOR_DIRECTION) + 4) & 7, 3, 0)) {
        return;
    }
    {
        int slot = 30 + 5 * param(cmd, 1) + (dir >= 5 ? 8 - dir : dir);
        u32 id = (slot >= 0 && slot < 55) ? rd_u32(a + ACTOR_GRAPHICS + 4 * (u32)slot) : 0;

        wr_u32(a + ACTOR_RESOURCE, id);
        set(a, ACTOR_FRAME_COUNT, graphic_frame_count(id));
        set(a, ACTOR_FRAME, 0);
        set(a, ACTOR_DIRECTION, dir);
        actor_update_status(index, get(a, ACTOR_STATUS) <= ACTOR_STATUS_11 ? ACTOR_STATUS_3 : ACTOR_STATUS_19);
        set_param(cmd, 3, 2);
        r->yield = 1;
    }
}

/* Opcode 0x2D: a movie between matte bars; the bars come in, the movie
 * plays, and the scene comes back (see world_matte_step). */
static void play_movie(struct run *r, u8 *cmd)
{
    if (g_world.matte < 170) {
        r->yield = 1;
        if (g_world.matte == 0) {
            cursor_hide();
            memcpy(g_world.matte_grey, g_screen.palette, sizeof(g_world.matte_grey));
            screen_grey_of(world_scene_palette(), g_world.matte_grey);
            g_world.matte_movie = 1;
            g_world.matte = 1;
            g_world.matte_var2 = 0;
            g_world.matte_sound = param(cmd, 3) == 0;
            g_world.matte_init = param(cmd, 2) == 0;
            g_world.movie = param(cmd, 1);
        }
        return;
    }
    screen_load_palette(world_scene_palette());
    g_world.matte = 0;
    r->yield = 0;
    if (!g_world.matte_sound) {
        int i, change = 0;

        for (i = 0; i < SCRIPT_LINES && i < (rd_s32(r->rec) & 0xFFFF); i++) {
            if (opcode_at(r->rec, i) == 0x2B) {
                change = 1;
                break;
            }
        }
        if (!change && !g_world.matte_var2 && rd_s32(g_world.file.world + WS_MUSIC_CURRENT) != MUSIC_NONE
            && resource_pack_exists(2)) {
            sound_play_music(RESOURCE_ID(2, rd_s32(g_world.file.world + WS_MUSIC_CURRENT)) | RESOURCE_HIGH_BIT,
                             g_sound_music_volume);
        }
    }
    cursor_show();
    g_world.matte_var2 = 0;
}

int script_line_cut(void)
{
    return s_line_cut;
}

/* The speech opcodes hold the player (g_world.busy) and set or clear
 * g_flag1 and g_flag2 together. */
static void script_hold(int on)
{
    g_world.busy = on;
    game_global_flag1_set(on);
    s_line_cut = on;
}

/* Opcodes 0x40, 0x41 and 0x42: speech, waiting with param2/param3
 * (0x42: param3/param4) and holding the player (param6/param7). */
static void speech(struct run *r, u8 *cmd, int base)
{
    /* base: the index of the "wait" parameter (2 for 0x40/0x41, 3 for
     * 0x42); the others follow it. */
    int wait = base, hold = base + 1, state = base + 2, sound = base + 3, held = base + 4;

    if (param(cmd, state) == 2) {
        if (sound_playing(param(cmd, sound))) {
            r->yield = 1;
            return;
        }
        game_flag_clear(GAME_FLAG_SCRIPT_BUSY);
        set_param(cmd, state, 0);
        if (param(cmd, hold)) {
            if (param(cmd, held)) {
                script_hold(0);
                return;
            }
            game_flag_clear(GAME_FLAG_SPEECH_HELD);
        }
        if (!param(cmd, held)) {
            set_param(cmd, held, 1);
            return;
        }
        script_hold(0);
        return;
    }
    switch (rd_s32(cmd + CMD_OPCODE)) {
    case SCRIPT_SPEECH_INDEXED: set_param(cmd, sound, (int)speech_play_indexed(param(cmd, 1))); break;
    case SCRIPT_SPEECH_PLAYER: set_param(cmd, sound, (int)speech_play_player(param(cmd, 1))); break;
    default: set_param(cmd, sound, (int)speech_play_scene(param(cmd, 1), param(cmd, 2))); break;
    }
    if (param(cmd, wait)) {
        game_flag_set(GAME_FLAG_SCRIPT_BUSY);
        set_param(cmd, state, 2);
        if (param(cmd, held)) {
            script_hold(1);
        }
        r->yield = 1;
    }
    if (param(cmd, hold) && !param(cmd, held)) {
        game_flag_set(GAME_FLAG_SPEECH_HELD);
    }
}

/* Runs one command. Returns 1 when the scene was left. */
static int command(struct run *r, u8 *cmd, int *guard)
{
    u8 *w = g_world.file.world;
    int op = rd_s32(cmd + CMD_OPCODE);

    switch (op) {
    case SCRIPT_RETURN0:
    case SCRIPT_RETURN:  /* RETURN */
        r->done = 1;
        break;

    case SCRIPT_SET_GAME_FLAG: if (param(cmd, 1) >= 0) game_flag_set(param(cmd, 1)); break;
    case SCRIPT_CLEAR_GAME_FLAG: if (param(cmd, 1) >= 0) game_flag_clear(param(cmd, 1)); break;
    case SCRIPT_TOGGLE_GAME_FLAG: if (param(cmd, 1) >= 0) game_flag_toggle(param(cmd, 1)); break;
    case SCRIPT_JUMP_IF_GAME_FLAG:  /* JMP_GAME_FLAG: param2 0 jumps when set, else when clear */
        if (param(cmd, 1) >= 0
            && (param(cmd, 2) ? !game_flag_get(param(cmd, 1)) : game_flag_get(param(cmd, 1)))) {
            jump(r, param(cmd, 3));
        }
        break;
    case SCRIPT_HIDE_CURSOR: cursor_hide(); break;
    case SCRIPT_SHOW_CURSOR:    /* clears g_flag1, not g_flag2 */
        cursor_show();
        g_world.busy = 0;
        game_global_flag1_set(0);
        break;
    case SCRIPT_PLAY_ANIM: play_anim(r, cmd); break;
    case SCRIPT_MOVE_SCENE_POS: camera_to_point(r, cmd); break;
    case SCRIPT_HIDE_ACTOR: script_actor_hide(player_if(param(cmd, 1))); break;
    case SCRIPT_SHOW_ACTOR: {    /* sntrm.exe 0x40A210 Actor_show */
        int i = player_if(param(cmd, 1));

        set(actor_at(i), ACTOR_FLAGS, get(actor_at(i), ACTOR_FLAGS) | ACTOR_VISIBLE);
        update_reflection(i);
        /* The original writes actors[param1], -1 included, and the
         * clock in ms (Game_getTick) where the field otherwise holds a
         * frame count: the actor then waits long before it idles. */
        if (param(cmd, 1) >= 0) {
            set(actor_at(param(cmd, 1)), ACTOR_LAST_UPDATE, (s32)g_world.tick);
        }
        break;
    }
    case SCRIPT_SET_ACTOR_POSITION:
        actor_set_position(player_if(param(cmd, 1)), param(cmd, 2), param(cmd, 3), param(cmd, 4),
                           param(cmd, 5));
        break;
    case SCRIPT_SET_SCENE_MOTION: set(w, WS_MOTION, param(cmd, 1)); break;
    /* sntrm.exe 0x40A2C0 Actor_disable and 0x40A2E0 Actor_enable */
    case SCRIPT_DISABLE_ACTOR: actor_update_status(player_if(param(cmd, 1)), ACTOR_STATUS_DISABLED); break;
    case SCRIPT_ENABLE_ACTOR:
        if (get(actor_at(player_if(param(cmd, 1))), ACTOR_STATUS) == ACTOR_STATUS_DISABLED) {
            actor_update_status(player_if(param(cmd, 1)), ACTOR_STATUS_ENABLED);
        }
        break;
    case SCRIPT_FADE_BARRIERS: fade_barriers(r, cmd); break;
    case SCRIPT_DESTROY_OBJECT:  /* sntrm.exe 0x407B60 Object_disableAndRemoveFromQueue */
        if (param(cmd, 1)) {
            u8 *o = world_object_by_id(param(cmd, 1));

            world_object_disable(param(cmd, 1));
            wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) | OBJECT_DESTROYED);
        }
        break;
    case SCRIPT_JUMP_IF_NO_PATH:  /* no way there: line = param4 */
        if (!walk_find_path(player_if(param(cmd, 1)), param(cmd, 2), param(cmd, 3))) {
            r->e->line = param(cmd, 4);
            if (param(cmd, 5)) {
                speech_play_indexed(1);
            }
        }
        break;
    case SCRIPT_WALK_ACTOR: walk_actor(r, cmd); break;
    case SCRIPT_WAIT_ACTOR_WALK: {
        int i = player_if(param(cmd, 1));

        if (feet_x(i) != param(cmd, 2) || feet_y(i) != param(cmd, 3)) {
            r->e->line = param(cmd, 4);
        }
        break;
    }
    case SCRIPT_RESET_ANIM: {
        u8 *o = world_object_by_id(param(cmd, 1));

        set(o, OBJ_FRAME, rd_u32(o + OBJ_FLAGS) & OBJECT_ONCE_BACK ? get(o, OBJ_FRAME_COUNT) - 1 : 0);
        break;
    }
    case SCRIPT_DISABLE_OBJECT: world_object_disable(param(cmd, 1)); break;
    case SCRIPT_PLAY_SOUND:  /* a sound, waiting with param2 */
        if (param(cmd, 2) == 2) {
            if (sound_playing(param(cmd, 1))) {
                r->yield = 1;
            } else {
                set_param(cmd, 2, 1);
            }
        } else if (!sound_playing(param(cmd, 1))) {
            /* The volume: -(|p3| + v) * (|p3| + v), v the square root of
             * -SFX volume; louder with p3 0. */
            int v = sound_isqrt((u32)abs(g_sound_sfx_volume)) + abs(param(cmd, 3));

            sound_play((resource_id)param(cmd, 1), param(cmd, 4), -(v * v), 0);
            if (param(cmd, 2) == 1) {
                set_param(cmd, 2, 2);
                r->yield = 1;
            }
        }
        break;

    /* The action flags: test (jump to param2 when clear), set, clear. */
    case SCRIPT_JUMP_IF_FLAG_1:
        if (flag_clear(param(cmd, 3) <= 0 ? 0 : param(cmd, 3), param(cmd, 1), 1)) {
            jump(r, param(cmd, 2));
        }
        break;
    case SCRIPT_JUMP_IF_FLAG_2: if (flag_clear(param(cmd, 3), param(cmd, 1), 2)) jump(r, param(cmd, 2)); break;
    case SCRIPT_JUMP_IF_FLAG_4: if (flag_clear(param(cmd, 3), param(cmd, 1), 4)) jump(r, param(cmd, 2)); break;
    case SCRIPT_JUMP_IF_FLAG_8: if (flag_clear(param(cmd, 3), param(cmd, 1), 8)) jump(r, param(cmd, 2)); break;
    case SCRIPT_JUMP_IF_FLAG_16: if (flag_clear(param(cmd, 3), param(cmd, 1), 16)) jump(r, param(cmd, 2)); break;
    case SCRIPT_SET_FLAG_1: flag_change(param(cmd, 2), param(cmd, 1), 1, 1); break;
    case SCRIPT_CLEAR_FLAG_1: flag_change(param(cmd, 2), param(cmd, 1), 1, 0); break;
    case SCRIPT_SET_FLAG_2: flag_change(param(cmd, 2), param(cmd, 1), 2, 1); break;
    case SCRIPT_CLEAR_FLAG_2: flag_change(param(cmd, 2), param(cmd, 1), 2, 0); break;
    case SCRIPT_SET_FLAG_4: flag_change(param(cmd, 2), param(cmd, 1), 4, 1); break;
    case SCRIPT_CLEAR_FLAG_4: flag_change(param(cmd, 2), param(cmd, 1), 4, 0); break;
    case SCRIPT_SET_FLAG_8: flag_change(param(cmd, 2), param(cmd, 1), 8, 1); break;
    case SCRIPT_CLEAR_FLAG_8: flag_change(param(cmd, 2), param(cmd, 1), 8, 0); break;
    case SCRIPT_SET_FLAG_16: flag_change(param(cmd, 2), param(cmd, 1), 16, 1); break;
    case SCRIPT_CLEAR_FLAG_16: flag_change(param(cmd, 2), param(cmd, 1), 16, 0); break;

    case SCRIPT_ADD_ITEM: script_add_item(param(cmd, 3) ? param(cmd, 3) : r->e->actor, param(cmd, 1), param(cmd, 2)); break;
    case SCRIPT_REMOVE_ITEM: script_remove_item(param(cmd, 3) ? param(cmd, 3) : r->e->actor, param(cmd, 1), param(cmd, 2)); break;
    case SCRIPT_JUMP_IF_NO_ITEM:
        if (!script_has_item(param(cmd, 4) ? param(cmd, 4) : r->e->actor, param(cmd, 1), param(cmd, 3))) {
            r->e->line = param(cmd, 2);
        }
        break;
    case SCRIPT_RUN_ENCOUNTER:  /* RUN_ENCOUNTER */
        if (param(cmd, 6) == 2) {
            if (g_world.encounter) {
                r->yield = 1;
            } else {
                set_param(cmd, 6, 0);
            }
        } else {
            encounter_run(param(cmd, 1), param(cmd, 2), param(cmd, 3), param(cmd, 4), param(cmd, 5));
            set_param(cmd, 6, 2);
            r->yield = 1;
        }
        break;
    case SCRIPT_SET_HELD_ITEM: set(actor_at(player_if(param(cmd, 1))), ACTOR_FIELD_638, param(cmd, 2)); break;
    case SCRIPT_JUMP_IF_NOT_HELD:
        if (get(actor_at(player_if(param(cmd, 1))), ACTOR_FIELD_638) != param(cmd, 2)) {
            r->e->line = param(cmd, 3);
        }
        break;
    case SCRIPT_CHANGE_SCENE: {    /* CHANGE_SCENE */
        int scene = param(cmd, 1) + 4;

        actor_update_status(0, ACTOR_STATUS_DISABLED);
        script_reset();
        fade_black(75, 8);
        screen_clear(0);
        sound_stop_all();
        sound_play_music(0, 0);
        g_world.next_scene = scene;
        san_log("script: change to scene %d\n", scene);
        return 1;
    }
    case SCRIPT_ACTOR_ANIM: actor_anim(r, cmd); break;
    case SCRIPT_PLAY_MOVIE: play_movie(r, cmd); break;
    case SCRIPT_STOP_OBJECT_SOUNDS: {    /* the object's sounds stop */
        u8 *o = world_object_by_id(param(cmd, 1));
        int k;

        for (k = 0; k < OBJ_SLOTS; k++) {
            if (get(o, OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * k) != 0) {
                sound_stop((resource_id)get(o, OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * k));
                set(o, OBJ_SOUND_SLOTS + OBJ_SLOT_SIZE * k, 0);
            }
        }
        break;
    }
    case SCRIPT_SKIP_ON: g_scripts.skip = 1; break;
    case SCRIPT_SKIP_OFF: g_scripts.skip = 0; break;
    case SCRIPT_SET_SCENE_RECT: {
        int k = param(cmd, 1) & 0xFF;

        set(w, WS_SCENE_RECT, k);
        fade_black(25, 10);
        g_world.scene_flag1 = 1;
        if (k < 6) {
            world_set_view43_x(get(w, WS_SCENE_RECTS + 16 * k));
            world_set_camera(world_camera_x(), get(w, WS_SCENE_RECTS + 16 * k + 4));
        }
        break;
    }
    case SCRIPT_CHANGE_MUSIC: world_change_music(param(cmd, 1), (param(cmd, 2) != 0) + 1); break;
    case SCRIPT_STOP_MUSIC: world_change_music(MUSIC_NONE, 0); break;
    case SCRIPT_WAIT_2_FRAMES:  /* waits 2 frames */
        if (param(cmd, 1) >= 2) {
            set_param(cmd, 1, 0);
        } else {
            set_param(cmd, 1, param(cmd, 1) + 1);
            r->yield = 1;
        }
        break;
    case SCRIPT_SET_AMBIENT_VOLUME: {    /* an ambient sound's volume */
        const u8 *a = w + WS_AMBIENT + AMBIENT_RECORD_SIZE * (param(cmd, 1) & 15);
        int v = param(cmd, 2) + rd_s32(a + AMBIENT_DELTA);
        /* The original multiplies by the SFX and the ambient volume. */
        int volume = -((v + g_sound_sfx_volume) * (v + g_sound_ambient_volume));

        sound_set_volume(rd_u32(a + AMBIENT_RESOURCE), SAN_MIN(SAN_MAX(volume, SOUND_SILENCE), 0));
        break;
    }
    case SCRIPT_JUMP: r->e->line = param(cmd, 1) - 1; break;
    case SCRIPT_RUN_PUZZLE:  /* a puzzle takes over */
        puzzle_start(param(cmd, 1));
        r->e->line++;
        return 1;
    case SCRIPT_PALETTE_TO_GREY:  /* the palette goes grey over 22 frames */
        if (!param(cmd, 2)) {
            memcpy(g_world.matte_grey, g_screen.palette, sizeof(g_world.matte_grey));
            screen_grey_of(world_scene_palette(), g_world.matte_grey);
            set_param(cmd, 2, 1);
        }
        if (param(cmd, 1) >= 22) {
            screen_clear(0);
            set_param(cmd, 1, 0);
            set_param(cmd, 2, 0);
            r->e->line++;
            return 1;
        }
        world_grey_step(param(cmd, 1));
        set_param(cmd, 1, param(cmd, 1) + 1);
        r->yield = 1;
        break;
    case SCRIPT_WAIT_FRAMES:  /* waits param1 frames */
        if (param(cmd, 1)) {
            if (param(cmd, 2) >= param(cmd, 1)) {
                set_param(cmd, 2, 0);
            } else {
                set_param(cmd, 2, param(cmd, 2) + 1);
                r->yield = 1;
            }
        }
        break;
    case SCRIPT_WAIT_OBJECT_FRAME: {    /* waits for an object's frame */
        const u8 *o = world_object_by_id(param(cmd, 1));
        int frame = param(cmd, 2) == -1 ? get(o, OBJ_FRAME_COUNT) - 1 : param(cmd, 2);

        if (get(o, OBJ_FRAME) != frame) {
            r->yield = 1;
        }
        break;
    }
    case SCRIPT_CLOSE_MATTE_BARS:  /* the matte bars close over 22 frames */
        if (param(cmd, 1) >= 22) {
            set_param(cmd, 1, 0);
            r->yield = 0;
            g_world.matte = 0;
            g_world.script_bars = 0;
        } else {
            /* Screen_drawWideScreenBars (0x407190) */
            g_world.script_bars = 4 * param(cmd, 1);
            set_param(cmd, 1, param(cmd, 1) + 1);
            r->yield = 1;
        }
        break;
    case SCRIPT_JUMP_IF_NOT_ACTOR:
        if (r->e->actor != player_if(param(cmd, 1))) {
            r->e->line = param(cmd, 2) - 1;
        }
        break;
    case SCRIPT_SPEECH_INDEXED:
        if (param(cmd, 1) >= 0 && param(cmd, 1) < 5) {
            speech(r, cmd, 2);
        }
        break;
    case SCRIPT_SPEECH_PLAYER:
        if (param(cmd, 1) >= 0) {
            speech(r, cmd, 2);
        }
        break;
    case SCRIPT_SPEECH_ACTOR:
        if (param(cmd, 1) >= 0 && param(cmd, 1) < 20 && param(cmd, 2) >= 0) {
            speech(r, cmd, 3);
        }
        break;
    case SCRIPT_MOVE_SCENE_POS_TO_ACTOR: camera_to_actor(r, cmd); break;
    case SCRIPT_FADE_BLACK: fade_black(param(cmd, 1), param(cmd, 2)); break;
    case SCRIPT_FADE_TO_PALETTE:
        if (!g_script_headless) {
            screen_fade_to_palette(rd_u32(w + WS_PALETTE), param(cmd, 1), param(cmd, 2));
        }
        break;
    case SCRIPT_PROXY_LINE:  /* a line of a proxy, with an actor talking or objects swapped */
        if (param(cmd, 6)) {
            if (sound_is_playing(speech_sound())) {
                r->yield = 1;
                break;
            }
            set_param(cmd, 6, 0);
            if (param(cmd, 5)) {
                actor_update_status(param(cmd, 5), ACTOR_STATUS_ENABLED);
            } else if (param(cmd, 3) != param(cmd, 4)) {
                if (param(cmd, 4)) {
                    world_object_disable(param(cmd, 3));
                    world_object_start(param(cmd, 4), rd_u32(world_object_by_id(param(cmd, 4)) + OBJ_FLAGS));
                }
            }
            game_flag_clear(GAME_FLAG_SCRIPT_BUSY);
            speech_reset();
        } else {
            game_flag_set(GAME_FLAG_SCRIPT_BUSY);
            speech_play_proxy(param(cmd, 1));
            if (param(cmd, 2)) {
                actor_update_status(param(cmd, 5), ACTOR_STATUS_8);
            } else if (param(cmd, 3) != param(cmd, 4)) {
                if (param(cmd, 4)) {
                    world_object_disable(param(cmd, 4));
                }
                if (param(cmd, 3)) {
                    world_object_start(param(cmd, 3), rd_u32(world_object_by_id(param(cmd, 3)) + OBJ_FLAGS));
                }
            }
            set_param(cmd, 6, 1);
            r->yield = 1;
        }
        break;
    case SCRIPT_FACE_OBJECT: world_face(param(cmd, 1), param(cmd, 2), param(cmd, 3)); break;
    case SCRIPT_MATTE_ONCE:
    case SCRIPT_MATTE:
        g_world.matte_movie = 0;
        g_world.matte_init = 1;
        if (op == 0x49) {
            g_world.matte_sound = 1;
        }
        if (g_world.matte >= 170) {
            g_world.matte = 0;
            r->yield = 0;
            cursor_show();
        } else {
            r->yield = 1;
            if (g_world.matte == 0) {
                cursor_hide();
                g_world.matte = op == 0x49 ? 90 : 1;
            }
        }
        break;
    case SCRIPT_JUMP_IF_SOUND:  /* jumps on a sound playing (param3 1) or not */
        if ((param(cmd, 3) == 1) == (sound_playing(param(cmd, 1)) != 0)) {
            r->e->line = param(cmd, 2);
        } else {
            *guard = 0;
        }
        break;
    case SCRIPT_CHANGE_PLAYER: world_change_player(param(cmd, 1)); break;
    case SCRIPT_ACTOR_STATUS_14: {
        u8 *a = actor_at(param(cmd, 1));

        if (param(cmd, 2)) {
            if (get(a, ACTOR_STATUS) < ACTOR_STATUS_11) {
                set(a, ACTOR_STATUS, ACTOR_STATUS_14);
            }
        } else {
            set(a, ACTOR_STATUS, ACTOR_STATUS_ENABLED);
        }
        break;
    }
    case SCRIPT_STOP_SOUND:
        if (sound_playing(param(cmd, 1))) {
            sound_stop((resource_id)param(cmd, 1));
        }
        break;
    case SCRIPT_JUMP_RANDOM:
        if (game_rand() % param(cmd, 1) >= param(cmd, 2)) {
            jump(r, param(cmd, 3));
        }
        break;
    case SCRIPT_DRAW_GAME:
        g_world.skip_draw = param(cmd, 1);
        if (param(cmd, 1)) {
            screen_clear(0);
        }
        break;
    case SCRIPT_QUIT:  /* quit */
        screen_clear(0);
        g_world.next_scene = -1;
        return 1;
    case SCRIPT_JUMP_IF_OBJECT_FRAME: {    /* jumps to param9 on an object's frame */
        const u8 *o = world_object_by_id(param(cmd, 1));
        int frame, to;

        if (param(cmd, 2) == -1) {
            set_param(cmd, 2, get(o, OBJ_FRAME_COUNT) - 1);
        }
        frame = get(o, OBJ_FRAME);
        to = param(cmd, 2);
        if (param(cmd, 3) ? frame != to
            : param(cmd, 4) ? frame >= to
            : param(cmd, 5) ? frame <= to
            : param(cmd, 6) ? frame > to
            : param(cmd, 7) ? frame < to
            : param(cmd, 8) && frame == to) {
            jump(r, param(cmd, 9));
        }
        break;
    }
    case SCRIPT_FREE_ACTOR_GRAPHICS: break;   /* frees the actor's graphics: nothing is cached */
    case SCRIPT_SET_ACTOR_KIND: set(actor_at(player_if(param(cmd, 1))), ACTOR_KIND, param(cmd, 2)); break;
    case SCRIPT_SET_VARIABLE:
        set(r->rec, SCRIPT_VARIABLE, param(cmd, 2) ? game_rand() % param(cmd, 1) : param(cmd, 1));
        break;
    case SCRIPT_JUMP_IF_VARIABLE: {    /* compares the variable, jumps to param8 */
        int v = get(r->rec, SCRIPT_VARIABLE), to = param(cmd, 1);

        if (param(cmd, 2) ? v != to
            : param(cmd, 3) ? v >= to
            : param(cmd, 4) ? v <= to
            : param(cmd, 5) ? v > to
            : param(cmd, 6) ? v < to
            : param(cmd, 7) && v == to) {
            jump(r, param(cmd, 8));
        }
        break;
    }
    case SCRIPT_WALK_TO_ACTOR: walk_to_actor(r, cmd); break;
    case SCRIPT_SET_PALETTE: {
        resource_id id = scene_resource(param(cmd, 1));

        set_palette(id);
        break;
    }
    case SCRIPT_SET_OBJECT_FRAME: {
        u8 *o = world_object_by_id(param(cmd, 1));

        wr_u32(o + OBJ_FLAGS, param(cmd, 3) ? rd_u32(o + OBJ_FLAGS) | 1 : rd_u32(o + OBJ_FLAGS) & ~1u);
        set(o, OBJ_FRAME, param(cmd, 2));
        break;
    }
    case SCRIPT_OBJECT_ANIMATING: {
        u8 *o = world_object_by_id(param(cmd, 1));

        wr_u32(o + OBJ_FLAGS, param(cmd, 2) ? rd_u32(o + OBJ_FLAGS) | OBJECT_SLOW_DOWN
                                            : rd_u32(o + OBJ_FLAGS) & ~(u32)OBJECT_ANIMATING);
        if (param(cmd, 3) && (rd_u32(o + OBJ_FLAGS) & OBJECT_ANIMATING)) {
            r->yield = 1;
        }
        break;
    }
    case SCRIPT_SET_WANDER_AREA: set(actor_at(param(cmd, 1)), ACTOR_WANDER_AREA, param(cmd, 2)); break;
    case SCRIPT_SET_TRANSPARENCY:
        if (param(cmd, 2) >= 0 && param(cmd, 2) <= 3) {
            if (param(cmd, 1)) {
                u8 *o = world_object_by_id(param(cmd, 1));

                set(o, OBJ_TRANSPARENCY, param(cmd, 2) ? param(cmd, 2) + 3 : 0);
            } else {
                set(actor_at(param(cmd, 3)), ACTOR_TRANSPARENCY, param(cmd, 2));
            }
        }
        break;
    case SCRIPT_QUEUE_AREA_SCRIPT:
        script_queue(get(action_by_id(param(cmd, 1)), ACTION_SCRIPT), param(cmd, 2));
        break;
    case SCRIPT_REFLECTION:
        actor_reflect(param(cmd, 1), param(cmd, 2), param(cmd, 3), param(cmd, 4), param(cmd, 5),
                      param(cmd, 6), param(cmd, 7), param(cmd, 8), param(cmd, 9));
        break;
    case SCRIPT_CLEAR_REFLECTION:  /* sntrm.exe 0x4019F0 Actor_clearFields */
        memset(actor_at(param(cmd, 1)) + ACTOR_REFLECTION, 0, 52); break;
    case SCRIPT_WAIT_OBJECT_END: {
        u8 *o = world_object_by_id(param(cmd, 1));

        if (get(o, OBJ_FRAME) == get(o, OBJ_FRAME_COUNT) - 1) {
            wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~(u32)OBJECT_ANIMATING);
        } else {
            r->yield = 1;
        }
        break;
    }
    case SCRIPT_SET_AREA_FLAG: {
        u8 *a = action_by_id(param(cmd, 1));

        wr_u32(a + ACTION_FLAGS, param(cmd, 2) ? rd_u32(a + ACTION_FLAGS) | 1 : rd_u32(a + ACTION_FLAGS) & ~1u);
        break;
    }
    case SCRIPT_CHANGE_PLAYER_CHAPTER9:
        /* Starts the change, then waits for its end (next_player -1). */
        if (param(cmd, 2)) {
            if (g_world.next_player == -1) {
                set_param(cmd, 2, 0);
            } else {
                r->yield = 1;
            }
        } else {
            chapter9_change_player(param(cmd, 1));
            set_param(cmd, 2, 1);
            r->yield = 1;
        }
        break;
    case SCRIPT_SHOW_MENU:  /* Menu_show (0x4154F0): the game loop opens it */
        g_world.show_menu = 1;
        break;
    case SCRIPT_WAIT_SPEECH:  /* waits for the speech */
        if (!sound_playing((int)speech_sound())) {
            if (param(cmd, 1)) {
                script_hold(0);
            } else {
                set_param(cmd, 1, 1);
            }
        } else {
            if (param(cmd, 1)) {
                script_hold(1);
            }
            r->yield = 1;
        }
        break;
    default:
        break;
    }
    return 0;
}

/* sntrm.exe 0x402120 Script_process. SAN_SCRIPT_TRACE=1 prints each
 * command run. */
int g_script_trace = -1;
void (*g_script_watch)(enum script_event event, int entry, int script, int actor, int line,
                       const u8 *cmd);

int script_process(void)
{
    int i, next;

    if (g_script_trace < 0) {
        g_script_trace = getenv("SAN_SCRIPT_TRACE") != NULL;
    }
    game_flag_set(GAME_FLAG_SCRIPT_BUSY);
    i = g_scripts.first;
    while (i != 0 && g_scripts.entries[i].script != -1) {
        struct run r;
        int guard = 0;

        next = g_scripts.entries[i].next;
        r.e = &g_scripts.entries[i];
        r.rec = record(r.e->script);
        r.yield = r.done = 0;
        if (r.rec == NULL) {
            san_log("script %d: no such script\n", r.e->script);
            unlink_entry(i);
            i = next;
            continue;
        }
        while (!r.yield) {
            u8 *cmd;

            if (++guard > 1000) {
                /* The original stops the game ("ProcessActionList bounds
                 * error"); this drops the script. */
                san_log("script %d: more than 1000 commands in a frame\n", r.e->script);
                unlink_entry(i);
                break;
            }
            if (r.e->line < 0 || r.e->line >= SCRIPT_LINES) {
                san_log("script %d: line %d out of the script\n", r.e->script, r.e->line);
                unlink_entry(i);
                break;
            }
            cmd = r.rec + (u32)r.e->line * SCRIPT_COMMAND_SIZE;
            if (g_script_trace) {
                fprintf(stderr, "frame %u script %d line %d: %02X %d %d %d %d %d %d\n",
                        (unsigned)g_world.frames, r.e->script, r.e->line, (unsigned)rd_s32(cmd + CMD_OPCODE),
                        param(cmd, 1), param(cmd, 2), param(cmd, 3), param(cmd, 4),
                        param(cmd, 5), param(cmd, 6));
            }
            if (g_script_watch != NULL) {
                g_script_watch(SCRIPT_EVENT_COMMAND, i, r.e->script, r.e->actor, r.e->line, cmd);
            }
            if (command(&r, cmd, &guard)) {
                return 1;
            }
            if (r.yield && g_script_watch != NULL) {
                g_script_watch(SCRIPT_EVENT_WAITS, i, r.e->script, r.e->actor, r.e->line, cmd);
            }
            if (!r.yield) {
                r.e->line++;
            }
            if (r.done) {
                unlink_entry(i);
                break;
            }
        }
        i = next;
    }
    game_flag_clear(GAME_FLAG_SCRIPT_BUSY);
    return 0;
}
