/*
 * route.c - walking the player to a point by a route (see route.h).
 * Not in the original.
 *
 * The game's walk (walk_find_path) goes to a point in a line, in two legs
 * (a diagonal and a straight one), or by a short search along the areas;
 * around a corner it finds no way. Here a search over a grid of the
 * walkable areas (world_find_action_area, the test Actor_canMove makes)
 * finds the way, and the route is cut into legs the game's walk does:
 * each one a line or two legs that Actor_canMove passes. The player
 * walks them one by one with actor_walk_to, the walk a script asks for,
 * and the route is planned again from where he stands before each one.
 *
 * Stairs and the like are areas whose script moves the player (to
 * another level, or another scene); the routes keep out of them, but
 * the one he stands in. A route to one ends on the floor next to it.
 * The other actors where they stand are walked around when the floor
 * leaves room, else through (they move; the player waits for them).
 *
 * The search is the walkthrough autoplay's (walkthrough.c), without its
 * chapter links.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "route.h"

#include "actor.h"
#include "game.h"
#include "polygon.h"
#include "puzzles/puzzle.h"
#include "scene.h"
#include "script.h"
#include "walk.h"
#include "world.h"

#define GRID 4
#define GRID_W (2880 / GRID)    /* the widest background (SCN.006) */
#define GRID_H (1320 / GRID)    /* the tallest (SCN.010) */
#define CELLS (GRID_W * GRID_H)
#define REACHED 6           /* pixels: a node this near the point asked for reaches it */
#define NEAR 3              /* pixels: arrived */
#define LOOKAHEAD 8         /* nodes tried past the first that a leg does not reach */
#define SAMPLE 2            /* pixels between the points a leg is tested at */
#define ACTOR_REACH 160     /* pixels: further from every actor, a node is clear of them */
#define MAX_AREAS 1024
#define ROUTE_LEGS 60       /* legs walked before the route gives up */
#define BLOCKED_TRIES 12    /* plans in a row that go nowhere before it gives up */
#define BLOCKED_WAIT 15     /* frames between them */
#define HELD_MOVE 16        /* pixels a script may move the player and the route go on */

enum { CELL_UNKNOWN, CELL_OPEN, CELL_LINK, CELL_SHUT };

static u8 s_kind[CELLS];        /* by the areas */
static short s_area[CELLS];     /* the area of a known node */
static u8 s_block[CELLS];       /* by the actors: 0 unknown, 1 clear, 2 in the way */
static int s_from[CELLS];       /* the node it came from + 1; 0 unseen, -1 the start */
static int s_queue[CELLS];
static int s_path[CELLS];       /* the nodes of the route, from the start */
static int s_path_len;
static signed char s_link[MAX_AREAS];   /* by area: -1 unknown, 0 floor, 1 a link */

static int s_actors;            /* the actors where they stand block the way */
static int s_start_area;        /* the area the player stands in: a link left as floor */

static struct {
    int count, x[64], y[64];    /* the other actors' feet a step may meet */
} s_others;

static struct {
    int active;
    int x, y;                   /* the point asked for */
    int goal_x, goal_y;         /* where the route ends */
    int walking;                /* a leg under way */
    int leg_x, leg_y;           /* its end */
    int from_x, from_y;         /* its start */
    int legs, blocked, wait;
    int held;                   /* a script holds the player */
    int held_x, held_y;         /* where he stood then */
} s_route;

static const u8 *player(void)
{
    return scene_actor(&g_world.file, g_world.player);
}

static int player_status(void)
{
    return rd_s32(player() + ACTOR_STATUS);
}

static void player_feet(int *x, int *y)
{
    *x = rd_s32(player() + ACTOR_X1) + rd_s32(player() + ACTOR_X2);
    *y = rd_s32(player() + ACTOR_Y1) + rd_s32(player() + ACTOR_Y2);
}

/* Whether a player who walks into area i is moved by its script: it
 * sets his position, walks him, or changes the scene (the stairs). */
