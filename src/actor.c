/*
 * actor.c - actors (see actor.h).
 */

#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "cursor.h"
#include "chapters/chapter.h"
#include "chapters/chapter2.h"
#include "chapters/chapter9.h"
#include "chapters/chapter11.h"
#include "game.h"
#include "graphic.h"
#include "polygon.h"
#include "screen.h"
#include "sound.h"
#include "speech.h"
#include "script.h"
#include "walk.h"
#include "world.h"

/* g_actorEnableForStatus7: lets an actor in status 7 stand again. */
int g_actor_enable_status7;

static u8 *actor(int index)
{
    return scene_actor(&g_world.file, index);
}

static int get(int index, int field)
{
    return rd_s32(actor(index) + field);
}

static void set(int index, int field, int value)
{
    wr_s32(actor(index) + field, value);
}

static int chapter(void)
{
    return (int)scene_world_u32(&g_world.file, WS_CHAPTER);
}

static int named(int index, const char *name)
{
    const char *n = (const char *)actor(index) + ACTOR_NAME;

    return strncmp(n, name, 52) == 0;
}

static int folded(int direction)
{
    return direction > 4 ? 8 - direction : direction;
}

u32 actor_graphic(int index, int slot)
{
    int dir = folded(get(index, ACTOR_DIRECTION));

    if (slot + dir < 0 || slot + dir >= 55) {
        return 0;
    }
    return rd_u32(actor(index) + ACTOR_GRAPHICS + 4 * (slot + dir));
}

static u32 graphic_slot(int index, int slot)
{
    return slot >= 0 && slot < 55 ? rd_u32(actor(index) + ACTOR_GRAPHICS + 4 * slot) : 0;
}

static int frame_count(u32 id)
{
    return id != 0 ? graphic_frame_count(id) : 0;
}

/* The resource of `slot` for the actor's direction, its frame count, and
 * frame 0. The export passes a garbage register to
 * GraphicResource_getFrameCount; the machine code passes the graphic just
 * chosen (0x4075B1). */
static void set_animation(int index, int slot)
{
    u32 id = actor_graphic(index, slot);

    set(index, ACTOR_RESOURCE, (int)id);
    set(index, ACTOR_FRAME_COUNT, frame_count(id));
    set(index, ACTOR_FRAME, 0);
}

/* sntrm.exe 0x407260 Actor_isDefaultDirection: whether the actor has its
 * own graphic in `slot`, not the standing one again. */
int actor_has_animation(int index, int slot)
{
    return graphic_slot(index, slot) != graphic_slot(index, 5);
}

/* sntrm.exe 0x4072A0 Actor_updateStatus */
void actor_update_status(int index, enum actor_status status)
{
    int old = get(index, ACTOR_STATUS);

    switch ((int)status) {
    case ACTOR_STATUS_16:
        set_animation(index, 15);
        break;
    case ACTOR_STATUS_15:
        set_animation(index, 10);
        break;
    case ACTOR_STATUS_18:
        if (chapter() == 2) {
            chapter2_status18(index);
        }
        break;
    case ACTOR_STATUS_IDLE:
        if (g_world.encounter) {
            return;
        }
        /* A second idle animation, half of the time, if it has one. */
        set(index, ACTOR_RESOURCE,
            (int)actor_graphic(index, game_rand() % 2 == 1 && actor_has_animation(index, 15) ? 15 : 10));
        set(index, ACTOR_FRAME_COUNT, frame_count((u32)get(index, ACTOR_RESOURCE)));
        set(index, ACTOR_FRAME, 0);
        break;
    case ACTOR_STATUS_ENABLED:
    case ACTOR_STATUS_6:
    case ACTOR_STATUS_14:
    case ACTOR_STATUS_DISABLED:
        /* Disabled also calls Screen_setFlag(-1), for the cursor. */
        set_animation(index, 5);
        break;
    case ACTOR_STATUS_WALKING:
    case ACTOR_STATUS_12:
        if (chapter() == 2 && index == g_world.player
            && (old == ACTOR_STATUS_18 || old == ACTOR_STATUS_16 || old == ACTOR_STATUS_17)) {
            return;
        }
        if (old != ACTOR_STATUS_15 && old != ACTOR_STATUS_18 && old != ACTOR_STATUS_14
            && old != ACTOR_STATUS_ENABLED && old != ACTOR_STATUS_IDLE) {
            return;
        }
        set_animation(index, 0);
        if (old == ACTOR_STATUS_18 || old == ACTOR_STATUS_14 || old == ACTOR_STATUS_15) {
            status = ACTOR_STATUS_12;
        }
        break;
    case ACTOR_STATUS_WALKING_PATH:
    case ACTOR_STATUS_13:
        if (chapter() == 2 && chapter2_no_walk(index)) {
            return;
        }
        /* The frame count is the one of slot 0, whatever the direction
         * (0x407660). */
        set(index, ACTOR_FRAME, 0);
        set(index, ACTOR_RESOURCE, (int)actor_graphic(index, 0));
        set(index, ACTOR_FRAME_COUNT, frame_count(graphic_slot(index, 0)));
        break;
    case ACTOR_STATUS_3:
    case ACTOR_STATUS_19:
        if (named(index, "Big Crow")) {
            status = ACTOR_STATUS_ENABLED;
        }
        break;
    case ACTOR_STATUS_7:
        if (chapter() == 2) {
            chapter2_status7(index);
        }
        break;
    case ACTOR_STATUS_8:
    case ACTOR_STATUS_10:
    case ACTOR_STATUS_17:
        set_animation(index, 20);
        break;
    default:
        break;
    }
    set(index, ACTOR_STATUS, (int)status);
}

