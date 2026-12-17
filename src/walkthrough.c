/*
 * walkthrough.c - the checklist and its autoplay (see walkthrough.h).
 * Not in the original.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "walkthrough.h"
#include "walkthrough_int.h"

#include "actor.h"
#include "cursor.h"
#include "encounter.h"
#include "game.h"
#include "input.h"
#include "puzzles/puzzle.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "text.h"
#include "polygon.h"
#include "walk.h"
#include "world.h"

#define PANEL_FONT RESOURCE_ID(1, 0x20)     /* the debug menu's font */
#define LINE_H 16
#define ENCOUNTER_RUNS 0x6C                 /* an encounter record's run count */

static const struct wt_chapter *const s_chapters[] = {
    &g_wt_chapter1, &g_wt_chapter2, &g_wt_chapter3, &g_wt_chapter4, &g_wt_chapter5,
    &g_wt_chapter6, &g_wt_chapter7, &g_wt_chapter8, &g_wt_chapter9
};

/* The walkthrough chapter of each scene, from the scenes' object names:
 * 1 the tower (5), 2 the town (6), 3 the courtyard and chapel (7), 4 the
 * circus (8), 5 the laboratory (9), 6 the hive (10), 7 the morgue and
 * cemetery (11), 8 the village and maze (12), 9 the gauntlet to the end
 * (13 .. 17). */
static const int s_scene_chapter[SCENE_LAST - SCENE_FIRST + 1] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 9, 9, 9
};

int walkthrough_chapter_of_scene(int scene)
{
    if (scene < SCENE_FIRST || scene > SCENE_LAST) {
        return 0;
    }
    return s_scene_chapter[scene - SCENE_FIRST];
}

int walkthrough_chapter_count(void)
{
    return (int)SAN_ARRAY_SIZE(s_chapters);
}

static const struct wt_chapter *chapter_steps(int number)
{
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_chapters); i++) {
        if (s_chapters[i]->number == number) {
            return s_chapters[i];
        }
    }
    return NULL;
}

/* ---- conditions ------------------------------------------------------- */

static u8 *player(void)
{
    return scene_actor(&g_world.file, g_world.player);
}

static int player_ready(void);

/* Whether action area `id` can be used: its game flags hold (as
 * Scene_findActionArea tests them). */
static int area_on(int id)
{
    int i = world_action_index(id), k;
    const u8 *a;

    if (i < 0) {
        return 0;
    }
    a = scene_action(&g_world.file, i);
    for (k = 0; k < 10; k++) {
        s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

        if (flag != 0 && (flag > 0 ? !game_flag_get(flag) : game_flag_get(-flag))) {
            return 0;
        }
    }
    return 1;
}

static int cond_true(const struct wt_cond *c)
{
    switch (c->kind) {
    case WT_FLAG:
        return game_flag_get(c->a) != 0;
    case WT_FLAG_CLEAR:
        return game_flag_get(c->a) == 0;
    case WT_OBJECT_GONE: {
        int i = world_object_index(c->a);

        return i >= 0 && (rd_u32(scene_object(&g_world.file, i) + OBJ_FLAGS) & OBJECT_DESTROYED) != 0;
    }
    case WT_ENCOUNTER: {
        u8 *items = encounter_items();

        return items != NULL && c->a >= 0 && c->a < encounter_item_count()
               && items[ENCOUNTER_ITEM_SIZE * c->a + ENCOUNTER_RUNS] != 0;
    }
    case WT_ITEM:
        return script_has_item(g_world.player, c->a, 0);
    case WT_SCENE_PAST:
        return g_world.scene > c->a;
    case WT_PLAYER_FREE:
        return player_ready();
    case WT_AREA_ON:
        return area_on(c->a);
    case WT_PLAYER_IN: {
        const u8 *p = player();
        int i = world_find_action_area(1, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2),
                                       rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2));

        return i >= 0 && rd_s32(scene_action(&g_world.file, i) + ACTION_ID) == c->a;
    }
    case WT_PLAYER_AT: {
        const u8 *p = player();

        return rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2) == c->a
               && rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2) == c->b;
    }
    case WT_NONE:
    default:
        return 0;
    }
}

/* A step is done when any of its conditions holds. A WT_SCENE_PAST step
 * of an earlier chapter is done in any later scene, and every step of
 * an earlier chapter is taken as done there (its state is gone with its
 * scene). */
static int step_done(const struct wt_chapter *ch, const struct wt_step *s)
{
    int i;

    if (g_world.file.world == NULL) {
        return 0;
    }
    if (walkthrough_chapter_of_scene(g_world.scene) > ch->number) {
        return 1;
    }
    if (s->kind == WT_BUG_CHECK) {
        for (i = 0; i < WT_CONDS; i++) {
            if (s->done[i].kind != WT_NONE && !cond_true(&s->done[i])) {
                return 0;
            }
        }
        return 1;
    }
    for (i = 0; i < WT_CONDS; i++) {
        if (s->done[i].kind != WT_NONE && cond_true(&s->done[i])) {
            return 1;
        }
    }
    return 0;
}

/* ---- the panel -------------------------------------------------------- */

/* Bug checks that passed in this run's autoplay: their conditions hold
 * only for a moment, so the panel shows the verdict. */
#define LATCH_STEPS 64
static u8 s_bug_passed[10][LATCH_STEPS];