static int link_area(int i)
{
    const u8 *cmd;
    int script, line;

    if (i < 0) {
        return 0;
    }
    if (i < MAX_AREAS && s_link[i] >= 0) {
        return s_link[i];
    }
    script = rd_s32(scene_action(&g_world.file, i) + ACTION_SCRIPT);
    if (script >= 0 && (u32)script < g_world.file.script_count) {
        cmd = g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE;
        for (line = 0; line < SCRIPT_LINES; line++, cmd += SCRIPT_COMMAND_SIZE) {
            s32 op = rd_s32(cmd + CMD_OPCODE), actor = rd_s32(cmd + CMD_PARAM(1));
            int moves = actor == -1 || actor == g_world.player;

            if (op == SCRIPT_RETURN0) {
                break;
            }
            if (op == SCRIPT_CHANGE_SCENE
                || (moves && (op == SCRIPT_SET_ACTOR_POSITION || op == SCRIPT_WALK_ACTOR
                              || op == SCRIPT_JUMP_IF_NO_PATH || op == SCRIPT_WAIT_ACTOR_WALK))) {
                if (i < MAX_AREAS) {
                    s_link[i] = 1;
                }
                return 1;
            }
        }
    }
    if (i < MAX_AREAS) {
        s_link[i] = 0;
    }
    return 0;
}

static int node_x(int n)
{
    return (n % GRID_W) * GRID;
}

static int node_y(int n)
{
    return (n / GRID_W) * GRID;
}

static int node_of(int x, int y)
{
    x = SAN_CLAMP((x + GRID / 2) / GRID, 0, GRID_W - 1);
    y = SAN_CLAMP((y + GRID / 2) / GRID, 0, GRID_H - 1);
    return y * GRID_W + x;
}

static int kind(int n)
{
    if (s_kind[n] == CELL_UNKNOWN) {
        int x = node_x(n), y = node_y(n), area = world_find_action_area(1, x, y);

        s_area[n] = (short)area;
        if (!world_in_scene_rect(x, y) || area == -1) {
            s_kind[n] = CELL_SHUT;
        } else {
            s_kind[n] = link_area(area) ? CELL_LINK : CELL_OPEN;
        }
    }
    return s_kind[n];
}

/* Whether an actor standing there stops the player's walk: a step from
 * (x, y), whichever way, meets another actor (Actor_canMoveCheckActors). */
static int blocked(int n)
{
    if (s_block[n] == 0) {
        int x = node_x(n), y = node_y(n), i, d, near = 0;

        for (i = 0; i < s_others.count && !near; i++) {
            near = abs(s_others.x[i] - x) < ACTOR_REACH && abs(s_others.y[i] - y) < ACTOR_REACH;
        }
        s_block[n] = 1;
        for (d = 0; d < 8 && near; d++) {
            if (!actor_clear_of_others(g_world.player, x, y, d)) {
                s_block[n] = 2;
                break;
            }
        }
    }
    return s_block[n] == 2;
}

/* Whether the route may go through node n. */
static int node_open(int n)
{
    int k = kind(n);

    if (k == CELL_SHUT || (k == CELL_LINK && s_area[n] != s_start_area)) {
        return 0;
    }
    return !s_actors || !blocked(n);
}

/* Whether the pixels between the nodes c and n, in two areas, are floor
 * too: two areas that only touch at a corner leave a one pixel gap,
 * which no walk crosses. */
static int areas_meet(int c, int n)
{
    int x0 = node_x(c), y0 = node_y(c), dx = node_x(n) - x0, dy = node_y(n) - y0, k;

    if (s_area[c] == s_area[n]) {
        return 1;
    }
    for (k = 1; k < GRID; k++) {
        if (world_find_action_area(1, x0 + dx * k / GRID, y0 + dy * k / GRID) == -1) {
            return 0;
        }
    }
    return 1;
}

