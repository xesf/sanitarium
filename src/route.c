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
 * Areas whose script moves the player (to another level, or another
 * scene) are kept out of, but the one he stands in. Those whose script
 * places him elsewhere in the scene (opcode 0x0B) and changes no scene
 * are the stairs (route_link): each one's foot is its script's first
 * walk, its exit the last position the script gives him. A point the
 * floor he stands on does not reach is planned for over the floors the
 * stairs join (Dijkstra, a climb costing CLIMB grid steps more than its
 * walk). Past the stairs, an area's "flag clear" conditions count as
 * held, as the floors one leaves clear them (the cells of SCN.005).
 * The route walks to the doorstep of the first stairs, stops, and steps
 * in as a player walks (status 1): a stairs script that starts while a
 * path is walked gives up (opcode 0x13 does not wait, then 0x14 fails).
 * It waits for the script to give the player back at the exit, then
 * plans on from there.
 *
 * The other actors where they stand are walked around when the floor
 * leaves room, else through (they move; the player waits for them).
 *
 * The search is the walkthrough autoplay's (walkthrough.c), with links
 * found in the scene's scripts instead of written by hand.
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
#define MAX_LINKS 32        /* stairs in a scene (SCN.007 has 10) */
#define CLIMB 48            /* grid steps a climb costs over its walk */
#define FOOT_REACH 64       /* pixels: a doorstep this near the stairs' foot leads into them */
#define LINK_NEAR 24        /* pixels: a climb that leaves him this near its exit took him there */
#define STEP_MAX 40         /* world frames the step into the stairs walks before their script takes over */
#define STEP_SETTLE 6       /* world frames before a step that stopped counts as stopped */
#define STEP_TRIES 3        /* steps into the same stairs before they are left out */
#define CLIMB_MAX 900       /* world frames a climb's script may hold the player */
#define NEARER_PERCENT 67   /* off the floors: another floor's nearest point this far, or nearer */

enum { CELL_UNKNOWN, CELL_OPEN, CELL_LINK, CELL_SHUT };
enum { PHASE_WALK, PHASE_STEP, PHASE_CLIMB };

/* By s_mode: 0 the areas as they are, 1 past the stairs. */
static u8 s_kind[2][CELLS];
static short s_area[2][CELLS];  /* the area of a known node */
static u8 s_block[CELLS];       /* by the actors: 0 unknown, 1 clear, 2 in the way */
static int s_from[CELLS];       /* the node it came from + 1; 0 unseen, -1 the start */
static int s_dist[CELLS];       /* grid steps from the start */
static int s_queue[CELLS];
static int s_path[CELLS];       /* the nodes of the route, from the start */
static int s_path_len;
static signed char s_link[MAX_AREAS];   /* by area: -1 unknown, 0 floor, 1 moves the player */

static int s_mode;              /* past the stairs: "flag clear" conditions held, no scene rect, no actors */
static int s_actors;            /* the actors where they stand block the way */
static int s_start_area;        /* the area the search starts in: a link left as floor */

/* The doorsteps a search reached, by link: the node, the direction
 * into the stairs, its square distance from their foot. */
static int s_door[MAX_LINKS], s_door_dir[MAX_LINKS], s_door_d[MAX_LINKS];
static u8 s_usable[MAX_LINKS];  /* by link: its script takes the player now (link_usable) */

static struct {
    int count, x[64], y[64];    /* the other actors' feet a step may meet */
} s_others;

/* Stairs: an area whose script places the player elsewhere in the
 * scene (link_read). */
struct route_link {
    int area;                   /* its index */
    int script;
    int foot_x, foot_y;         /* the script's first walk, or the area's middle */
    int exit_x, exit_y;         /* the last position it gives the player */
};

static struct {
    const u8 *scripts;          /* the scene they were built for */
    int scene, player;
    int count;
    struct route_link l[MAX_LINKS];
    short of[MAX_AREAS];        /* by area: its link, or -1 */
} s_links;

