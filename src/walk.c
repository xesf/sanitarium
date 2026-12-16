/*
 * walk.c - the path an actor walks to a point (see walk.h).
 *
 * A straight line, or two legs (a diagonal and a straight one) when that
 * stays in the walkable areas. Otherwise the search below: from the
 * start, it walks in a preferred direction while the feet stay in the
 * areas the actor's area links to, and turns towards the goal once it is
 * level with it. Each turn is a point of the path, with the direction
 * to it.
 */

#include <stdlib.h>
#include <string.h>

#include "walk.h"
#include "actor.h"
#include "game.h"
#include "polygon.h"
#include "world.h"

/* sntrm.exe 0x4460F0 deltaPointsArray: one pixel in each direction. */
const int walk_delta[8][2] = {
    { 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 }, { 1, 0 }, { 1, -1 }
};

/* g_frameNum: the walking frame the search has reached. */
static int s_frame;

static u8 *path(int actor)
{
    return scene_path(&g_world.file, actor);
}

void walk_path_set(int actor, int count, int current)
{
    wr_s32(path(actor) + PATH_COUNT, count);
    wr_s32(path(actor) + PATH_CURRENT, current);
}

void walk_path_point(int actor, int index, int *x, int *y, int *direction)
{
    const u8 *p = path(actor);

    if (index < 0 || index >= PATH_MAX_POINTS) {
        *x = *y = 0;
        *direction = 0;
        return;
    }
    *x = rd_s32(p + PATH_POINTS + 8 * index);
    *y = rd_s32(p + PATH_POINTS + 8 * index + 4);
    *direction = rd_s32(p + PATH_DIRECTIONS + 4 * index);
}

static void set_point(int actor, int index, int x, int y)
{
    u8 *p = path(actor);

    if (index >= 0 && index < PATH_MAX_POINTS) {
        wr_s32(p + PATH_POINTS + 8 * index, x);
        wr_s32(p + PATH_POINTS + 8 * index + 4, y);
    }
}

static void set_direction(int actor, int index, int direction)
{
    if (index >= 0 && index < PATH_MAX_POINTS) {
        wr_s32(path(actor) + PATH_DIRECTIONS + 4 * index, direction);
    }
}

/* Appends a point. The original has no bound: 60 turns of at most two
 * points each fill the 120 exactly. */
static void append(int actor, int x, int y, int direction)
{
    int count = rd_s32(path(actor) + PATH_COUNT);

    if (count >= PATH_MAX_POINTS) {
        san_log("actor %d: path longer than %d points\n", actor, PATH_MAX_POINTS);
        return;
    }
    set_point(actor, count, x, y);
    set_direction(actor, count, direction);
    wr_s32(path(actor) + PATH_COUNT, count + 1);
}

/* sntrm.exe 0x406810 Actor_isInActionArea: `index` if (x, y) is in that
 * walkable area and its flags allow it, else -1. Original bug: it tests
 * the address of the flag array instead of each flag, so an empty slot
 * checks that flag 0 is clear. Kept: flag 0 is never set. */
int walk_in_area(int x, int y, int index)
{
    const u8 *a;
    const u8 *poly;
    int k;

    if (!world_in_scene_rect(x, y) || index < 0 || index >= scene_action_count(&g_world.file)) {
        return -1;
    }
    a = scene_action(&g_world.file, index);
    if (!(rd_u32(a + ACTION_FLAGS) & 1)) {
        return -1;
    }
    for (k = 0; k < 10; k++) {
        s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

        if (!(flag > 0 ? game_flag_get(flag) : !game_flag_get(-flag))) {
            return -1;
        }
    }
    poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
    return poly != NULL && polygon_contains(poly, x, y) ? index : -1;
}