/* The search from (sx, sy): every node it reaches, s_from set. */
static void search(int sx, int sy)
{
    int head = 0, tail = 0, start = node_of(sx, sy), d;

    memset(s_from, 0, sizeof(s_from));
    kind(start);
    s_from[start] = -1;
    s_queue[tail++] = start;
    while (head < tail) {
        int c = s_queue[head++];

        for (d = 0; d < 8; d++) {
            int nx = c % GRID_W + walk_delta[d][0], ny = c / GRID_W + walk_delta[d][1], n;

            if (nx < 0 || ny < 0 || nx >= GRID_W || ny >= GRID_H) {
                continue;
            }
            n = ny * GRID_W + nx;
            if (s_from[n] != 0 || !node_open(n)) {
                continue;
            }
            /* No corners cut on a diagonal. */
            if (walk_delta[d][0] != 0 && walk_delta[d][1] != 0
                && (!node_open(c / GRID_W * GRID_W + nx) || !node_open(ny * GRID_W + c % GRID_W))) {
                continue;
            }
            if (c != start && !areas_meet(c, n)) {
                continue;
            }
            s_from[n] = c + 1;
            s_queue[tail++] = n;
        }
    }
}

/* Whether (x, y) is floor the route may end on. */
static int floor_at(int x, int y)
{
    int area = world_find_action_area(1, x, y);

    return area != -1 && world_in_scene_rect(x, y) && (!link_area(area) || area == s_start_area);
}

/* The reached node the route to (x, y) ends at, its square distance in
 * *d; with *exact when it is (x, y) itself. -1 when none is reached. */
static int route_end(int x, int y, int *d, int *exact)
{
    int best = -1, best_d = 0x7FFFFFFF, n;

    *exact = 0;
    if (floor_at(x, y)) {
        int gx = x / GRID, gy = y / GRID, r = REACHED / GRID + 1, i, j;

        for (j = SAN_MAX(gy - r, 0); j <= gy + r && j < GRID_H; j++) {
            for (i = SAN_MAX(gx - r, 0); i <= gx + r && i < GRID_W; i++) {
                int k = j * GRID_W + i, e = (i * GRID - x) * (i * GRID - x) + (j * GRID - y) * (j * GRID - y);

                if (s_from[k] != 0 && e <= REACHED * REACHED && e < best_d) {
                    best_d = e;
                    best = k;
                }
            }
        }
        if (best >= 0) {
            *exact = 1;
            *d = 0;
            return best;
        }
    }
    for (n = 0; n < CELLS; n++) {
        if (s_from[n] != 0) {
            int dx = node_x(n) - x, dy = node_y(n) - y;

            if (dx * dx + dy * dy < best_d) {
                best_d = dx * dx + dy * dy;
                best = n;
            }
        }
    }
    *d = best_d;
    return best;
}

/* A straight line the walk takes, tested at every SAMPLE pixels on the
 * grid: the route's nodes there may be walked. */
static int line_open(int x0, int y0, int x1, int y1)
{
    int len = SAN_MAX(abs(x1 - x0), abs(y1 - y0)), k;

    for (k = 0; k <= len; k += SAMPLE) {
        if (!node_open(node_of(x0 + (x1 - x0) * k / SAN_MAX(len, 1), y0 + (y1 - y0) * k / SAN_MAX(len, 1)))) {
            return 0;
        }
    }
    return node_open(node_of(x1, y1));
}

/* The corners of the walk's two legs from (sx, sy) to (x, y), as
 * walk_find_path takes them: (x1, y1) going diagonal first, (x2, y2)
 * straight first; the directions and lengths of the legs. */
struct legs {
    int x1, y1, x2, y2, diagonal, straight, length1, length2;
};

static void two_legs(int sx, int sy, int x, int y, struct legs *l)
{
    static const int diagonals[4] = { 1, 7, 5, 3 };
    int dx = x - sx, dy = y - sy, adx = abs(dx), ady = abs(dy);
    int quadrant = dx <= 0 ? (dy >= 0 ? 3 : 0) : (dy >= 0 ? 2 : 1);
    int ux = dx > 0 ? 1 : -1, uy = dy >= 0 ? 1 : -1;

    l->diagonal = diagonals[quadrant];
    if (adx < ady) {
        l->x1 = sx + adx * ux;
        l->y1 = sy + adx * uy;
        l->x2 = sx;
        l->y2 = sy + uy * (ady - adx);
        l->length1 = adx;
        l->length2 = abs(l->y1 - y);
        l->straight = quadrant <= 1 ? 0 : 4;
    } else {
        l->x1 = sx + ady * ux;
        l->y1 = sy + ady * uy;
        l->x2 = sx + ux * (adx - ady);
        l->y2 = sy;
        l->length1 = ady;
        l->length2 = abs(l->x1 - x);
        l->straight = quadrant == 0 || quadrant == 3 ? 2 : 6;
    }
}