static int panel_done(const struct wt_chapter *ch, int i)
{
    if (ch->steps[i].kind == WT_BUG_CHECK) {
        return i < LATCH_STEPS && s_bug_passed[ch->number][i];
    }
    return step_done(ch, &ch->steps[i]);
}

int g_walkthrough_panel;
static int s_panel_chapter;     /* the chapter shown, 0: the scene's */
static int s_panel_scroll;

void walkthrough_panel_open(int open)
{
    g_walkthrough_panel = open;
    s_panel_chapter = 0;
    s_panel_scroll = 0;
}

static int shown_chapter(void)
{
    return s_panel_chapter ? s_panel_chapter : SAN_MAX(walkthrough_chapter_of_scene(g_world.scene), 1);
}

int walkthrough_panel_update(void)
{
    int ch;

    if (!g_walkthrough_panel) {
        return 0;
    }
    if (input_pressed(INPUT_CANCEL)) {
        walkthrough_panel_open(0);
        return 1;
    }
    ch = shown_chapter();
    if (input_pressed(INPUT_LEFT) && ch > 1) {
        s_panel_chapter = ch - 1;
        s_panel_scroll = 0;
    }
    if (input_pressed(INPUT_RIGHT) && ch < 9) {
        s_panel_chapter = ch + 1;
        s_panel_scroll = 0;
    }
    if (input_pressed(INPUT_UP)) {
        s_panel_scroll = SAN_MAX(s_panel_scroll - 1, 0);
    }
    if (input_pressed(INPUT_DOWN)) {
        s_panel_scroll++;
    }
    return 1;
}