static struct {
    int active;
    int x, y;                   /* the point asked for */
    int goal_x, goal_y;         /* where the route ends, or the stairs' doorstep */
    int hops;                   /* stairs the last plan takes */
    int walking;                /* a leg under way */
    int leg_x, leg_y;           /* its end */
    int from_x, from_y;         /* its start */
    int legs, blocked, wait;
    int held;                   /* a script holds the player */
    int held_x, held_y;         /* where he stood then */
    u32 held_start;             /* the world frame it took him */
    int phase;                  /* PHASE_WALK, PHASE_STEP into stairs, PHASE_CLIMB them */
    int link, step_dir, step_tries;
    u32 step_start;             /* the world frame the step began */
    int climbs;
    u32 failed;                 /* by link: stairs that did not take him to their exit */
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

static const u8 *script_line(int script, int line)
{
    return g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE + (u32)line * SCRIPT_COMMAND_SIZE;
}

static int area_script(int i)
{
    int script = rd_s32(scene_action(&g_world.file, i) + ACTION_SCRIPT);

    return script >= 0 && (u32)script < g_world.file.script_count ? script : -1;
}

/* Whether a command is about the player: its actor (param 1) is he, or
 * -1 (the script's player, player_if in script.c). */
static int for_player(const u8 *cmd)
{
    s32 actor = rd_s32(cmd + CMD_PARAM(1));

    return actor == -1 || actor == g_world.player;
}

static int walk_op(s32 op)
{
    return op == SCRIPT_JUMP_IF_NO_PATH || op == SCRIPT_WALK_ACTOR || op == SCRIPT_WAIT_ACTOR_WALK;
}

/* Whether a player who walks into area i is moved by its script: it
 * sets his position, walks him, or changes the scene. */
static int link_area(int i)
{
    int script, line;

    if (i < 0) {
        return 0;
    }
    if (i < MAX_AREAS && s_link[i] >= 0) {
        return s_link[i];
    }
    script = area_script(i);
    for (line = 0; script >= 0 && line < SCRIPT_LINES; line++) {
        const u8 *cmd = script_line(script, line);
        s32 op = rd_s32(cmd + CMD_OPCODE);

        if (op == SCRIPT_RETURN0) {
            break;
        }
        if (op == SCRIPT_CHANGE_SCENE
            || (for_player(cmd) && (op == SCRIPT_SET_ACTOR_POSITION || walk_op(op)))) {
            if (i < MAX_AREAS) {
                s_link[i] = 1;
            }
            return 1;
        }
    }
    if (i < MAX_AREAS) {
        s_link[i] = 0;
    }
    return 0;
}

/* Area i as stairs, from its script: its lines in order, the plain jumps
 * (0x36) taken and the others not, up to its first return. The foot is
 * the first walk before the player is placed, the exit where the last
 * placing (0x0B), or a walk after it, leaves him. A script that changes
 * the scene anywhere, or never places him, is no stairs. */
static int link_read(int i, struct route_link *l)
{
    int script = area_script(i), line, steps, walked = 0, placed = 0;

    if (script < 0) {
        return 0;
    }
    for (line = 0; line < SCRIPT_LINES; line++) {
        s32 op = rd_s32(script_line(script, line) + CMD_OPCODE);

        if (op == SCRIPT_RETURN0) {
            break;
        }
        if (op == SCRIPT_CHANGE_SCENE) {
            return 0;
        }
    }
    l->area = i;
    l->script = script;
    for (line = 0, steps = 0; line >= 0 && line < SCRIPT_LINES && steps < SCRIPT_LINES; steps++) {
        const u8 *cmd = script_line(script, line);
        s32 op = rd_s32(cmd + CMD_OPCODE);
        int x = rd_s32(cmd + CMD_PARAM(2)), y = rd_s32(cmd + CMD_PARAM(3));

        if (op == SCRIPT_RETURN0 || op == SCRIPT_RETURN) {
            break;
        }
        if (op == SCRIPT_JUMP) {
            line = rd_s32(cmd + CMD_PARAM(1));
            continue;
        }
        if (for_player(cmd) && walk_op(op)) {
            if (placed) {
                l->exit_x = x;
                l->exit_y = y;
            } else if (!walked) {
                l->foot_x = x;
                l->foot_y = y;
                walked = 1;
            }
        } else if (for_player(cmd) && op == SCRIPT_SET_ACTOR_POSITION) {
            l->exit_x = x;
            l->exit_y = y;
            placed = 1;
        }
        line++;
    }
    if (!placed) {
        return 0;
    }
    if (!walked) {
        const u8 *poly = scene_polygon(&g_world.file, rd_s32(scene_action(&g_world.file, i) + ACTION_POLYGON));

        if (poly == NULL) {
            return 0;
        }
        l->foot_x = (rd_s32(poly + POLYGON_RECT) + rd_s32(poly + POLYGON_RECT + 8)) / 2;
        l->foot_y = (rd_s32(poly + POLYGON_RECT + 4) + rd_s32(poly + POLYGON_RECT + 12)) / 2;
    }
    return 1;
}

/* Whether stairs i take the player now: their script, run with the game
 * flags as they are (0x04) and the player as its actor (0x3F), reaches
 * the line that places him before a return. Other tests are taken as
 * passed. SCN.006's stairs 0x1E2 and 0x1E4 need flag 53. */
static int link_usable(int i)
{
    int script = s_links.l[i].script, line = 0, steps;

    for (steps = 0; line >= 0 && line < SCRIPT_LINES && steps < SCRIPT_LINES; steps++) {
        const u8 *cmd = script_line(script, line);
        s32 op = rd_s32(cmd + CMD_OPCODE), p1 = rd_s32(cmd + CMD_PARAM(1));

        if (op == SCRIPT_RETURN0 || op == SCRIPT_RETURN) {
            return 0;
        }
        if (op == SCRIPT_SET_ACTOR_POSITION && for_player(cmd)) {
            return 1;
        }
        if (op == SCRIPT_JUMP) {
            line = p1;
        } else if (op == SCRIPT_JUMP_IF_GAME_FLAG && p1 >= 0
                   && (rd_s32(cmd + CMD_PARAM(2)) ? !game_flag_get(p1) : game_flag_get(p1))) {
            line = rd_s32(cmd + CMD_PARAM(3));
        } else if (op == SCRIPT_JUMP_IF_NOT_ACTOR && !for_player(cmd)) {
            line = rd_s32(cmd + CMD_PARAM(2));
        } else {
            line++;
        }
    }
    return 0;
}

/* The scene's stairs, once a scene: its walkable areas whose script
 * moves the player and passes link_read. */
static void links_build(void)
{
    int i, n;

    if (s_links.scripts == g_world.file.scripts && s_links.scene == g_world.scene
        && s_links.player == g_world.player) {
        return;
    }
    s_links.scripts = g_world.file.scripts;
    s_links.scene = g_world.scene;
    s_links.player = g_world.player;
    s_links.count = 0;
    memset(s_link, -1, sizeof(s_link));
    n = SAN_MIN(scene_action_count(&g_world.file), MAX_AREAS);
    for (i = 0; i < MAX_AREAS; i++) {
        s_links.of[i] = -1;
    }
    for (i = 0; i < n && s_links.count < MAX_LINKS; i++) {
        struct route_link *l = &s_links.l[s_links.count];

        if ((rd_u32(scene_action(&g_world.file, i) + ACTION_FLAGS) & 1) && link_area(i) && link_read(i, l)) {
            s_links.of[i] = (short)s_links.count++;
        }
    }
    printf("route: scene %d: %d stairs\n", g_world.scene, s_links.count);
    for (i = 0; i < s_links.count; i++) {
        const struct route_link *l = &s_links.l[i];

        printf("route:   stairs %d: area %d (id 0x%X, script %d): foot (%d, %d), exit (%d, %d)\n", i,
               l->area, (unsigned)rd_s32(scene_action(&g_world.file, l->area) + ACTION_ID), l->script,
               l->foot_x, l->foot_y, l->exit_x, l->exit_y);
    }
}

static int link_of(int area)
{
    return area >= 0 && area < MAX_AREAS ? s_links.of[area] : -1;
}

/* The walkable area at (x, y), or -1: Scene_findActionArea (type 1).
 * Past the stairs (s_mode) an area's "flag clear" conditions count as
 * held: the floors one leaves clear those flags (the cells' when the
 * player walks out), while what has to be set (a door open) still has
 * to be. */
static int area_at(int x, int y)
{
    int i;

    if (!s_mode) {
        return world_find_action_area(1, x, y);
    }
    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
        int k, ok = (rd_u32(a + ACTION_FLAGS) & 1) != 0;

        for (k = 0; k < 10 && ok; k++) {
            s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

            if (flag == 0) {
                break;      /* type 1 stops at the first empty one */
            }
            ok = flag < 0 || game_flag_get(flag);
        }
        if (ok && poly != NULL && polygon_contains(poly, x, y)) {
            return i;
        }
    }
    return -1;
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
    u8 *k = &s_kind[s_mode][n];