/* Whether the walk from (sx, sy) to (x, y) keeps to the route's nodes,
 * by either of its two legs. */
static int leg_open(int sx, int sy, int x, int y)
{
    struct legs l;

    two_legs(sx, sy, x, y, &l);
    return (line_open(sx, sy, l.x1, l.y1) && line_open(l.x1, l.y1, x, y))
           || (line_open(sx, sy, l.x2, l.y2) && line_open(l.x2, l.y2, x, y));
}

/* Whether walk_find_path from (sx, sy) finds (x, y) in a line or two
 * legs: its tests, from any point. */
static int leg_walks(int sx, int sy, int x, int y)
{
    int p = g_world.player, dx = x - sx, dy = y - sy;
    struct legs l;

    if (dx == 0 && dy == 0) {
        return 1;
    }
    if (dx == 0) {
        return actor_can_move(p, sx, sy, dy > 0 ? 4 : 0, abs(dy), 0);
    }
    if (dy == 0) {
        return actor_can_move(p, sx, sy, dx < 0 ? 2 : 6, abs(dx), 1);
    }
    two_legs(sx, sy, x, y, &l);
    if (abs(dx) == abs(dy)) {
        return actor_can_move(p, sx, sy, l.diagonal, abs(dy), 1);
    }
    if (!world_in_scene_rect(l.x1, l.y1) || !world_in_scene_rect(l.x2, l.y2)) {
        return 0;
    }
    return (actor_can_move(p, sx, sy, l.diagonal, l.length1, 1)
            && actor_can_move(p, l.x1, l.y1, l.straight, l.length2, 1))
           || (actor_can_move(p, sx, sy, l.straight, l.length2, 1)
               && actor_can_move(p, l.x2, l.y2, l.diagonal, l.length1, 1));
}

/* The route's point i: a node, but the last, the end asked for. */
static void path_point(int i, int goal_x, int goal_y, int *x, int *y)
{
    if (i == s_path_len - 1) {
        *x = goal_x;
        *y = goal_y;
    } else {
        *x = node_x(s_path[i]);
        *y = node_y(s_path[i]);
    }
}

static void others_list(void)
{
    int i, n = scene_actor_count(&g_world.file);

    s_others.count = 0;
    for (i = 0; i < n && s_others.count < (int)SAN_ARRAY_SIZE(s_others.x); i++) {
        const u8 *a = scene_actor(&g_world.file, i);

        if (i != g_world.player && actor_on_screen(i, 0) == 1 && rd_s32(a + ACTOR_KIND) == 0) {
            s_others.x[s_others.count] = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2);
            s_others.y[s_others.count] = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
            s_others.count++;
        }
    }
}