static u8 nearest(int r, int g, int b)
{
    int i, best = 0, best_d = 1 << 30;

    for (i = 0; i < 256; i++) {
        int dr = g_screen.palette[3 * i] - r, dg = g_screen.palette[3 * i + 1] - g;
        int db = g_screen.palette[3 * i + 2] - b, d = dr * dr + dg * dg + db * db;

        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return (u8)best;
}

void walkthrough_panel_draw(void)
{
    const struct wt_chapter *ch;
    int number, x, y, w = SCREEN_BASE_WIDTH - 24, rows, i, first, next = -1, done = 0;
    char s[160];

    if (!g_walkthrough_panel || g_world.file.world == NULL) {
        return;
    }
    number = shown_chapter();
    ch = chapter_steps(number);
    x = g_screen.origin_x + (SCREEN_BASE_WIDTH - w) / 2;
    y = 24;
    rows = (g_screen.height - y - 2 * LINE_H - 24) / LINE_H;
    if (ch != NULL) {
        for (i = 0; i < ch->count; i++) {
            if (panel_done(ch, i)) {
                done++;
            } else if (next < 0 && ch->steps[i].kind != WT_OPTIONAL) {
                next = i;
            }
        }
    }
    s_panel_scroll = SAN_MIN(s_panel_scroll, ch != NULL ? SAN_MAX(ch->count - rows, 0) : 0);
    first = s_panel_scroll;
    {
        int n = ch != NULL ? SAN_MIN(ch->count - first, rows) : 1;

        screen_fill_rect(x - 8, y - 6, w + 16, LINE_H * (n + 2) + 12, nearest(0, 0, 0));
    }
    text_load_font(PANEL_FONT);
    if (ch == NULL) {
        snprintf(s, sizeof(s), "Walkthrough %d: not written yet   (< > chapter)", number);
        text_set_position(x, y);
        text_draw(s);
        return;
    }
    snprintf(s, sizeof(s), "Walkthrough %d: %s   %d/%d   (< > chapter)", number, ch->name, done,
             ch->count);
    text_set_position(x, y);
    text_draw(s);
    for (i = first; i < ch->count && i < first + rows; i++) {
        const struct wt_step *st = &ch->steps[i];
        int line = y + LINE_H * (i - first + 1);

        snprintf(s, sizeof(s), "%s %s%s", panel_done(ch, i) ? "[x]" : "[ ]", st->text,
                 st->kind == WT_OPTIONAL ? "  (optional)" : st->kind == WT_BUG_CHECK ? "  (bug)" : "");
        text_set_position(x, line);
        text_draw(i == next ? ">" : " ");
        text_set_position(x + 14, line);
        text_draw(s);
    }
    if (ch->count > first + rows) {
        text_set_position(x + 14, y + LINE_H * (rows + 1));
        text_draw("...");
    }
}

#define READY_TIMEOUT 4000      /* frames until the player can act */
#define STEP_TIMEOUT 6000       /* frames for a step's ops and its condition */
#define SETTLE 6                /* frames after an op before the next */
#define TRIES 3                 /* a step's ops at most this many times */
#define BUG_WAIT 110            /* world frames (6 s) a bug check waits for the game to come back */
#define CANCEL_EVERY 12         /* frames between presses that leave an encounter */
#define ASK_MAX 40              /* keywords one step's talks ask at most (ASK_ALL) */

static struct {
    const struct wt_chapter *ch;
    int active;
    int step, op, phase, tries;
    int wait;           /* frames to let pass */
    int frame;          /* autoplay frames */
    int since;          /* frames in this step */
    int legs;           /* legs of the walk under way */
    int walking;        /* a leg under way */
    int approached;     /* near the hotspot used next */
    int blocked;        /* frames waited for a way to open */
    int leg_x, leg_y;   /* where the leg under way started */
    int ops_done;       /* the world frame + 1 when its actions were done; 0 not yet */
    u32 release;        /* actions to let go this frame */
    int goal_x, goal_y; /* where a USE_ACTOR walks (the actor moves) */
    int ask;            /* ASK_ALL: the talks ask every keyword before leaving */
    int asked;          /* keywords asked in this step */
    int failed;
} s_auto;

/* ---- routes ----------------------------------------------------------- */

/* The game's own walk finds only short paths (a line, two legs, or its
 * search along the areas); a player clicks along the way, and takes the
 * stairs, which are areas whose script moves him to another level. The
 * autoplay does the same: a search over a grid of the walkable areas
 * (world_find_action_area, as Actor_canMove tests) finds the way, through
 * the chapter's links (the stairs) when the goal is on another level, and
 * the player walks it in legs, each as far as the game's walk reaches.
 * The routes keep out of the links' areas but the one they go to. */
#define GRID 4
#define GRID_W (1200 / GRID)
#define GRID_H (1000 / GRID)
#define LEG_TRIES 32        /* route points tried for one leg */
#define ROUTE_LEGS 60       /* legs before a walk gives up */
#define NEAR 3              /* pixels: arrived */
#define REACHED 6           /* a route ends this near its goal: any point of a grid cell */
#define MAX_HOPS 4          /* links in one route */
#define DOORSTEP 12         /* pixels: the floor before a link's point */
#define BLOCKED_WAIT 1500   /* frames to wait when no leg goes (an actor in the way) */
#define BLOCKED_RETRY 10    /* frames between tries then */

enum { CELL_UNKNOWN, CELL_OPEN, CELL_LINK, CELL_SHUT };

static int s_from[GRID_W * GRID_H];     /* the node it came from + 1; 0 unseen, -1 the start */
static int s_queue[GRID_W * GRID_H];
static int s_route[GRID_W * GRID_H];    /* [0] the end, back to the start */
static int s_route_len;

static int s_optimistic;    /* areas count whatever their game flags */
static int s_actors;        /* the other actors where they stand block the way */

/* Whether an actor standing there stops the player's walk: a step from
 * (x, y), whichever way, meets another actor (Actor_canMoveCheckActors).
 * The game's walk stops there, so the routes go around them. */
static int actor_in_way(int x, int y)
{
    int d;

    for (d = 0; d < 8; d++) {
        if (!actor_clear_of_others(g_world.player, x, y, d)) {
            return 1;
        }
    }
    return 0;
}

/* The walkable area at (x, y), or -1: as Scene_findActionArea (type 1).
 * With s_optimistic, an area's "flag clear" conditions count as held:
 * past a link the floors one leaves turn those flags off again (the
 * cells' flags when the player walks out), while what has to be set (a
 * bridge out, a door open) still has to be. */
static int area_at(int x, int y)
{
    int i;

    if (!s_optimistic) {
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

static int link_at(int x, int y)
{
    const struct wt_chapter *ch = s_auto.ch;
    int i, area = area_at(x, y);

    for (i = 0; ch != NULL && area >= 0 && i < ch->link_count; i++) {
        if (rd_s32(scene_action(&g_world.file, area) + ACTION_ID) == ch->links[i].area) {
            return i;
        }
    }
    return -1;
}

static u8 s_cells[2][GRID_W * GRID_H];  /* by s_optimistic */

static int cell(int n)
{
    u8 *c = &s_cells[s_optimistic][n];

    if (*c == CELL_UNKNOWN) {
        int x = (n % GRID_W) * GRID, y = (n / GRID_W) * GRID;

        if (!world_in_scene_rect(x, y) || area_at(x, y) == -1) {
            *c = CELL_SHUT;
        } else {
            *c = link_at(x, y) >= 0 ? CELL_LINK : s_actors && actor_in_way(x, y) ? CELL_SHUT : CELL_OPEN;
        }
    }
    return *c;
}

static int node_of(int x, int y)
{
    x = SAN_CLAMP((x + GRID / 2) / GRID, 0, GRID_W - 1);
    y = SAN_CLAMP((y + GRID / 2) / GRID, 0, GRID_H - 1);
    return y * GRID_W + x;
}

/* The search from (sx, sy): every node it reaches, s_from set. Link
 * nodes are reached but not gone through, but for those of the link the
 * player stands in. */
static void route_search(int sx, int sy)
{
    int head = 0, tail = 0, start = node_of(sx, sy), here = link_at(sx, sy), d;

    memset(s_from, 0, sizeof(s_from));
    s_from[start] = -1;
    s_queue[tail++] = start;
    while (head < tail) {
        int c = s_queue[head++];

        /* The stairs he stands on are left as a floor. */
        if (c != start && cell(c) == CELL_LINK
            && (here < 0 || link_at((c % GRID_W) * GRID, (c / GRID_W) * GRID) != here)) {
            continue;
        }
        for (d = 0; d < 8; d++) {
            int nx = c % GRID_W + walk_delta[d][0], ny = c / GRID_W + walk_delta[d][1], n;

            if (nx < 0 || ny < 0 || nx >= GRID_W || ny >= GRID_H) {
                continue;
            }
            n = ny * GRID_W + nx;
            if (s_from[n] != 0 || cell(n) == CELL_SHUT) {
                continue;
            }
            /* No corners cut on a diagonal. */
            if (walk_delta[d][0] != 0 && walk_delta[d][1] != 0
                && (cell(c / GRID_W * GRID_W + nx) == CELL_SHUT || cell(ny * GRID_W + c % GRID_W) == CELL_SHUT)) {
                continue;
            }
            s_from[n] = c + 1;
            s_queue[tail++] = n;
        }
    }
}

/* The reached node nearest (x, y) within REACHED, or -1. */
static int route_reached(int x, int y)
{
    int gx = x / GRID, gy = y / GRID, r = REACHED / GRID + 1, best = -1, best_d = 0x7FFFFFFF, i, j;

    for (j = gy - r; j <= gy + r; j++) {
        for (i = gx - r; i <= gx + r; i++) {
            int n, d;

            if (i < 0 || j < 0 || i >= GRID_W || j >= GRID_H) {
                continue;
            }
            n = j * GRID_W + i;
            d = (i * GRID - x) * (i * GRID - x) + (j * GRID - y) * (j * GRID - y);
            if (s_from[n] != 0 && d < best_d && d <= REACHED * REACHED) {
                best_d = d;
                best = n;
            }
        }
    }
    return best;
}

/* Whether (x, y) is reached from (sx, sy) in at most `hops` links; the
 * first link to take goes in *first (-1: none, walk straight there). */
static int route_plan(int sx, int sy, int x, int y, int hops, int *first)
{
    const struct wt_chapter *ch = s_auto.ch;
    int i, reach[16], n = SAN_MIN(ch->link_count, 16);

    route_search(sx, sy);
    if (route_reached(x, y) >= 0) {
        *first = -1;
        return 1;
    }
    if (hops == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        reach[i] = route_reached(ch->links[i].from_x, ch->links[i].from_y) >= 0;
    }
    for (i = 0; i < n; i++) {
        int next;

        int was = s_optimistic, ok;

        if (!reach[i]) {
            continue;
        }
        s_optimistic = 1;
        ok = route_plan(ch->links[i].to_x, ch->links[i].to_y, x, y, hops - 1, &next);
        s_optimistic = was;
        if (ok) {
            *first = i;
            return 1;
        }
    }
    return 0;
}

static void player_feet(int *x, int *y)
{
    const u8 *p = player();

    *x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    *y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
}

/* Whether the path the game's walk just set keeps out of the links'
 * areas, but for link `allowed`. */
static int path_clear(int allowed)
{
    int count = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), i, k, x0, y0, here;

    player_feet(&x0, &y0);
    here = link_at(x0, y0);     /* the stairs he came up stay behind him */
    for (i = 0; i < count; i++) {
        int x1, y1, dir;

        walk_path_point(g_world.player, i, &x1, &y1, &dir);
        for (k = 1; k <= 16; k++) {
            int x = x0 + (x1 - x0) * k / 16, y = y0 + (y1 - y0) * k / 16, l = link_at(x, y);

            if (l >= 0 && l != allowed && l != here) {
                return 0;
            }
            if (s_actors && (i > 0 || k > 2) && actor_in_way(x, y)) {
                return 0;
            }
        }
        x0 = x1;
        y0 = y1;
    }
    return 1;
}

/* Starts the game's walk to (x, y), if it gets there without going
 * through another link's area. */
static int try_walk(int x, int y, int allowed)
{
    int ok;

    if (!walk_find_path(g_world.player, x, y)) {
        return 0;
    }
    /* Only a line or two legs, which Actor_canMove tested all along: the
     * walk's search can end a pixel off the areas, where no walk starts. */
    ok = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT) <= 2 && path_clear(allowed);
    walk_path_set(g_world.player, 0, 0);
    return ok && actor_walk_to(g_world.player, x, y, 0);
}

/* The floor next to the link point (*x, *y), on the side the player
 * comes from: a reached node outside the links, nearest the point. 1
 * and the point in (*x, *y) when the player has still to go there, 0
 * when he stands there (or there is none). */
static int doorstep(int sx, int sy, int *x, int *y)
{
    int gx = *x / GRID, gy = *y / GRID, best = -1, best_d = 0x7FFFFFFF, i, j, r = DOORSTEP / GRID + 1;

    s_optimistic = 0;
    route_search(sx, sy);
    for (j = gy - r; j <= gy + r; j++) {
        for (i = gx - r; i <= gx + r; i++) {
            int n = j * GRID_W + i, d = (i * GRID - *x) * (i * GRID - *x) + (j * GRID - *y) * (j * GRID - *y);

            if (i >= 0 && j >= 0 && i < GRID_W && j < GRID_H && s_from[n] != 0 && cell(n) == CELL_OPEN
                && d < best_d && d <= DOORSTEP * DOORSTEP) {
                best_d = d;
                best = n;
            }
        }
    }
    if (best < 0 || (abs(sx - (best % GRID_W) * GRID) <= NEAR && abs(sy - (best / GRID_W) * GRID) <= NEAR)) {
        return 0;
    }
    *x = (best % GRID_W) * GRID;
    *y = (best / GRID_W) * GRID;
    return 1;
}

/* Starts the next leg towards (x, y), around the other actors where
 * they stand with `actors` (else through them: they move). */
static int route_leg_actors(int x, int y, int actors)
{
    int sx, sy, first, goal_x = x, goal_y = y, end, i, step;

    player_feet(&sx, &sy);
    for (s_actors = actors; s_actors >= 0; s_actors--) {
        memset(s_cells, CELL_UNKNOWN, sizeof(s_cells));
        s_optimistic = 0;
        for (i = 0; i <= MAX_HOPS; i++) {   /* the fewest stairs first */
            if (route_plan(sx, sy, x, y, i, &first)) {
                break;
            }
        }
        if (i <= MAX_HOPS) {
            break;
        }
    }
    if (s_actors < 0) {
        s_actors = 0;
        return 0;
    }
    if (first >= 0) {
        goal_x = s_auto.ch->links[first].from_x;
        goal_y = s_auto.ch->links[first].from_y;
        /* To its doorstep first, as a stairs script started while the
         * player still walks gives up; then the last step in. */
        if (doorstep(sx, sy, &goal_x, &goal_y)) {
            first = -1;
        }
    } else {
        first = link_at(x, y);  /* a walk to the stairs themselves */
    }
    if (try_walk(goal_x, goal_y, first)) {
        return 1;
    }
    s_optimistic = 0;
    route_search(sx, sy);
    end = route_reached(goal_x, goal_y);
    if (end < 0) {
        return 0;
    }
    s_route_len = 0;
    for (i = end; i >= 0; i = s_from[i] - 1) {
        s_route[s_route_len++] = i;
        if (s_from[i] == -1) {
            break;
        }
    }
    step = SAN_MAX(s_route_len / LEG_TRIES, 1);
    for (i = 0; i < s_route_len - 1; i += step) {
        if (try_walk((s_route[i] % GRID_W) * GRID, (s_route[i] / GRID_W) * GRID, first)) {
            return 1;
        }
    }
    return 0;
}

/* The point nearest (x, y) the player can walk to, for someone who stands
 * outside the player's areas (Meg skips in a region of her own). */
static void nearest_reached(int *x, int *y)
{
    int sx, sy, n, best = -1, best_d = 0x7FFFFFFF;

    player_feet(&sx, &sy);
    memset(s_cells, CELL_UNKNOWN, sizeof(s_cells));
    s_optimistic = 0;
    route_search(sx, sy);
    for (n = 0; n < GRID_W * GRID_H; n++) {
        int dx = (n % GRID_W) * GRID - *x, dy = (n / GRID_W) * GRID - *y;

        if (s_from[n] != 0 && cell(n) == CELL_OPEN && dx * dx + dy * dy < best_d) {
            best_d = dx * dx + dy * dy;
            best = n;
        }
    }
    if (best >= 0) {
        *x = (best % GRID_W) * GRID;
        *y = (best / GRID_W) * GRID;
    }
}

/* Starts the next leg towards (x, y): around the other actors first;
 * through them when that finds none (one may stand at the goal or in a
 * narrow way, and they move). */
static int route_leg(int x, int y)
{
    return route_leg_actors(x, y, 1) || route_leg_actors(x, y, 0);
}

static int player_near(int x, int y)
{
    int px, py;

    player_feet(&px, &py);
    return abs(px - x) <= NEAR && abs(py - y) <= NEAR;
}

/* ---- autoplay --------------------------------------------------------- */

int walkthrough_autoplay_active(void)
{
    return s_auto.active;
}

int walkthrough_autoplay_start(int chapter)
{
    memset(&s_auto, 0, sizeof(s_auto));
    s_auto.ch = chapter_steps(chapter);
    if (s_auto.ch == NULL) {
        printf("walkthrough: chapter %d has no steps yet\n", chapter);
        return 0;
    }
    s_auto.active = 1;
    printf("walkthrough: chapter %d, %s: %d steps\n", chapter, s_auto.ch->name, s_auto.ch->count);
    return 1;
}

static int player_status(void)
{
    return rd_s32(player() + ACTOR_STATUS);
}

/* The player can act as one would: no cut scene, script, encounter,
 * puzzle or movie holds him, and he stands. */
static int player_ready(void)
{
    int status;

    if (g_world.file.world == NULL || g_world.encounter || puzzle_current() >= 0 || cursor_hidden()
        || g_world.busy || g_world.next_scene != 0 || g_world.matte != 0) {
        return 0;
    }
    status = player_status();
    return status == ACTOR_STATUS_ENABLED || status == ACTOR_STATUS_IDLE;
}

static void press(int action)
{
    g_input.pressed |= 1u << action;
    g_input.down |= 1u << action;
    s_auto.release |= 1u << action;
    g_input.last_device = INPUT_DEVICE_PAD;
}

static int item_slot(int item)
{
    int i, n = world_item_count();

    for (i = 0; i < n; i++) {
        if (rd_s32(player() + ACTOR_REACTIONS + 4 * i) == item) {
            return i;
        }
    }
    return -1;
}

static void dump_state(void)
{
    const u8 *p = player();
    int i;

    printf("  scene %d, frame %u, player at (%d, %d), status %d, holding %d, items", g_world.scene,
           (unsigned)g_world.frames, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2),
           rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2), rd_s32(p + ACTOR_STATUS),
           rd_s32(p + ACTOR_FIELD_638));
    for (i = 0; i < 8; i++) {
        printf(" %d", rd_s32(p + ACTOR_REACTIONS + 4 * i));
    }
    printf("\n  area %d, flags 3..6: %d %d %d %d\n", world_find_action_area(1, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2), rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2)), game_flag_get(3), game_flag_get(4), game_flag_get(5), game_flag_get(6));
    printf("  cursor %s, busy %d, encounter %d, puzzle %d, matte %d\n",
           cursor_hidden() ? "hidden" : "shown", g_world.busy, g_world.encounter, puzzle_current(),
           g_world.matte);
}