/* sntrm.exe 0x4057E0 Actor_checkAllActions */
static int in_any_area(int x, int y, const int *areas, int count)
{
    int i;

    for (i = 0; i < count; i++) {
        if (walk_in_area(x, y, areas[i]) != -1) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x405FD0 Actor_checkPath: whether a straight walk of
 * `length` pixels in `direction` from (x, y) stays in the areas. */
static int clear_line(const int *areas, int count, int x, int y, int direction, int length)
{
    int n = 1;

    x += walk_delta[direction][0];
    y += walk_delta[direction][1];
    if (length <= 1) {
        return 1;
    }
    while (in_any_area(x, y, areas, count) && world_in_scene_rect(x, y)) {
        x += walk_delta[direction][0];
        y += walk_delta[direction][1];
        if (++n >= length) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x4058D0 Actor_processAction: walks from (x, y) in
 * `direction`, up to 10 walking frames, while the feet stay in the
 * areas. If the goal comes level on the way and a straight line reaches
 * it, the path ends there (*done = 1). Otherwise the last step inside
 * becomes a point of the path. Returns 0 when it cannot move. */
static int try_direction(int x, int y, const int *areas, int count, int *out_x, int *out_y,
                         int direction, int goal_x, int goal_y, int *done, int actor)
{
    int dx, dy, frame = s_frame, steps = 0, x1 = x, y1 = y, last, back;
    int frames = rd_s32(scene_actor(&g_world.file, actor) + ACTOR_FRAME_COUNT);

    if (direction < 0 || direction > 7) {
        return 0;
    }
    dx = walk_delta[direction][0];
    dy = walk_delta[direction][1];
    do {
        int turn = -1, length = 0;

        if (!in_any_area(x1, y1, areas, count)) {
            break;
        }
        y1 += dy * actor_step(actor, direction, frame);
        x1 += dx * actor_step(actor, direction, frame);
        steps++;
        if (abs(x1 - goal_x) >= actor_step(actor, 2, frame)) {
            if (abs(y1 - goal_y) < actor_step(actor, 0, frame)) {
                turn = x1 >= goal_x ? 2 : 6;
                length = abs(x1 - goal_x);
            }
        } else {
            turn = y1 >= goal_y ? 0 : 4;
            length = abs(y1 - goal_y);
        }
        if (turn != -1 && clear_line(areas, count, x1, y1, turn, length) == 1) {
            *done = 1;
            *out_x = x1;
            *out_y = y1;
            append(actor, x1, y1, direction);
            append(actor, goal_x, goal_y, turn);
            return 1;
        }
        if (++frame >= frames) {
            frame = 0;
        }
    } while (steps < 10);

    /* Only the first step was taken: it cannot go this way. */
    if (x == x1 - dx * actor_step(actor, direction, s_frame)
        && y == y1 - dy * actor_step(actor, direction, s_frame)) {
        return 0;
    }
    if (!world_in_scene_rect(x1, y1)) {
        return 0;
    }
    s_frame = frame;
    last = frame <= 0 ? frames - 1 : frame - 1;
    back = actor_step(actor, direction, last);
    y1 -= dy * back;
    x1 -= dx * back;
    *out_x = x1;
    *out_y = y1;
    append(actor, x1, y1, direction);
    return 1;
}

enum { SEARCH_RIGHT, SEARCH_LEFT, SEARCH_UP, SEARCH_DOWN };

/* The directions each search tries, in order, from (x, y). */
static int candidates(int kind, int x, int y, int goal_x, int goal_y, int *dirs)
{
    static const int right[5] = { 6, 7, 5, 0, 4 };       /* E NE SE N S */
    static const int down[5] = { 4, 5, 3, 6, 2 };        /* S SE SW E W */
    static const int left[3] = { 2, 1, 3 };              /* W NW SW */
    static const int left_down[5] = { 4, 0, 5, 6, 7 };   /* S N SE E NE */
    static const int left_up[5] = { 0, 4, 7, 6, 5 };     /* N S NE E SE */
    static const int up_left[4] = { 1, 2, 7, 6 };       /* NW W NE E */
    static const int up_right[4] = { 7, 6, 1, 2 };       /* NE E NW W */

    switch (kind) {
    case SEARCH_RIGHT:
        memcpy(dirs, right, sizeof right);
        return 5;
    case SEARCH_DOWN:
        memcpy(dirs, down, sizeof down);
        return 5;
    case SEARCH_LEFT:
        memcpy(dirs, left, sizeof left);
        memcpy(dirs + 3, goal_y >= y ? left_down : left_up, sizeof left_down);
        return 8;
    default:
        dirs[0] = 0;                                     /* N */
        memcpy(dirs + 1, x >= goal_x ? up_left : up_right, sizeof up_left);
        return 5;
    }
}

/* sntrm.exe 0x406080 Actor_processActionLeft (going right), 0x4061D0
 * Actor_processActionAll (going left), 0x4064A0 Actor_processActionTop
 * and 0x4066C0 Actor_processActionDown: up to 60 turns, each in the
 * first direction that moves. When none moves, Left gives up; the others
 * go on turning in place until the 60 are used, which ends the same
 * way. */
static int search(int kind, int x, int y, int goal_x, int goal_y, const int *areas, int count,
                  int actor)
{
    int turn, done = 0;

    walk_path_set(actor, 0, 0);
    for (turn = 0; turn < 60; turn++) {
        int dirs[8], n = candidates(kind, x, y, goal_x, goal_y, dirs), i, nx = x, ny = y;
        int moved = 0;

        for (i = 0; !moved && i < n; i++) {
            moved = try_direction(x, y, areas, count, &nx, &ny, dirs[i], goal_x, goal_y, &done,
                                  actor);
        }
        if (!moved) {
            return 0;
        }
        x = nx;
        y = ny;
        if (done == 1) {
            return 1;
        }
    }
    return 0;
}

/* The areas the search may cross: the ones the actor's area links to
 * (ACTION_LINKS), or its own area when it links to none. */
static int linked_areas(int actor, int *areas)
{
    int here = rd_s32(scene_actor(&g_world.file, actor) + ACTOR_AREA);
    int links[5], count = 0, i, k, n = scene_action_count(&g_world.file);

    for (k = 0; k < 5; k++) {
        s32 id = here >= 0 && here < n
                     ? rd_s32(scene_action(&g_world.file, here) + ACTION_LINKS + 4 * k) : 0;

        links[k] = id != 0 ? id : -1;
    }
    if (links[0] == -1) {
        areas[count++] = here;
    }
    for (i = 0; i < n; i++) {
        const u8 *a = scene_action(&g_world.file, i);

        for (k = 0; k < 5; k++) {
            s32 id = rd_s32(a + ACTION_LINKS + 4 * k);
            int j;

            for (j = 0; j < 5; j++) {
                if (id == links[j] && count < WALK_MAX_AREAS) {
                    areas[count++] = i;
                }
            }
        }
    }
    return count;
}

static int one_leg(int actor, int x, int y, int direction)
{
    set_point(actor, 0, x, y);
    walk_path_set(actor, 1, 0);
    actor_update_from_direction(actor, direction);
    return 1;
}

/* sntrm.exe 0x407DD0 sub_407DD0 */
int walk_find_path(int actor, int x, int y)
{
    const u8 *a = scene_actor(&g_world.file, actor);
    int sx = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2);
    int sy = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
    int dx = x - sx, dy = y - sy, quadrant, adx, ady;
    int x1, y1, x2, y2, length1, length2, diagonal = 0, straight = 0;
    int areas[WALK_MAX_AREAS], count;

    /* 0 up left, 1 up right, 2 down right, 3 down left. */
    if (dx <= 0) {
        quadrant = dy >= 0 ? 3 : 0;
    } else {
        quadrant = dy >= 0 ? 2 : 1;
    }
    if (sx == x && sy == y) {
        if (actor_can_move(actor, sx, sy, quadrant >= 2 ? 4 : 0, abs(dy), 0)) {
            set_point(actor, 0, x, y);
            walk_path_set(actor, 1, 0);
            return 1;
        }
    }
    if (sx == x) {
        int dir = quadrant >= 2 ? 4 : 0;

        return actor_can_move(actor, sx, sy, dir, abs(dy), 0) ? one_leg(actor, x, y, dir) : 0;
    }
    if (sy == y) {
        int dir = quadrant == 0 || quadrant == 3 ? 2 : 6;

        return actor_can_move(actor, sx, sy, dir, abs(dx), 1) ? one_leg(actor, x, y, dir) : 0;
    }
    adx = abs(dx);
    ady = abs(dy);
    if (adx == ady) {
        static const int diagonals[4] = { 1, 7, 5, 3 };
        int dir = diagonals[quadrant];

        return actor_can_move(actor, sx, sy, dir, ady, 1) ? one_leg(actor, x, y, dir) : 0;
    }

    /* Two legs: (x1, y1) is the corner going diagonal first, (x2, y2)
     * the corner going straight first. */
    {
        int ux = dx > 0 ? 1 : -1, uy = dy >= 0 ? 1 : -1;
        static const int diagonals[4] = { 1, 7, 5, 3 };

        diagonal = diagonals[quadrant];
        if (adx < ady) {
            x1 = sx + adx * ux;
            y1 = sy + adx * uy;
            x2 = sx;
            y2 = sy + uy * abs(adx - ady);
            length1 = abs(sx - x1);
            length2 = abs(y1 - y);
            straight = quadrant <= 1 ? 0 : 4;
        } else {
            x1 = sx + ady * ux;
            y1 = sy + ady * uy;
            x2 = sx + ux * abs(ady - adx);
            y2 = sy;
            length1 = abs(-(ady * uy));
            length2 = abs(x1 - x);
            straight = quadrant == 0 || quadrant == 3 ? 2 : 6;
        }
    }
    if (scene_world_u32(&g_world.file, WS_CHAPTER) != 2 || strcmp((const char *)a + ACTOR_NAME, "Big Crow") != 0) {
        if (!world_in_scene_rect(x1, y1) || !world_in_scene_rect(x2, y2)) {
            return 0;
        }
    }
    if (actor_can_move(actor, sx, sy, diagonal, length1, 1)
        && actor_can_move(actor, x1, y1, straight, length2, 1)) {
        set_point(actor, 0, x1, y1);
        walk_path_set(actor, 2, 0);
        set_point(actor, 1, x, y);
        actor_update_from_direction(actor, diagonal);
        set_direction(actor, 1, straight);
        return 1;
    }
    if (actor_can_move(actor, sx, sy, straight, length2, 1)
        && actor_can_move(actor, x2, y2, diagonal, length1, 1)) {
        set_point(actor, 0, x2, y2);
        walk_path_set(actor, 2, 0);
        set_point(actor, 1, x, y);
        actor_update_from_direction(actor, straight);
        set_direction(actor, 1, diagonal);
        return 1;
    }

    count = linked_areas(actor, areas);
    s_frame = 0;
    if (abs(sx - x) > abs(sy - y)) {
        if (!search(sx <= x ? SEARCH_RIGHT : SEARCH_LEFT, sx, sy, x, y, areas, count, actor)) {
            return 0;
        }
    } else if (!search(sy > y ? SEARCH_UP : SEARCH_DOWN, sx, sy, x, y, areas, count, actor)) {
        return 0;
    }
    actor_update_from_direction(actor, rd_s32(path(actor) + PATH_DIRECTIONS));
    return 1;
}