int route_plan(int x, int y, struct route_plan *plan)
{
    int sx, sy, end, d0, d1, exact0, exact1, i, n, ax, ay, goal_x, goal_y;

    plan->count = plan->exact = 0;
    if (g_world.file.world == NULL) {
        return -1;
    }
    player_feet(&sx, &sy);
    memset(s_kind, CELL_UNKNOWN, sizeof(s_kind));
    memset(s_block, 0, sizeof(s_block));
    memset(s_link, -1, sizeof(s_link));
    others_list();
    s_start_area = world_find_action_area(1, sx, sy);

    /* Around the others where they stand, when that goes as near as
     * through them; else through them (they move on). */
    s_actors = 0;
    search(sx, sy);
    end = route_end(x, y, &d0, &exact0);
    if (end < 0) {
        return -1;
    }
    s_actors = 1;
    search(sx, sy);
    end = route_end(x, y, &d1, &exact1);
    if (end < 0 || exact1 < exact0 || d1 > d0 + 4 * GRID * GRID) {
        s_actors = 0;
        search(sx, sy);
        end = route_end(x, y, &d0, &exact1);
    }
    plan->exact = exact1;
    goal_x = exact1 ? x : node_x(end);
    goal_y = exact1 ? y : node_y(end);
    if (abs(goal_x - sx) <= NEAR && abs(goal_y - sy) <= NEAR) {
        return 0;
    }

    /* The nodes from the start to the end. */
    s_path_len = 0;
    for (i = end; i >= 0; i = s_from[i] - 1) {
        s_path[s_path_len++] = i;
        if (s_from[i] == -1) {
            break;
        }
    }
    for (i = 0; i < s_path_len / 2; i++) {
        int t = s_path[i];

        s_path[i] = s_path[s_path_len - 1 - i];
        s_path[s_path_len - 1 - i] = t;
    }
    if (s_path_len < 2) {
        /* The end is the start's node: one leg there. */
        s_path[s_path_len++] = end;
    }

    /* Cut into legs: from each one's start, the furthest point of the
     * route a leg keeps to the route's nodes to, then back to one the
     * game's walk goes to from there. */
    ax = sx;
    ay = sy;
    i = 0;
    while (i < s_path_len - 1 && plan->count < ROUTE_MAX_LEGS) {
        int best = i + 1, k, px, py;

        for (k = i + 1; k < s_path_len && k - best <= LOOKAHEAD; k++) {
            path_point(k, goal_x, goal_y, &px, &py);
            if (leg_open(ax, ay, px, py)) {
                best = k;
            }
        }
        for (n = best; n > i + 1; n--) {
            path_point(n, goal_x, goal_y, &px, &py);
            if (leg_walks(ax, ay, px, py)) {
                break;
            }
        }
        path_point(n, goal_x, goal_y, &ax, &ay);
        plan->x[plan->count] = ax;
        plan->y[plan->count] = ay;
        plan->count++;
        i = n;
    }
    return plan->count;
}

/* Whether the path the game's walk just set keeps out of the links but
 * the one he stands in. */
static int path_clear(void)
{
    int count = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), i, k, x0, y0;

    player_feet(&x0, &y0);
    for (i = 0; i < count; i++) {
        int x1, y1, dir, len;

        walk_path_point(g_world.player, i, &x1, &y1, &dir);
        len = SAN_MAX(SAN_MAX(abs(x1 - x0), abs(y1 - y0)), 1);
        for (k = 0; k <= len; k += SAMPLE) {
            int area = world_find_action_area(1, x0 + (x1 - x0) * k / len, y0 + (y1 - y0) * k / len);

            if (area != -1 && area != s_start_area && link_area(area)) {
                return 0;
            }
        }
        x0 = x1;
        y0 = y1;
    }
    return 1;
}

/* Starts the game's walk to (x, y) when it goes there in a line or two
 * legs, out of the links. */
static int try_walk(int x, int y)
{
    int ok;

    if (!walk_find_path(g_world.player, x, y)) {
        return 0;
    }
    /* Only a line or two legs, which Actor_canMove tested all along: the
     * walk's search may end a pixel off the areas, where no walk starts. */
    ok = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT) <= 2 && path_clear();
    walk_path_set(g_world.player, 0, 0);
    return ok && actor_walk_to(g_world.player, x, y, 0);
}

static void print_plan(const char *what, const struct route_plan *plan)
{
    int i;

    printf("frame %u: route %s (%d, %d)%s: %d legs", (unsigned)g_world.frames, what, s_route.x,
           s_route.y, plan->exact ? "" : ", the nearest floor", plan->count);
    for (i = 0; i < plan->count; i++) {
        printf(" (%d, %d)", plan->x[i], plan->y[i]);
    }
    printf("\n");
}

/* Starts the next leg: 1 started, 0 none goes now, -1 there. */
static int next_leg(void)
{
    struct route_plan plan;
    int n = route_plan(s_route.x, s_route.y, &plan), sx, sy, k;

    if (n <= 0) {
        return n == 0 ? -1 : 0;
    }
    s_route.goal_x = plan.x[n - 1];
    s_route.goal_y = plan.y[n - 1];
    player_feet(&sx, &sy);
    if (try_walk(plan.x[0], plan.y[0])) {
        s_route.leg_x = plan.x[0];
        s_route.leg_y = plan.y[0];
    } else {
        /* The route's nodes before the leg's end, back towards the start:
         * around a narrow corner only a short leg goes. */
        int px, py;

        for (k = s_path_len - 2; k > 0; k--) {
            path_point(k, s_route.goal_x, s_route.goal_y, &px, &py);
            if (leg_open(sx, sy, px, py) && try_walk(px, py)) {
                break;
            }
        }
        if (k <= 0) {
            return 0;
        }
        s_route.leg_x = px;
        s_route.leg_y = py;
    }
    s_route.from_x = sx;
    s_route.from_y = sy;
    s_route.walking = 1;
    return 1;
}