/* sntrm.exe 0x407A00 Actor_updateFromDirection */
void actor_update_from_direction(int index, int direction)
{
    set(index, ACTOR_DIRECTION, direction);
    if (get(index, ACTOR_KIND) == 5) {
        return;
    }
    switch (get(index, ACTOR_STATUS)) {
    case ACTOR_STATUS_ENABLED:
    case ACTOR_STATUS_DISABLED:
    case ACTOR_STATUS_14:
        set(index, ACTOR_RESOURCE, (int)actor_graphic(index, 5));
        set(index, ACTOR_FRAME_COUNT, frame_count((u32)get(index, ACTOR_RESOURCE)));
        break;
    case ACTOR_STATUS_18:
        if (chapter() == 2 && index == 11) {
            set(index, ACTOR_RESOURCE, (int)actor_graphic(index, 0));
        }
        break;
    case ACTOR_STATUS_WALKING:
    case ACTOR_STATUS_WALKING_PATH:
    case ACTOR_STATUS_12:
        set(index, ACTOR_RESOURCE, (int)actor_graphic(index, 0));
        break;
    case ACTOR_STATUS_8:
        set(index, ACTOR_RESOURCE, (int)actor_graphic(index, 20));
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x40A260 Actor_setPosition (direction 8 keeps it) */
void actor_set_position(int index, int x, int y, int direction, int frame)
{
    set(index, ACTOR_X1, x - get(index, ACTOR_X2));
    set(index, ACTOR_Y1, y - get(index, ACTOR_Y2));
    if (direction != 8) {
        actor_update_from_direction(index, direction);
    }
    if (frame > 0) {
        set(index, ACTOR_FRAME, frame);
    }
}

/* sntrm.exe 0x405830 Actor_getDistanceForFrame. Frames past the 20 of a
 * table read into the next one, as in the original. */
int actor_step(int index, int direction, int frame)
{
    int table;

    switch (direction) {
    case 0:
    case 4:
        table = ACTOR_STEPS_NS;
        break;
    case 1:
    case 3:
    case 5:
    case 7:
        table = ACTOR_STEPS_DIAGONAL;
        break;
    case 2:
    case 6:
        table = ACTOR_STEPS_EW;
        break;
    default:
        return direction;
    }
    if (frame < 0 || table + 4 * frame + 4 > ACTOR_RECORD_SIZE) {
        return 0;
    }
    return get(index, table + 4 * frame);
}

/* The walking frame for the step tables: frames past the count are
 * played backwards. */
static int walk_frame(int index)
{
    int frame = get(index, ACTOR_FRAME), count = get(index, ACTOR_FRAME_COUNT);

    return frame >= count ? 2 * count - frame - 1 : frame;
}

/* sntrm.exe 0x405670 Actor_getDistance, as Actor_update uses it: the
 * length of this frame's step. */
static int frame_step(int index)
{
    return abs(actor_step(index, get(index, ACTOR_DIRECTION), walk_frame(index)));
}

int actor_frame_step(int index)
{
    return frame_step(index);
}

/* sntrm.exe 0x40EF50 Actor_isOnScreen: the actor's rect meets the 640 x
 * 480 view, which in the wide view is its 4:3 middle; `wide` takes the
 * whole wide view instead (what the player sees, for clicks). */
int actor_on_screen(int index, int wide)
{
    int cx = wide ? world_camera_x() : world_view43_x(), cy = world_camera_y();
    int vw = wide ? world_visible_width() : 640;
    int x1 = get(index, ACTOR_X1), y1 = get(index, ACTOR_Y1);
    int l = get(index, ACTOR_RECT) + x1, t = get(index, ACTOR_RECT + 4) + y1;
    int r = get(index, ACTOR_RECT + 8) + x1, b = get(index, ACTOR_RECT + 12) + y1;

    if (!(get(index, ACTOR_FLAGS) & ACTOR_VISIBLE)) {
        return 0;
    }
    return SAN_MAX(l, cx) < SAN_MIN(r, cx + vw) && SAN_MAX(t, cy) < SAN_MIN(b, cy + 480);
}

/* sntrm.exe 0x406970 Scene_rectIntersect */
static int boxes_meet(int x, int y, int x1, int y1, int x2, int y2, int x3, int y3)
{
    return y1 >= y2 && y <= y3 && x <= x3 && x1 >= x2;
}

/* sntrm.exe 0x4103B0 Actor_canMoveCheckActors: whether a step from
 * (x, y) in `direction` keeps the feet clear of the other actors. Actor
 * 0 may be passed when walking away from it. */
int actor_clear_of_others(int index, int x, int y, int direction)
{
    int step = actor_step(index, direction, walk_frame(index));
    int hw = get(index, ACTOR_HALF_WIDTH), hh = get(index, ACTOR_HALF_HEIGHT);
    int ty = y + walk_delta[direction & 7][1] * step - hh - 10;
    int by = ty + 2 * hh + 20;
    int lx = x + walk_delta[direction & 7][0] * step - hw - 10;
    int rx = lx + 2 * hw + 20;
    int i, n = scene_actor_count(&g_world.file);

    for (i = 0; i < n; i++) {
        int fx, fy, ohw, ohh, l, t, r, b;

        if (i == index || actor_on_screen(i, 0) != 1 || get(i, ACTOR_KIND) != 0) {
            continue;
        }
        fx = get(i, ACTOR_X1) + get(i, ACTOR_X2);
        fy = get(i, ACTOR_Y1) + get(i, ACTOR_Y2);
        ohw = get(i, ACTOR_HALF_WIDTH);
        ohh = get(i, ACTOR_HALF_HEIGHT);
        t = fy - ohh - 10;
        b = fy + 2 * ohh + 10;
        l = fx - ohw - 15;
        r = fx + 2 * ohw + 15;
        if (i == g_world.player && chapter() != 11) {
            t -= 10;
            l -= 10;
            b += 10;
            r += 10;
        }
        if (!boxes_meet(lx, ty, rx, by, l, t, r, b)) {
            continue;
        }
        if (i != 0) {
            return 0;
        }
        l += 10;
        t += 10;
        r -= 10;
        b -= 10;
        /* Walking into actor 0 is refused; away from it is allowed. */
        switch (get(index, ACTOR_DIRECTION)) {
        case 1:
            if (l < lx && t < ty) {
                return 0;
            }
            break;
        case 0:
            if (t < ty) {
                return 0;
            }
            break;
        case 2:
            if (l < lx) {
                return 0;
            }
            break;
        case 3:
            if (l < lx && t > ty) {
                return 0;
            }
            break;
        case 4:
            if (b > by) {
                return 0;
            }
            break;
        case 6:
            if (r > rx) {
                return 0;
            }
            break;
        case 7:
            if (r > rx && t < ty) {
                return 0;
            }
            break;
        default:
            break;
        }
        if (boxes_meet(lx, ty, rx, by, l, t, r, b)) {
            return 0;
        }
    }
    return 1;
}

/* sntrm.exe 0x408B20 Actor_canMove: whether `count` pixels from (x, y)
 * in `direction` (after one first pixel, unless `from_here`) stay in the
 * walkable areas, the scene and clear of the other actors. */
int actor_can_move(int index, int x, int y, int direction, int count, int from_here)
{
    int kind = get(index, ACTOR_KIND), px = x, py = y, i;

    if (kind == 1 || kind == 4) {
        return 1;
    }
    direction &= 7;
    if (!from_here) {
        x += walk_delta[direction][0];
        y += walk_delta[direction][1];
    }
    if (kind == 0) {
        if (!world_in_scene_rect(x, y) || !actor_clear_of_others(index, px, py, direction)) {
            return 0;
        }
    }
    for (i = 0; i < count; i++) {
        if (world_find_action_area(1, x, y) == -1) {
            return 0;
        }
        x += walk_delta[direction][0];
        y += walk_delta[direction][1];
    }
    return 1;
}

/* sntrm.exe 0x408C40 Actor_updateCoordinatesForDirection */
static void move_point(int index, int direction, int delta)
{
    set(index, ACTOR_X1, get(index, ACTOR_X1) + walk_delta[direction & 7][0] * delta);
    set(index, ACTOR_Y1, get(index, ACTOR_Y1) + walk_delta[direction & 7][1] * delta);
}

/* sntrm.exe 0x408D00 Actor_move, without the footstep sounds. */
void actor_move(int index, int direction, int delta)
{
    set(index, ACTOR_LAST_UPDATE, (int)g_world.frames);
    switch (get(index, ACTOR_STATUS)) {
    case ACTOR_STATUS_18:
        if (chapter() == 2) {
            move_point(index, direction, delta);
        }
        break;
    case ACTOR_STATUS_WALKING:
    case ACTOR_STATUS_WALKING_PATH:
    case ACTOR_STATUS_12:
    case ACTOR_STATUS_13:
        move_point(index, direction, delta);
        set(index, ACTOR_FRAME, (get(index, ACTOR_FRAME) + 1) % SAN_MAX(get(index, ACTOR_FRAME_COUNT), 1));
        break;
    default:
        break;
    }
}

/* sntrm.exe 0x409230 Actor_update_409230: stops walking. */
void actor_stop(int index)
{
    actor_update_status(index, get(index, ACTOR_STATUS) <= ACTOR_STATUS_11 ? ACTOR_STATUS_ENABLED
                                                              : ACTOR_STATUS_14);
    walk_path_set(index, rd_s32(scene_path(&g_world.file, index) + PATH_COUNT), 0);
}

/* Not in the original: a script that takes the player over often walks
 * him a few pixels back first (to the foot of a stair he walked into),
 * and the path's direction turns him to face the other way for those
 * few frames. Such a short walk back keeps his facing: he steps back,
 * the walk frames playing backwards. `move` is the path's direction. */
#define BACK_STEP_MAX 32    /* pixels, the path's length */

#define BACK_STEP_FRAMES 10  /* since the player walked by himself */

static struct {
    int on, move;
    int face;           /* while he last walked by himself */
    u32 walked;         /* the frame of that */
} s_back;

static int path_length(int index)
{
    const u8 *a = scene_actor(&g_world.file, index);
    int x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2), y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
    int n = rd_s32(scene_path(&g_world.file, index) + PATH_COUNT), i, length = 0;

    for (i = 0; i < n; i++) {
        int px, py, d;

        walk_path_point(index, i, &px, &py, &d);
        length += SAN_MAX(abs(px - x), abs(py - y));
        x = px;
        y = py;
    }
    return length;
}

/* sntrm.exe 0x408910 Actor_processStatus: walks to (x, y). The original
 * says a line (Speech_playIndexed(1)) when `say_no` and there is no way.
 * For the player only scripts call it (clicks walk through world.c). */
int actor_walk_to(int index, int x, int y, int say_no)
{
    int face = s_back.face;
    int recent = index == g_world.player && g_world.frames - s_back.walked <= BACK_STEP_FRAMES;

    if (index == g_world.player) {
        s_back.on = 0;
    }
    if (walk_find_path(index, x, y)) {
        int move = get(index, ACTOR_DIRECTION), turn = (move - face + 8) % 8;

        if (recent && turn >= 3 && turn <= 5 && path_length(index) <= BACK_STEP_MAX) {
            s_back.on = 1;
            s_back.move = move;
            actor_update_from_direction(index, face);
        }
        actor_update_status(index, get(index, ACTOR_STATUS) <= ACTOR_STATUS_11 ? ACTOR_STATUS_WALKING_PATH
                                                                  : ACTOR_STATUS_13);
        return 1;
    }
    if (say_no) {
        speech_play_indexed(1);
    }
    return 0;
}

static void next_frame(int index)
{
    set(index, ACTOR_FRAME, (get(index, ACTOR_FRAME) + 1) % SAN_MAX(get(index, ACTOR_FRAME_COUNT), 1));
}

/* Every 300 frames, half of the time, an idle animation (status 9). */
static void maybe_idle(int index)
{
    if (g_world.frames - (u32)get(index, ACTOR_LAST_UPDATE) > 300) {
        if (game_rand() % 100 < 50 && !g_world.speech && actor_has_animation(index, 10)) {
            actor_update_status(index, ACTOR_STATUS_IDLE);
        }
        set(index, ACTOR_LAST_UPDATE, (int)g_world.frames);
    }
}

static int rand_mod(int n)
{
    int r = game_rand();

    return n > 0 ? r % n : 0;
}

/* sntrm.exe 0x40C340 Actor_updateStatusEnabled: standing. Non-player
 * actors wander in their area now and then. */
static void update_enabled(int index)
{
    next_frame(index);
    if (!named(index, "Crow")) {
        maybe_idle(index);
    }
    if (index == g_world.player) {
        if (g_world.last_idle_line != 0 && g_world.frames - g_world.last_idle_line > 500) {
            if (!game_flag_get(GAME_FLAG_SCRIPT_BUSY) && (get(index, ACTOR_FLAGS) & ACTOR_VISIBLE)
                && !g_world.encounter && !g_world.speech && game_rand() % 100 < 50) {
                /* A line of Max's own while he idles. */
                if (chapter() == 13) {
                    speech_play_player(507);
                } else {
                    speech_play_indexed(4);
                }
            }
            set(index, ACTOR_LAST_UPDATE, (int)g_world.frames);
            g_world.last_idle_line = g_world.frames;
        }
        return;
    }
    if (named(index, "Big Crow")) {
        /* Flies across from one of four corners. */
        static const int from[4][2] = { { 10, 1350 }, { 300, 0 }, { 1560, -100 }, { 1150, 1400 } };
        static const int to[4][2] = { { 1460, -100 }, { 1700, 1400 }, { -300, 1470 }, { -250, 0 } };

        if (game_rand() % 10 < 5) {
            int r = (signed char)game_rand() % 4;

            if (r >= 0) {
                actor_set_position(index, from[r][0], from[r][1], 0, 0);
                actor_walk_to(index, to[r][0], to[r][1], 0);
            }
        }
        return;
    }
    if (chapter() == 2 && index == 8) {
        chapter2_round();
        return;
    }
    if (get(index, ACTOR_KIND) == 4) {
        struct graphic_frame bg;
        int x, y;

        if (graphic_frame(scene_world_u32(&g_world.file, WS_BACKGROUND), 0, &bg)) {
            x = rand_mod(bg.width + 200) - 100;
            y = rand_mod(bg.height + 200) - 100;
            actor_walk_to(index, x, y, 0);
        }
        return;
    }
    if (game_rand() % 1000 < 5 || named(index, "Crow")) {
        int id = get(index, ACTOR_WANDER_AREA), area;
        const u8 *poly;
        int l, t, r, b, x, y;

        if (id == -1 || (area = world_random_action_by_id(id)) == -1) {
            return;
        }
        poly = scene_polygon(&g_world.file, rd_s32(scene_action(&g_world.file, area) + ACTION_POLYGON));
        if (poly == NULL) {
            return;
        }
        l = rd_s32(poly + POLYGON_RECT);
        t = rd_s32(poly + POLYGON_RECT + 4);
        r = rd_s32(poly + POLYGON_RECT + 8);
        b = rd_s32(poly + POLYGON_RECT + 12);
        y = t + rand_mod(b - t);
        x = l + rand_mod(r - l);
        if (walk_in_area(x, y, area) == -1
            && (chapter() != 2 || (!named(index, "Crow") && !named(index, "Big Crow")))) {
            /* Outside the area: one of its corners instead. */
            int k = rand_mod(rd_s32(poly));

            if (!g_world.no_wander) {
                actor_walk_to(index, rd_s32(poly + 4 + 8 * k), rd_s32(poly + 8 + 8 * k), 0);
            }
        } else if (!g_world.no_wander) {
            actor_walk_to(index, x, y, 0);
        }
    }
}

/* sntrm.exe 0x4093D0 Actor_isResourcePresent: in status 9, whether the
 * animation playing is one of graphics 15 .. 19 (the idle ones that go
 * with a line). Graphics 10 .. 14 are not. */
int actor_idle_with_line(int index)
{
    int k;

    if (get(index, ACTOR_STATUS) != ACTOR_STATUS_IDLE) {
        return 0;
    }
    for (k = 10; k < 20; k++) {
        if (get(index, ACTOR_GRAPHICS + 4 * k) == get(index, ACTOR_RESOURCE)) {
            return k >= 15;
        }
    }
    return 0;
}

/* sntrm.exe 0x40CAC0 Actor_updateStatus9: an idle animation, once; Max
 * says something with some of them. */
static void update_idle(int index)
{
    if (index == g_world.player && chapter() != 9
        && rd_s32(g_world.file.world + WS_PLAYER_TYPE) == 0 && get(index, ACTOR_FRAME) == 0
        && actor_idle_with_line(index) && !sound_is_playing(speech_sound())) {
        speech_play_player(13);
    }
    set(index, ACTOR_FRAME, get(index, ACTOR_FRAME) + 1);
    if (get(index, ACTOR_FRAME) == get(index, ACTOR_FRAME_COUNT)) {
        actor_update_status(index, ACTOR_STATUS_ENABLED);
        set(index, ACTOR_LAST_UPDATE, (int)g_world.frames);
    }
}

/* sntrm.exe 0x40C1B0 Actor_updateStatus3_19: plays once, then 7 or 20. */
static void update_once(int index)
{
    int frame = get(index, ACTOR_FRAME), status = get(index, ACTOR_STATUS);

    if (chapter() == 2 && frame == 6 && status >= ACTOR_STATUS_12) {
        if (index == g_world.player) {
            chapter2_status19_player();
        }
        set(index, ACTOR_FRAME, frame + 1);
        return;
    }
    if (frame < get(index, ACTOR_FRAME_COUNT) - 1) {
        set(index, ACTOR_FRAME, frame + 1);
    } else {
        actor_update_status(index, status <= 11 ? ACTOR_STATUS_7 : ACTOR_STATUS_20);
    }
}

/* Status 1 and 12: straight on, or a little to either side. */
static void walk_straight(int index)
{
    static const int turns[5] = { 0, 1, 7, 2, 6 };
    int step = frame_step(index), dir = get(index, ACTOR_DIRECTION), i;
    int x = get(index, ACTOR_X1) + get(index, ACTOR_X2);
    int y = get(index, ACTOR_Y1) + get(index, ACTOR_Y2);

    for (i = 0; i < 5; i++) {
        int d = (dir + turns[i]) % 8;

        if (actor_can_move(index, x, y, d, step, 0)) {
            actor_move(index, d, step);
            return;
        }
    }
}

/* Status 2 and 13: along the path from walk_find_path. */
static void walk_path(int index)
{
    int back = index == g_world.player && s_back.on;
    int step = frame_step(index), slack = step + 1, dir = back ? s_back.move : get(index, ACTOR_DIRECTION);
    int x = get(index, ACTOR_X1) + get(index, ACTOR_X2);
    int y = get(index, ACTOR_Y1) + get(index, ACTOR_Y2);
    const u8 *p = scene_path(&g_world.file, index);
    int current = rd_s32(p + PATH_CURRENT), count = rd_s32(p + PATH_COUNT);
    int tx, ty, unused;

    walk_path_point(index, current, &tx, &ty, &unused);
    if (x < tx - slack || x > tx + slack || y < ty - slack || y > ty + slack) {
        if (actor_can_move(index, x, y, dir, step, 0)) {
            actor_move(index, dir, step);
            if (back) {
                /* The frame actor_move took forward, and one more back. */
                int n = SAN_MAX(get(index, ACTOR_FRAME_COUNT), 1);

                set(index, ACTOR_FRAME, (get(index, ACTOR_FRAME) + 2 * n - 2) % n);
            }
        } else {
            actor_stop(index);
        }
        return;
    }
    /* At the point: step onto it, then on to the next. */
    {
        int area = world_find_action_area(1, tx, ty), kind = get(index, ACTOR_KIND);

        if (kind == 1 || kind == 4) {
            area = 1;
        }
        if (area == -1 && current >= count - 1) {
            actor_stop(index);
            return;
        }
    }
    next_frame(index);
    if (actor_clear_of_others(index, tx, ty, dir) == 1) {
        set(index, ACTOR_X1, tx - get(index, ACTOR_X2));
        set(index, ACTOR_Y1, ty - get(index, ACTOR_Y2));
        if (current < count - 1) {
            int nx, ny, ndir;

            wr_s32(scene_path(&g_world.file, index) + PATH_CURRENT, ++current);
            walk_path_point(index, current, &nx, &ny, &ndir);
            if (back) {
                s_back.move = ndir;
            } else {
                actor_update_from_direction(index, ndir);
            }
            return;
        }
    }
    actor_stop(index);
}

/* sntrm.exe 0x4011E0 Actor_updateFinish: when the feet enter another
 * walkable area, runs the scripts of the two areas and, for the player,
 * fades to the new area's palette. */
static void update_area(int index)
{
    int area, old, palette, old_palette, n = scene_action_count(&g_world.file);
    const u8 *a;

    if (get(index, ACTOR_KIND) == 4 || !(get(index, ACTOR_FLAGS) & ACTOR_VISIBLE)) {
        return;
    }
    area = world_find_action_area(1, get(index, ACTOR_X1) + get(index, ACTOR_X2),
                                  get(index, ACTOR_Y1) + get(index, ACTOR_Y2));
    old = get(index, ACTOR_AREA);
    if (area == old || area == -1) {
        return;
    }
    a = scene_action(&g_world.file, area);
    if (!(rd_u32(a + ACTION_FLAGS) & 1)) {
        return;
    }
    old_palette = old >= 0 && old < n ? rd_s32(scene_action(&g_world.file, old) + ACTION_PALETTE) : 0;
    if (!g_scripts.skip) {
        if (old >= 0 && old < n) {
            script_queue(rd_s32(scene_action(&g_world.file, old) + ACTION_SCRIPT_LEAVE), index);
        }
        script_queue(rd_s32(a + ACTION_SCRIPT), index);
    }
    /* Screen_startPaletteFadeThread(id, ms, 3); the order of the fade's
     * steps and step time is not checked yet. */
    palette = rd_s32(a + ACTION_PALETTE);
    if (index == 0 && palette != old_palette) {
        screen_fade_to_palette(palette != 0 ? (u32)palette
                                            : scene_world_u32(&g_world.file, WS_PALETTE),
                               palette != 0 ? 50 : 100, 3);
    }
    set(index, ACTOR_AREA, area);
}

/* sntrm.exe 0x40B740 Actor_update, once a frame for each actor. Not yet:
 * the chapter 2 and 11 scenes (statuses 12, 15 to 18 and 21 there), the
 * chapter hooks (a table at 0x445158), speech, sounds and reflections
 * (Actor_updateDirection, 0x401320). */
void actor_update(int index)
{
    int status;

    if (index == g_world.player) {
        int st = get(index, ACTOR_STATUS);

        /* His own walks only: the cursor is shown while he has control. */
        if (!cursor_hidden() && !s_back.on
            && (st == ACTOR_STATUS_WALKING || st == ACTOR_STATUS_12 || st == ACTOR_STATUS_WALKING_PATH
                || st == ACTOR_STATUS_13)) {
            s_back.face = get(index, ACTOR_DIRECTION);
            s_back.walked = g_world.frames;
        }
        if (s_back.on && st != ACTOR_STATUS_WALKING_PATH && st != ACTOR_STATUS_13) {
            s_back.on = 0;
        }
    }


    if (!(get(index, ACTOR_FLAGS) & ACTOR_VISIBLE)) {
        return;
    }
    status = get(index, ACTOR_STATUS);
    switch (status) {
    case ACTOR_STATUS_WALKING:
        walk_straight(index);
        break;
    case ACTOR_STATUS_WALKING_PATH:
    case ACTOR_STATUS_13:
        walk_path(index);
        break;
    case ACTOR_STATUS_3:
    case ACTOR_STATUS_19:
        update_once(index);
        break;
    case ACTOR_STATUS_ENABLED:
        if (get(index, ACTOR_KIND) != 5) {
            update_enabled(index);
        }
        break;
    case ACTOR_STATUS_DISABLED:
        next_frame(index);
        maybe_idle(index);
        break;
    case ACTOR_STATUS_6:
    case ACTOR_STATUS_10:
        next_frame(index);
        break;
    case ACTOR_STATUS_7:
        if (g_actor_enable_status7) {
            g_actor_enable_status7 = 0;
            actor_update_status(index, ACTOR_STATUS_ENABLED);
        }
        break;
    case ACTOR_STATUS_8:
        /* Talking until its speech ends; with no sound yet, it ends now. */
        if (g_world.encounter || get(index, ACTOR_SOUND) == 0) {
            next_frame(index);
        } else {
            actor_update_status(index, ACTOR_STATUS_ENABLED);
            set(index, ACTOR_SOUND, 0);
        }
        break;
    case ACTOR_STATUS_IDLE:
        update_idle(index);
        break;
    case ACTOR_STATUS_12:
        if (chapter() == 2 && chapter2_update(index)) {
            return;
        }
        if (chapter() == 11 && chapter11_update(index)) {
            return;
        }
        walk_straight(index);
        break;
    case ACTOR_STATUS_14:    /* sntrm.exe 0x40CA40 Actor_updateStatus14 */
        next_frame(index);
        set(index, ACTOR_LAST_UPDATE, (int)g_world.frames);
        if (chapter() == 2) {
            chapter2_update(index);
        } else if (chapter() == 11) {
            chapter11_update(index);
        }
        break;
    case ACTOR_STATUS_15:
    case ACTOR_STATUS_16:
    case ACTOR_STATUS_17:
    case ACTOR_STATUS_18:
        if (chapter() == 2) {
            chapter2_update(index);
        } else if (chapter() == 11) {
            chapter11_update(index);
        }
        break;
    case ACTOR_STATUS_21:
        chapter9_status21(index);
        break;
    default:
        break;
    }
    /* g_specFunctions for the others (before Actor_updateDirection). */
    if (index != g_world.player && chapter() != 9) {
        chapter_actor(index);
    }
    actor_update_reflection(index);
    if (get(index, ACTOR_KIND) != 5) {
        update_area(index);
    }
}

void actor_reflect(int index, int image, int area_id, int type, int dx, int dy, int has,
                   int x, int y)
{
    int area = area_id != -1 ? world_action_index(area_id) : -1;
    /* cos and sin of 30 degrees, times 1000, as the original's casts */
    const int c = 866, sn = 500;

    set(index, ACTOR_REFLECTED_BY, image);
    set(index, ACTOR_REFLECT_AREA, area);
    set(index, ACTOR_REFLECT_TYPE, type);
    set(index, ACTOR_REFLECT_DX, dx);
    set(index, ACTOR_REFLECT_DY, dy);
    set(index, ACTOR_HAS_REFLECTION, has);
    if (area == -1) {
        x = y = 0;
    } else if (x == 0) {
        /* The polygon's corner on that side. */
        const u8 *poly = scene_polygon(&g_world.file,
                                       rd_s32(scene_action(&g_world.file, area) + ACTION_POLYGON));
        int n = (int)(rd_u32(poly) & 0xFFFF), k;

        x = rd_s32(poly + 4);
        y = rd_s32(poly + 8);
        for (k = 1; k < n; k++) {
            int px = rd_s32(poly + 4 + 8 * k), py = rd_s32(poly + 8 + 8 * k);

            switch (type) {
            case 0: if (y > py) y = py; break;
            case 4: if (y < py) y = py; break;
            case 1:
                if (y > py) {
                    y = py;
                }
                if (x > px) x = px;
                break;
            case 7:
                if (y > py) {
                    y = py;
                }
                if (x < px) x = px;
                break;
            case 3:
                if (y < py) y = py;
                if (x > px) x = px;
                break;
            case 2: if (x > px) x = px; break;
            case 5:
                if (y < py) y = py;
                if (x < px) x = px;
                break;
            case 6: if (x < px) x = px; break;
            case 8: x = y = 0; break;
            default: break;
            }
        }
    }
    set(index, ACTOR_REFLECT_X, x);
    set(index, ACTOR_REFLECT_Y, y);
    set(index, ACTOR_REFLECT_ENDS, x - c);
    set(index, ACTOR_REFLECT_ENDS + 4, y + sn);
    set(index, ACTOR_REFLECT_ENDS + 8, x + c);
    set(index, ACTOR_REFLECT_ENDS + 12, y - sn);
    set(index, ACTOR_REFLECTION, 1);
    actor_update_reflection(index);
}

/* The image's direction for the actor's, by the mirror's side: 0 and 4
 * (above, below), 2 and 6 (left, right), 1 3 5 7 (the diagonals). */
static int mirror_direction(int type, int d)
{
    static const signed char turn[9][8] = {
        /* d:  0   1   2   3   4   5   6   7 */
        {      4,  3, -1,  1,  0,  7, -1,  5 },     /* 0 */
        {      6,  5,  4,  3,  2,  1,  0,  7 },     /* 1 */
        {     -1,  7,  6,  5, -1,  3,  2,  1 },     /* 2 */
        {      2,  1,  0,  7,  6,  5,  4,  3 },     /* 3 */
        {      4,  3, -1,  1,  0,  7, -1,  5 },     /* 4 */
        {      6,  5,  4,  3,  2,  1,  0,  7 },     /* 5 */
        {     -1,  7,  6,  5, -1,  3,  2,  1 },     /* 6 */
        {      2,  1,  0,  7,  6,  5,  4,  3 },     /* 7 */
        {      0,  1,  2,  3,  4,  5,  6,  7 }      /* 8: kept */
    };

    return type >= 0 && type <= 8 ? turn[type][d & 7] : d;
}

void actor_update_reflection(int index)
{
    int x, y, area, type, dx, dy, lx, ly, d, image, k, frame;
    u8 *a = actor(index);
    resource_id g = 0;

    if (!get(index, ACTOR_REFLECTION)) {
        return;
    }
    x = get(index, ACTOR_X1) + get(index, ACTOR_X2);
    y = get(index, ACTOR_Y1) + get(index, ACTOR_Y2);
    area = get(index, ACTOR_REFLECT_AREA);
    if (area != -1) {
        const u8 *poly = scene_polygon(&g_world.file,
                                       rd_s32(scene_action(&g_world.file, area) + ACTION_POLYGON));

        if (!polygon_contains(poly, x, y)) {
            return;
        }
    }
    type = get(index, ACTOR_REFLECT_TYPE);
    dx = get(index, ACTOR_REFLECT_DX);
    dy = get(index, ACTOR_REFLECT_DY);
    lx = get(index, ACTOR_REFLECT_X);
    ly = get(index, ACTOR_REFLECT_Y);
    image = get(index, ACTOR_REFLECTED_BY);
    d = get(index, ACTOR_DIRECTION);
    switch (type) {
    case 0: x += dx; y = y + dy - 2 * abs(y - ly); break;
    case 4: x += dx; y = y + dy + 2 * abs(y - ly); break;
    case 2: x = x + dx - 2 * abs(x - lx); y += dy; break;
    case 6: x = x + dx + 2 * abs(x - lx); y += dy; break;
    case 1: {
        int ox = x;

        x = lx + dx - abs(y - ly);
        y = ly + dy - abs(ox - lx);
        break;
    }
    case 3:
    case 5: {
        int ox = x;

        x = type == 3 ? lx + dx - abs(y - ly) : dx + lx + abs(y - ly);
        y = dy + ly + abs(ox - lx);
        break;
    }
    case 7: {
        /* In floating point, truncated as the x87 code (0x401560). */
        double a1 = (double)x * -0.56666666;
        double a2 = (double)(419 - (int)((double)y + a1)) * 0.87613291;
        int ox = x, oy = y;

        x = ox - (int)(((double)lx - a2) * -2.0);
        y = oy + 2 * (ly - (int)((double)(int)((double)oy + a1) - a2 * -0.56666666));
        break;
    }
    case 8: x += dx; y += dy; break;
    default: break;
    }
    if (type != 8) {
        int m = mirror_direction(type, d);

        if (m >= 0) {
            d = m;
        }
    }
    /* The image's graphic: the same animation, its own set. */
    for (k = 0; k < 55; k++) {
        if (rd_u32(a + ACTOR_GRAPHICS + 4 * (u32)k) == rd_u32(a + ACTOR_RESOURCE)) {
            break;
        }
    }
    if (k < 55) {
        g = rd_u32(actor(image) + ACTOR_GRAPHICS + 4 * (u32)(k - k % 5 + (d > 4 ? 8 - d : d)));
        set(image, ACTOR_FRAME_COUNT, graphic_frame_count(g));
    }
    frame = get(image, ACTOR_FRAME_COUNT) > 0 ? get(index, ACTOR_FRAME) % get(image, ACTOR_FRAME_COUNT) : 0;
    actor_set_position(image, x, y, d, frame);
    set(image, ACTOR_FRAME, frame);
    /* Original bug: with the animation not among the actor's graphics,
     * the image takes an unset value as its graphic. Fixed: it keeps the
     * one it has. */
    if (k < 55) {
        wr_u32(actor(image) + ACTOR_RESOURCE, g);
    }
}