static void fail(const char *why)
{
    const struct wt_step *st = &s_auto.ch->steps[s_auto.step];
    int i;

    printf("walkthrough: step %d \"%s\" %s at frame %u: %s\n", s_auto.step + 1, st->text,
           st->kind == WT_OPTIONAL ? "MISSED (optional)" : "FAIL", (unsigned)g_world.frames, why);
    for (i = 0; i < WT_CONDS; i++) {
        if (st->done[i].kind != WT_NONE) {
            printf("  expected: condition %d (%d) %s\n", st->done[i].kind, st->done[i].a,
                   cond_true(&st->done[i]) ? "holds" : "does not hold");
        }
    }
    dump_state();
    if (st->kind != WT_OPTIONAL) {
        s_auto.failed = 1;
    }
}

static void next_step(void)
{
    s_auto.step++;
    s_auto.op = s_auto.phase = s_auto.tries = s_auto.since = s_auto.ops_done = 0;
    s_auto.wait = 0;
    s_auto.ask = s_auto.asked = 0;
    s_auto.walking = s_auto.legs = s_auto.approached = 0;  /* a walk the last step left */
}

static const char *op_name(enum wt_op_kind kind)
{
    static const char *const names[] = {
        "end", "use area", "use object", "item on area", "item on object", "walk",
        "open puzzle", "part", "wait", "take stairs", "hold", "use actor", "ask all"
    };

    return (unsigned)kind < SAN_ARRAY_SIZE(names) ? names[kind] : "?";
}