    if (*k == CELL_UNKNOWN) {
        int x = node_x(n), y = node_y(n), area = area_at(x, y);

        s_area[s_mode][n] = (short)area;
        /* Past the stairs the scene's rectangle may be another (the
         * mansion's floors). */
        if ((!s_mode && !world_in_scene_rect(x, y)) || area == -1) {
            *k = CELL_SHUT;
        } else {
            *k = link_area(area) ? CELL_LINK : CELL_OPEN;
        }
    }
    return *k;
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

    if (k == CELL_SHUT || (k == CELL_LINK && s_area[s_mode][n] != s_start_area)) {
        return 0;
    }
    return s_mode || !s_actors || !blocked(n);
}

/* Whether the pixels between the nodes c and n, in two areas, are floor
 * too: two areas that only touch at a corner leave a one pixel gap,
 * which no walk crosses. */
static int areas_meet(int c, int n)
{
    int x0 = node_x(c), y0 = node_y(c), dx = node_x(n) - x0, dy = node_y(n) - y0, k;

    if (s_area[s_mode][c] == s_area[s_mode][n]) {
        return 1;
    }
    for (k = 1; k < GRID; k++) {
        if (area_at(x0 + dx * k / GRID, y0 + dy * k / GRID) == -1) {
            return 0;
        }
    }
    return 1;
}