int route_start(int x, int y)
{
    struct route_plan plan;
    int n;

    memset(&s_route, 0, sizeof(s_route));
    s_route.x = x;
    s_route.y = y;
    n = route_plan(x, y, &plan);
    if (n <= 0) {
        printf("frame %u: route to (%d, %d): %s\n", (unsigned)g_world.frames, x, y,
               n == 0 ? "there" : "no way");
        return 0;
    }
    print_plan("to", &plan);
    s_route.active = 1;
    s_route.goal_x = plan.x[n - 1];
    s_route.goal_y = plan.y[n - 1];
    return 1;
}

void route_cancel(int stop)
{
    if (s_route.active && stop && s_route.walking && player_status() == ACTOR_STATUS_WALKING_PATH) {
        actor_stop(g_world.player);
    }
    s_route.active = 0;
}

int route_active(void)
{
    return s_route.active;
}

static void route_end_with(const char *why)
{
    int x, y;

    player_feet(&x, &y);
    printf("frame %u: route to (%d, %d) %s at (%d, %d) after %d legs\n", (unsigned)g_world.frames,
           s_route.x, s_route.y, why, x, y, s_route.legs);
    s_route.active = 0;
}

void route_update(void)
{
    int status, x, y, r;

    if (!s_route.active) {
        return;
    }
    if (g_world.file.world == NULL || g_world.encounter || puzzle_current() >= 0
        || g_world.next_scene != 0) {
        route_end_with("given up: the game took the player");
        return;
    }
    if (!game_takes_clicks() || g_world.busy || g_world.matte != 0) {
        /* A script holds the player (the cursor gate): the route waits.
         * Most such scripts are a remark as he walks in an area the first
         * time; the leg he walked is left to the script. */
        if (!s_route.held) {
            s_route.held = 1;
            s_route.walking = 0;
            player_feet(&s_route.held_x, &s_route.held_y);
        }
        return;
    }
    if (s_route.held) {
        s_route.held = 0;
        player_feet(&x, &y);
        if (abs(x - s_route.held_x) > HELD_MOVE || abs(y - s_route.held_y) > HELD_MOVE) {
            route_end_with("given up: a script moved the player");
            return;
        }
        s_route.wait = 0;
    }
    status = player_status();
    if (s_route.walking) {
        if (status == ACTOR_STATUS_WALKING_PATH) {
            int count = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), px, py, dir;

            walk_path_point(g_world.player, count - 1, &px, &py, &dir);
            if (px != s_route.leg_x || py != s_route.leg_y) {
                route_end_with("given up: another walk");
            }
            return;
        }
        s_route.walking = 0;
        player_feet(&x, &y);
        if (x == s_route.from_x && y == s_route.from_y) {
            s_route.blocked++;      /* the leg went nowhere: someone in the way */
            s_route.wait = BLOCKED_WAIT;
        } else {
            s_route.blocked = 0;
        }
    }
    if (status != ACTOR_STATUS_ENABLED && status != ACTOR_STATUS_IDLE) {
        route_end_with("given up: the player does something else");
        return;
    }
    player_feet(&x, &y);
    if (abs(x - s_route.goal_x) <= NEAR && abs(y - s_route.goal_y) <= NEAR) {
        route_end_with("ends");
        return;
    }
    if (s_route.wait > 0) {
        s_route.wait--;
        return;
    }
    if (s_route.blocked >= BLOCKED_TRIES || s_route.legs >= ROUTE_LEGS) {
        route_end_with("given up: no way on");
        return;
    }
    r = next_leg();
    if (r < 0) {
        route_end_with("ends");
    } else if (r == 0) {
        s_route.blocked++;
        s_route.wait = BLOCKED_WAIT;
    } else {
        s_route.legs++;
    }
}