/* Does op `o`: returns 1 when it is done (it may take a few frames). */
/* Walks towards (x, y) a leg at a time: 1 there, 0 under way, -1 no
 * way. */
static int walk_step(int x, int y)
{
    if (s_auto.walking) {
        int px, py;

        if (player_status() == ACTOR_STATUS_WALKING_PATH || player_status() == ACTOR_STATUS_WALKING) {
            return 0;
        }
        s_auto.walking = 0;
        player_feet(&px, &py);
        if (px == s_auto.leg_x && py == s_auto.leg_y && s_auto.blocked < BLOCKED_WAIT) {
            /* The leg went nowhere: someone stands in the way. */
            s_auto.blocked += BLOCKED_RETRY;
            s_auto.legs--;
            s_auto.wait = BLOCKED_RETRY;
            return 0;
        }
        if (px != s_auto.leg_x || py != s_auto.leg_y) {
            s_auto.blocked = 0;
        }
    }
    if (!player_ready()) {
        return 0;
    }
    if (player_near(x, y)) {
        s_auto.legs = s_auto.blocked = 0;
        return 1;
    }
    if (++s_auto.legs > ROUTE_LEGS) {
        s_auto.legs = s_auto.blocked = 0;
        return -1;
    }
    if (!route_leg(x, y)) {
        /* No leg starts: someone may stand in a narrow way. He moves on
         * now and then; a player waits for him. */
        if (s_auto.blocked < BLOCKED_WAIT) {
            s_auto.blocked += BLOCKED_RETRY;
            s_auto.legs--;
            s_auto.wait = BLOCKED_RETRY;
            return 0;
        }
        s_auto.legs = s_auto.blocked = 0;
        return -1;
    }
    s_auto.walking = 1;
    player_feet(&s_auto.leg_x, &s_auto.leg_y);
    return 0;
}