/* Node c, on the floor, beside node n of stairs li, in direction d: a
 * doorstep, kept when it is the nearest yet to their foot. */
static void door_note(int li, int c, int d)
{
    const struct route_link *l = &s_links.l[li];
    int dx = node_x(c) - l->foot_x, dy = node_y(c) - l->foot_y, e = dx * dx + dy * dy;

    if (s_usable[li] && kind(c) == CELL_OPEN && e <= FOOT_REACH * FOOT_REACH && (s_door[li] < 0 || e < s_door_d[li])) {
        s_door[li] = c;
        s_door_dir[li] = d;
        s_door_d[li] = e;
    }
}

/* The search from (sx, sy): every node it reaches, s_from and s_dist
 * set, and the stairs' doorsteps it reaches. */
static void search(int sx, int sy)
{
    int head = 0, tail = 0, start = node_of(sx, sy), d, i;

    memset(s_from, 0, sizeof(s_from));
    for (i = 0; i < MAX_LINKS; i++) {
        s_door[i] = -1;
    }
    kind(start);
    s_from[start] = -1;
    s_dist[start] = 0;
    s_queue[tail++] = start;
    while (head < tail) {
        int c = s_queue[head++];

        for (d = 0; d < 8; d++) {
            int nx = c % GRID_W + walk_delta[d][0], ny = c / GRID_W + walk_delta[d][1], n, li;

            if (nx < 0 || ny < 0 || nx >= GRID_W || ny >= GRID_H) {
                continue;
            }
            n = ny * GRID_W + nx;
            if (s_from[n] != 0) {
                continue;
            }
            if (!node_open(n)) {
                if (kind(n) == CELL_LINK && s_area[s_mode][n] != s_start_area
                    && (li = link_of(s_area[s_mode][n])) >= 0 && areas_meet(c, n)) {
                    door_note(li, c, d);
                }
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
            s_dist[n] = s_dist[c] + 1;
            s_queue[tail++] = n;
        }
    }
}

/* Whether (x, y) is floor the route may end on. */
static int floor_at(int x, int y)
{
    int area = area_at(x, y);

    return area != -1 && (s_mode || world_in_scene_rect(x, y)) && (!link_area(area) || area == s_start_area);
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

/* Whether a floor's nearest point to the target, at square distance d,
 * is clearly nearer than another's, at square distance best: at most
 * NEARER_PERCENT as far. */
static int nearer(int d, int best)
{
    return best == 0x7FFFFFFF || (double)d * 100.0 * 100.0 < (double)best * NEARER_PERCENT * NEARER_PERCENT;
}

/* The floors the stairs join, as a graph: node 0 where the player
 * stands, node i + 1 the exit of stairs i; an edge the walk from a node
 * to a doorstep its floor reaches, and the climb. Dijkstra to the
 * nearest node whose floor reaches (x, y), searching each node's floor
 * as it is settled; when none does, the floor whose point is nearest
 * it, if clearly nearer than the one he stands on. The stairs taken go
 * in plan->link; their number is returned (0: none), the first one's
 * doorstep in (*dx, *dy). */
static int links_route(int x, int y, int sx, int sy, struct route_plan *plan, int *dx, int *dy)
{
    int dist[MAX_LINKS + 1], prev[MAX_LINKS + 1], done[MAX_LINKS + 1];
    int door[MAX_LINKS], door_dir[MAX_LINKS], chain[MAX_LINKS + 1];
    int n = s_links.count, best = 0x7FFFFFFF, best_node = -1, i, u, hops;
    int near_d = 0x7FFFFFFF, near_node = -1, here_d = 0x7FFFFFFF;

    for (i = 0; i <= n; i++) {
        dist[i] = 0x7FFFFFFF;
        prev[i] = -1;
        done[i] = 0;
    }
    dist[0] = 0;
    for (;;) {
        int end, d, exact;

        for (u = -1, i = 0; i <= n; i++) {
            if (!done[i] && dist[i] != 0x7FFFFFFF && (u < 0 || dist[i] < dist[u])) {
                u = i;
            }
        }
        if (u < 0 || dist[u] >= best) {
            break;
        }
        done[u] = 1;
        if (u == 0) {
            s_mode = 0;
            s_start_area = world_find_action_area(1, sx, sy);
            search(sx, sy);
            for (i = 0; i < n; i++) {
                door[i] = s_door[i];
                door_dir[i] = s_door_dir[i];
            }
        } else {
            const struct route_link *l = &s_links.l[u - 1];

            s_mode = 1;
            s_start_area = area_at(l->exit_x, l->exit_y);
            search(l->exit_x, l->exit_y);
        }
        end = route_end(x, y, &d, &exact);
        if (u == 0) {
            here_d = d;
        } else if (end >= 0 && exact && dist[u] + s_dist[end] < best) {
            best = dist[u] + s_dist[end];
            best_node = u;
        } else if (end >= 0 && !exact && nearer(d, near_d)) {
            near_d = d;
            near_node = u;
        }
        for (i = 0; i < n; i++) {
            int alt;

            if (s_door[i] < 0 || done[i + 1]) {
                continue;
            }
            alt = dist[u] + s_dist[s_door[i]] + CLIMB;
            if (alt < dist[i + 1]) {
                dist[i + 1] = alt;
                prev[i + 1] = u;
            }
        }
    }
    s_mode = 0;
    plan->exact = best_node >= 0;
    if (best_node < 0) {
        if (near_node < 0 || !nearer(near_d, here_d)) {
            return 0;
        }
        best_node = near_node;
    }
    for (hops = 0, u = best_node; u > 0; u = prev[u]) {
        chain[hops++] = u - 1;
    }
    plan->hops = SAN_MIN(hops, ROUTE_MAX_HOPS);
    for (i = 0; i < plan->hops; i++) {
        plan->link[i] = chain[hops - 1 - i];
    }
    *dx = node_x(door[plan->link[0]]);
    *dy = node_y(door[plan->link[0]]);
    plan->step_dir = door_dir[plan->link[0]];
    return hops;
}

/* The legs over the floor he stands on to (x, y), or the reachable
 * point nearest it. */
static int plan_floor(int x, int y, int sx, int sy, struct route_plan *plan)
{
    int end, d0, d1, exact0, exact1, i, n, ax, ay, goal_x, goal_y;

    s_mode = 0;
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

int route_plan(int x, int y, struct route_plan *plan)
{
    int sx, sy, end, d, exact, door_x, door_y, i;

    memset(plan, 0, sizeof(*plan));
    if (g_world.file.world == NULL) {
        return -1;
    }
    links_build();
    for (i = 0; i < s_links.count; i++) {
        s_usable[i] = (u8)(link_usable(i) && !(s_route.failed & (1u << i)));
    }
    player_feet(&sx, &sy);
    memset(s_kind, CELL_UNKNOWN, sizeof(s_kind));
    memset(s_block, 0, sizeof(s_block));
    others_list();

    /* Not on the floor he stands on: by the stairs, when they go there. */
    s_mode = 0;
    s_actors = 0;
    s_start_area = world_find_action_area(1, sx, sy);
    search(sx, sy);
    end = route_end(x, y, &d, &exact);
    if (end >= 0 && !exact && s_links.count > 0 && links_route(x, y, sx, sy, plan, &door_x, &door_y) > 0) {
        int exact_there = plan->exact, n = plan_floor(door_x, door_y, sx, sy, plan);

        plan->exact = exact_there;
        return n;
    }
    return plan_floor(x, y, sx, sy, plan);
}

/* Whether the path the game's walk just set keeps out of the links but
 * the one he stands in. */
static int path_clear(void)
{
    int count = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), i, k, x0, y0;

    player_feet(&x0, &y0);
    s_mode = 0;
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
    for (i = 0; i < plan->hops; i++) {
        const struct route_link *l = &s_links.l[plan->link[i]];

        printf("%s stairs %d (area %d, script %d) to (%d, %d)", i == 0 ? ", then" : ",", plan->link[i],
               l->area, l->script, l->exit_x, l->exit_y);
    }
    printf("\n");
}

/* Walks from the doorstep into the stairs as a player walks (status 1),
 * until their script takes over. */
static void step_in(const struct route_plan *plan)
{
    int x, y;

    player_feet(&x, &y);
    s_route.phase = PHASE_STEP;
    s_route.link = plan->link[0];
    s_route.step_dir = plan->step_dir;
    s_route.step_start = g_world.frames;
    world_walk_start();
    g_world.steer = 2;
    g_world.steer_dir = s_route.step_dir;
    printf("frame %u: route steps into stairs %d (area %d) from (%d, %d), direction %d\n",
           (unsigned)g_world.frames, s_route.link, s_links.l[s_route.link].area, x, y, s_route.step_dir);
}

/* A short leg off a point where no leg starts: on an area's edge a
 * pixel the grid does not see may be off the areas (SCN.005's walkway
 * at (601, 192), where stairs 1 up leave the player): the game's walk
 * finds a path, but its first step stops there. The step that goes, of
 * GRID pixels in the 8 directions, nearest (tx, ty), but the first
 * `skip` (those that went nowhere). */
static int step_aside(int sx, int sy, int tx, int ty, int skip, int *x, int *y)
{
    int tried = 0, d;

    while (tried != 0xFF) {
        int best = -1, best_d = 0x7FFFFFFF;

        for (d = 0; d < 8; d++) {
            int px = sx + walk_delta[d][0] * GRID, py = sy + walk_delta[d][1] * GRID;
            int e = (px - tx) * (px - tx) + (py - ty) * (py - ty);

            if (!(tried & (1 << d)) && e < best_d) {
                best_d = e;
                best = d;
            }
        }
        tried |= 1 << best;
        *x = sx + walk_delta[best][0] * GRID;
        *y = sy + walk_delta[best][1] * GRID;
        if (floor_at(*x, *y) && skip-- <= 0 && try_walk(*x, *y)) {
            return 1;
        }
    }
    return 0;
}

/* Starts the next leg: 1 started (or the step into the stairs), 0 none
 * goes now, -1 there. */
static int next_leg(void)
{
    struct route_plan plan;
    int n = route_plan(s_route.x, s_route.y, &plan), sx, sy, k;

    if (n < 0) {
        return 0;
    }
    s_route.hops = plan.hops;
    if (n == 0) {
        if (plan.hops > 0) {
            step_in(&plan);
            return 1;
        }
        return -1;
    }
    s_route.goal_x = plan.x[n - 1];
    s_route.goal_y = plan.y[n - 1];
    player_feet(&sx, &sy);
    if (s_route.blocked > 0 && step_aside(sx, sy, plan.x[0], plan.y[0], s_route.blocked - 1, &k, &n)) {
        /* The last leg went nowhere. */
        s_route.leg_x = k;
        s_route.leg_y = n;
    } else if (try_walk(plan.x[0], plan.y[0])) {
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
        if (k <= 0 && !step_aside(sx, sy, plan.x[0], plan.y[0], 0, &px, &py)) {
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
    if (n < 0 || (n == 0 && plan.hops == 0)) {
        printf("frame %u: route to (%d, %d): %s\n", (unsigned)g_world.frames, x, y,
               n == 0 ? "there" : "no way");
        return 0;
    }
    print_plan("to", &plan);
    s_route.active = 1;
    s_route.hops = plan.hops;
    player_feet(&s_route.goal_x, &s_route.goal_y);
    if (n > 0) {
        s_route.goal_x = plan.x[n - 1];
        s_route.goal_y = plan.y[n - 1];
    }
    return 1;
}

/* Lets go of the step into the stairs. */
static void step_end(int stop)
{
    if (s_route.phase == PHASE_STEP) {
        g_world.steer = 0;
        if (stop) {
            world_walk_stop();
        }
        s_route.phase = PHASE_WALK;
    }
}

void route_cancel(int stop)
{
    if (s_route.active && stop && s_route.walking && player_status() == ACTOR_STATUS_WALKING_PATH) {
        actor_stop(g_world.player);
    }
    if (s_route.active) {
        step_end(stop);
    }
    s_route.active = 0;
}

int route_active(void)
{
    return s_route.active;
}

int route_stepping(void)
{
    return s_route.active && s_route.phase == PHASE_STEP;
}

static void route_end_with(const char *why)
{
    int x, y;

    step_end(1);
    player_feet(&x, &y);
    printf("frame %u: route to (%d, %d) %s at (%d, %d) after %d legs, %d stairs\n", (unsigned)g_world.frames,
           s_route.x, s_route.y, why, x, y, s_route.legs, s_route.climbs);
    s_route.active = 0;
}

/* Whether a script holds the player (the cursor gate), or, on the
 * stairs, their script still runs. */
static int held_now(void)
{
    return !game_takes_clicks() || g_world.busy || g_world.matte != 0
           || (s_route.phase != PHASE_WALK && script_in_queue(s_links.l[s_route.link].script));
}

/* The step into the stairs, a frame: 1 while it goes on. */
static int step_update(void)
{
    int status = player_status(), frames = (int)(g_world.frames - s_route.step_start);

    if (held_now()) {
        /* Their script took over: it walks him up or down, then gives
         * him back (route_update waits for that). Before it hides the
         * cursor it may already walk him (SCN.006's 0x12). */
        g_world.steer = 0;
        s_route.phase = PHASE_CLIMB;
        s_route.held = 1;
        s_route.held_start = g_world.frames;
        s_route.walking = 0;
        player_feet(&s_route.held_x, &s_route.held_y);
        printf("frame %u: route: the stairs' script %d took over\n", (unsigned)g_world.frames,
               s_links.l[s_route.link].script);
        return 1;
    }
    if (frames > STEP_MAX || (frames > STEP_SETTLE && status != ACTOR_STATUS_WALKING)) {
        step_end(1);
        if (++s_route.step_tries >= STEP_TRIES) {
            printf("frame %u: route: stairs %d never took over: planned without them\n",
                   (unsigned)g_world.frames, s_route.link);
            s_route.failed |= 1u << s_route.link;
            s_route.step_tries = 0;
        }
        s_route.wait = BLOCKED_WAIT;
        return 1;
    }
    g_world.steer = 2;
    g_world.steer_dir = s_route.step_dir;
    return 1;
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
    if (s_route.phase == PHASE_STEP && step_update()) {
        return;
    }
    if (held_now()) {
        /* A script holds the player (the cursor gate): the route waits.
         * Most such scripts are a remark as he walks in an area the first
         * time; the leg he walked is left to the script. The stairs'
         * script gives him back at their exit. */
        if (!s_route.held) {
            s_route.held = 1;
            s_route.held_start = g_world.frames;
            s_route.walking = 0;
            player_feet(&s_route.held_x, &s_route.held_y);
        } else if (s_route.phase == PHASE_CLIMB && g_world.frames - s_route.held_start > CLIMB_MAX) {
            route_end_with("given up: the stairs' script holds the player");
        }
        return;
    }
    if (s_route.held) {
        s_route.held = 0;
        player_feet(&x, &y);
        if (s_route.phase == PHASE_CLIMB) {
            const struct route_link *l = &s_links.l[s_route.link];

            s_route.phase = PHASE_WALK;
            s_route.step_tries = 0;
            if (abs(x - l->exit_x) <= LINK_NEAR && abs(y - l->exit_y) <= LINK_NEAR) {
                s_route.climbs++;
                printf("frame %u: route: off stairs %d at (%d, %d)%s\n", (unsigned)g_world.frames,
                       s_route.link, x, y, g_world.run ? ", running" : "");
            } else {
                /* The script went another way (a flag, a remark): the
                 * route goes on without them. */
                s_route.failed |= 1u << s_route.link;
                printf("frame %u: route: stairs %d left him at (%d, %d), not (%d, %d): planned without them\n",
                       (unsigned)g_world.frames, s_route.link, x, y, l->exit_x, l->exit_y);
            }
        } else if (abs(x - s_route.held_x) > HELD_MOVE || abs(y - s_route.held_y) > HELD_MOVE) {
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
    if (s_route.hops == 0 && abs(x - s_route.goal_x) <= NEAR && abs(y - s_route.goal_y) <= NEAR) {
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