/* Where a hotspot's script first walks the player (opcodes 0x12 .. 0x14),
 * which it does only when the game's walk gets there: the autoplay goes
 * there first, as a player clicks his way near. */
static int script_walk_target(int script, int *x, int *y)
{
    const u8 *cmd;
    int line;

    if (script < 0 || (u32)script >= g_world.file.script_count) {
        return 0;
    }
    cmd = g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE;
    for (line = 0; line < SCRIPT_LINES; line++, cmd += SCRIPT_COMMAND_SIZE) {
        s32 op = rd_s32(cmd + CMD_OPCODE), actor = rd_s32(cmd + CMD_PARAM(1));

        if (op == SCRIPT_RETURN0) {
            return 0;
        }
        if ((op == SCRIPT_JUMP_IF_NO_PATH || op == SCRIPT_WALK_ACTOR || op == SCRIPT_WAIT_ACTOR_WALK)
            && (actor == -1 || actor == g_world.player)) {
            *x = rd_s32(cmd + CMD_PARAM(2));
            *y = rd_s32(cmd + CMD_PARAM(3));
            return 1;
        }
    }
    return 0;
}

/* The hotspot's index (area or object id), or -1 after a failure. */
static int hotspot(int area, int id)
{
    int index = area ? world_action_index(id) : world_object_index(id);

    if (index < 0) {
        fail("no such hotspot in the scene");
    }
    return index;
}

/* Goes near the hotspot first: 1 there (or its script walks by itself),
 * 0 under way. */
static int approach(int area, int index)
{
    int script, x, y;

    if (s_auto.approached) {
        return 1;
    }
    script = area ? rd_s32(scene_action(&g_world.file, index) + ACTION_SCRIPT)
                  : rd_s32(scene_object(&g_world.file, index) + OBJ_SCRIPT);
    if (script_walk_target(script, &x, &y)) {
        int r = walk_step(x, y);

        if (r == 0) {
            return 0;
        }
        if (r < 0) {
            printf("  frame %u: no way to (%d, %d), where the hotspot's script walks; used from here\n",
                   (unsigned)g_world.frames, x, y);
        }
    }
    s_auto.approached = 1;
    return 1;
}

/* Does op `o`: returns 1 when it is done (it may take a few frames). */
static int do_op(const struct wt_op *o)
{
    int index, area;

    switch (o->kind) {
    case WT_USE_AREA:
    case WT_USE_OBJECT:
        area = o->kind == WT_USE_AREA;
        if (!player_ready()) {
            return 0;
        }
        if ((index = hotspot(area, o->a)) < 0) {
            return 1;
        }
        if (!approach(area, index)) {
            return 0;
        }
        world_use_hotspot(index, area ? WORLD_HIT_AREA : WORLD_HIT_OBJECT);
        s_auto.approached = 0;
        return 1;
    case WT_USE_ACTOR:
        if (!player_ready()) {
            return 0;
        }
        if (o->a < 0 || o->a >= scene_actor_count(&g_world.file)) {
            fail("no such actor in the scene");
            return 1;
        }
        if (!s_auto.approached) {
            /* Where its script walks the player, else to the actor: the
             * game's walk beside him (opcode 0x56) goes only so far. */
            const u8 *a = scene_actor(&g_world.file, o->a);
            int r;

            if (s_auto.legs == 0 && !s_auto.walking) {
                s_auto.goal_x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2);
                s_auto.goal_y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
                if (!script_walk_target(rd_s32(a + ACTOR_SCRIPT), &s_auto.goal_x, &s_auto.goal_y)) {
                    nearest_reached(&s_auto.goal_x, &s_auto.goal_y);
                }
            }
            r = walk_step(s_auto.goal_x, s_auto.goal_y);
            if (r == 0) {
                return 0;
            }
            s_auto.approached = 1;
        }
        world_use_hotspot(o->a, WORLD_HIT_ACTOR);
        s_auto.approached = 0;
        return 1;
    case WT_ASK_ALL:
        s_auto.ask = 1;
        return 1;
    case WT_OPEN_PUZZLE:
        if (puzzle_current() >= 0) {
            s_auto.approached = 0;
            s_auto.phase = 0;
            return 1;
        }
        if (!player_ready()) {
            return 0;
        }
        if ((index = hotspot(1, o->a)) < 0) {
            return 1;
        }
        if (!approach(1, index)) {
            return 0;
        }
        if (++s_auto.phase > TRIES) {
            fail("no puzzle opened");
            return 1;
        }
        world_use_hotspot(index, WORLD_HIT_AREA);
        s_auto.wait = SETTLE;
        return 0;
    case WT_ITEM_ON_AREA:
    case WT_ITEM_ON_OBJECT:
        area = o->kind == WT_ITEM_ON_AREA;
        if (s_auto.phase == 0) {
            if (!player_ready()) {
                return 0;
            }
            if ((index = hotspot(area, o->b)) < 0) {
                return 1;
            }
            if (item_slot(o->a) < 0) {
                fail("the item is not carried");
                return 1;
            }
            if (!approach(area, index)) {
                return 0;
            }
            world_toggle_inventory();   /* as a click on the player */
            s_auto.phase = 1;
            return 0;
        }
        if (s_auto.phase == 1) {
            if (!world_inventory_open()) {
                return 0;
            }
            world_pick_item(item_slot(o->a));
            s_auto.phase = 2;
            return 0;
        }
        if (!player_ready()) {
            return 0;
        }
        if ((index = hotspot(area, o->b)) < 0) {
            return 1;
        }
        world_use_hotspot(index, area ? WORLD_HIT_AREA : WORLD_HIT_OBJECT);
        s_auto.phase = 0;
        s_auto.approached = 0;
        return 1;
    case WT_WALK:
        switch (walk_step(o->a, o->b)) {
        case 0:
            return 0;
        case -1:
            fail("no way there");
            return 1;
        default:
            return 1;
        }
    case WT_TAKE_STAIRS: {
        const struct wt_chapter *ch = s_auto.ch;
        int i;

        if (s_auto.walking && cursor_hidden()) {
            /* Its script took over (each hides the cursor first). */
            s_auto.walking = 0;
            s_auto.legs = 0;
            return 1;
        }
        for (i = 0; i < ch->link_count && ch->links[i].area != o->a; i++) {
        }
        if (i == ch->link_count) {
            fail("no such link in the chapter");
            return 1;
        }
        if (walk_step(ch->links[i].from_x, ch->links[i].from_y) < 0) {
            fail("no way to the stairs");
            return 1;
        }
        return 0;
    }
    case WT_HOLD:
        if (s_auto.phase == 0) {
            if (player_ready()) {
                return 0;   /* until a script holds him */
            }
            s_auto.phase = 1;
            g_input.pressed |= (u32)o->a;
        }
        if (player_ready()) {
            s_auto.phase = 0;
            return 1;       /* let go now */
        }
        g_input.down |= (u32)o->a;
        s_auto.release |= (u32)o->a;
        g_input.last_device = INPUT_DEVICE_PAD;
        return 0;
    case WT_PART:
        if (puzzle_current() < 0 && step_done(s_auto.ch, &s_auto.ch->steps[s_auto.step])) {
            return 1;   /* it ended as the step wanted (a game won early) */
        }
        if (puzzle_current() < 0 || !game_takes_clicks()) {
            return 0;
        }
        puzzle_focus_part(o->a);
        press(INPUT_CONFIRM);
        return 1;
    case WT_WAIT:
        if (s_auto.phase < o->a) {
            s_auto.phase++;
            return 0;
        }
        s_auto.phase = 0;
        return 1;
    case WT_END:
    default:
        return 1;
    }
}

int walkthrough_autoplay_frame(void)
{
    const struct wt_step *st;

    if (!s_auto.active) {
        return 0;
    }
    /* What was pressed last frame is let go now. */
    g_input.released |= s_auto.release;
    g_input.down &= ~s_auto.release;
    s_auto.release = 0;
    s_auto.frame++;
    if (s_auto.failed) {
        s_auto.active = 0;
        return -1;
    }
    if (s_auto.step >= s_auto.ch->count) {
        s_auto.active = 0;
        printf("walkthrough: chapter %d done at frame %u, scene %d\n", s_auto.ch->number,
               (unsigned)g_world.frames, g_world.scene);
        return 1;
    }
    /* An encounter the steps started (a talk, the files): leave it, as B
     * does, once its line ends. With ASK_ALL, every keyword is asked
     * first (A on it; A also cuts a line short). */
    if (g_world.encounter) {
        if (s_auto.frame % CANCEL_EVERY == 0) {
            int r = s_auto.ask && s_auto.asked < ASK_MAX ? encounter_focus_unasked() : 0;

            if (r == 1) {
                s_auto.asked++;
                printf("  frame %u: asks a keyword (%d)\n", (unsigned)g_world.frames, s_auto.asked);
                press(INPUT_CONFIRM);
            } else if (r == -2) {
                press(INPUT_CONFIRM);
            } else if (r == 0) {
                press(INPUT_CANCEL);
            }
        }
        return 0;
    }
    st = &s_auto.ch->steps[s_auto.step];
    s_auto.since++;
    if (s_auto.op == 0 && s_auto.phase == 0 && s_auto.tries == 0 && st->kind != WT_BUG_CHECK
        && step_done(s_auto.ch, st)) {
        printf("walkthrough: step %d \"%s\" already done\n", s_auto.step + 1, st->text);
        next_step();
        return 0;
    }
    if (s_auto.wait > 0) {
        s_auto.wait--;
        return 0;
    }
    if (s_auto.op < WT_OPS && st->ops[s_auto.op].kind != WT_END) {
        if (s_auto.since > STEP_TIMEOUT) {
            fail("timed out doing its actions");
            next_step();
            return 0;
        }
        if (do_op(&st->ops[s_auto.op])) {
            const struct wt_op *o = &st->ops[s_auto.op];

            printf("  frame %u: %s %d %d\n", (unsigned)g_world.frames, op_name(o->kind), o->a, o->b);
            s_auto.op++;
            s_auto.phase = 0;
            s_auto.wait = SETTLE;
        }
        return 0;
    }
    /* Every op done: the step passes once its condition holds and the
     * player can act again (or the next scene came). A bug check has
     * BUG_WAIT frames for it, and no second try. */
    if (s_auto.ops_done == 0) {
        s_auto.ops_done = (int)g_world.frames + 1;
    }
    if (st->kind == WT_BUG_CHECK) {
        if (step_done(s_auto.ch, st)) {
            if (s_auto.step < LATCH_STEPS) {
                s_bug_passed[s_auto.ch->number][s_auto.step] = 1;
            }
            printf("walkthrough: step %d \"%s\" PASS at frame %u (%d frames after its actions)\n",
                   s_auto.step + 1, st->text, (unsigned)g_world.frames, (int)g_world.frames + 1 - s_auto.ops_done);
            next_step();
        } else if ((int)g_world.frames + 1 - s_auto.ops_done > BUG_WAIT) {
            fail("the game did not come back in time");
            next_step();
        }
        return 0;
    }
    if (step_done(s_auto.ch, st) && (player_ready() || g_world.scene != s_auto.ch->scene
                                     || s_auto.step == s_auto.ch->count - 1)) {
        printf("walkthrough: step %d \"%s\" PASS at frame %u\n", s_auto.step + 1, st->text,
               (unsigned)g_world.frames);
        next_step();
        return 0;
    }
    if (player_ready() && puzzle_current() < 0) {
        if (++s_auto.tries < TRIES) {
            s_auto.op = 0;
            s_auto.ops_done = 0;
            s_auto.wait = SETTLE;
            return 0;
        }
        fail("its condition never held");
        next_step();
        return 0;
    }
    if (s_auto.since > STEP_TIMEOUT) {
        fail("timed out waiting for its condition");
        next_step();
    }
    return 0;
}
