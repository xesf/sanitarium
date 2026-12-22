/*
 * focus.c - play without a pointer (see focus.h and docs/controls.md).
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "cursor.h"
#include "debug.h"
#include "focus.h"
#include "graphic.h"
#include "input.h"
#include "platform.h"
#include "screen.h"
#include "text.h"
#include "walk.h"
#include "world.h"

#define MAX_HOTSPOTS 128
#define REACH 260.0f        /* background pixels, y counted twice */
#define FACING 2.0f         /* how much a hotspot off to the side costs */
#define KEEP 0.8f           /* a new best must beat the focus by this */
#define LEAVE_MANUAL 90     /* walking this far ends a choice by L1 / R1 */
#define PUSH_FRAMES 6       /* world frames a push must leave him in place */
#define PUSH_STILL 14       /* in place: his feet stay this near (they jitter) */
#define STICK_HELD 0.38f    /* a direction counts held past this, as in viewer.c */
#define PROMPT_FONT RESOURCE_ID(1, 0x20)

static struct {
    int index, type;        /* in focus, or -1 */
    int manual;             /* chosen with L1 / R1, the d-pad or a push */
    int anchor_x, anchor_y; /* where the player stood then */
    int marking;            /* the hotspots are shown */
    int scene;
    int used;               /* used with A: kept until he is steered or
                             * another is chosen */
    int hidden;             /* kept while a script runs, not drawn */
} s_focus = { -1, 0, 0, 0, 0, 0, 0, 0, 0 };

/* A push of the stick or the d-pad: which way, what was in focus then,
 * and where and when he began to walk that way. */
static struct {
    int active, walking;
    u32 frame;
    int x, y, dx, dy;
    int index, type;
} s_push;

static struct world_hotspot s_spots[MAX_HOTSPOTS];
static int s_count;

void focus_reset(void)
{
    s_focus.index = -1;
    s_focus.manual = 0;
    s_focus.marking = 0;
    s_focus.used = 0;
    s_focus.hidden = 0;
    s_push.active = 0;
}

/* Not in the original: while the game holds the player (a script, the
 * matte), the hotspot just used stays in focus, hidden, so that when he
 * is free again the focus is where it was: what he used, not the best
 * one from where the action left him. Otherwise the focus is dropped. */
void focus_hold(void)
{
    if (s_focus.used && s_focus.index >= 0) {
        s_focus.hidden = 1;
        s_focus.marking = 0;
        s_push.active = 0;
    } else {
        focus_reset();
    }
}

int focus_current(int *type)
{
    *type = s_focus.type;
    return s_focus.index;
}

static void player_feet(int *x, int *y)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);

    *x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    *y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
}

/* The distance in the scene's plane: the floor is drawn at half height. */
static float distance(int dx, int dy)
{
    return sqrtf((float)dx * (float)dx + 4.0f * (float)dy * (float)dy);
}

/* In reach: some part of its box lies within REACH of the player. A
 * point inside a large polygon (a desk, a walkway) can be far from the
 * part he stands at. */
static int in_reach(const struct world_hotspot *h, int px, int py)
{
    int x = SAN_CLAMP(px, h->left, h->right), y = SAN_CLAMP(py, h->top, h->bottom);

    return distance(x - px, y - py) <= REACH;
}

/* How well (dx, dy) lines up with direction `dir`: 1 straight ahead, 0
 * to the side, -1 behind. */
static float facing(int dx, int dy, int dir)
{
    float d = distance(dx, dy), sx = (float)walk_delta[dir & 7][0], sy = (float)walk_delta[dir & 7][1];

    return d > 0.5f ? ((float)dx * sx + 2.0f * (float)dy * sy) / (d * sqrtf(sx * sx + sy * sy)) : 0.0f;
}

/* Lower is better: near, and ahead of where the player faces. Ahead
 * counts once its distance, to the side three times, behind five. */
static float score(const struct world_hotspot *h, int px, int py, int dir)
{
    int dx = h->x - px, dy = h->y - py;

    return distance(dx, dy) * (1.0f + FACING * (1.0f - facing(dx, dy, dir)));
}

static int find(int index, int type)
{
    int i;

    for (i = 0; i < s_count; i++) {
        if (s_spots[i].index == index && s_spots[i].type == type) {
            return i;
        }
    }
    return -1;
}

static void set_focus(int i, int manual)
{
    s_focus.index = i >= 0 ? s_spots[i].index : -1;
    s_focus.type = i >= 0 ? s_spots[i].type : 0;
    s_focus.manual = manual && i >= 0;
    s_focus.used = 0;
    player_feet(&s_focus.anchor_x, &s_focus.anchor_y);
}

/* The best hotspot in reach, or the best one on screen. */
static int best_of(int px, int py, int dir)
{
    int i, best = -1;
    float best_score = 0.0f;

    for (i = 0; i < s_count; i++) {
        float sc = score(&s_spots[i], px, py, dir) + (in_reach(&s_spots[i], px, py) ? 0.0f : 100000.0f);

        if (best < 0 || sc < best_score) {
            best = i;
            best_score = sc;
        }
    }
    return best;
}

/* While the player is steered (`moving`) the best one wins at once, and
 * a choice by L1 / R1 or a push holds only while he stays in place
 * (against a wall). Standing, the focus holds until another one is
 * clearly better, and a choice until he walks away. */
static void choose(int px, int py, int dir, int moving)
{
    int best, cur = find(s_focus.index, s_focus.type);

    if (s_focus.used && cur >= 0 && !moving) {
        return;     /* what he used, until he is steered */
    }
    if (s_focus.manual && cur >= 0
        && distance(px - s_focus.anchor_x, py - s_focus.anchor_y) < (moving ? PUSH_STILL : LEAVE_MANUAL)) {
        return;
    }
    if (moving) {
        s_focus.manual = 0;
        cur = -1;
    }
    best = best_of(px, py, dir);
    if (cur >= 0 && best >= 0 && best != cur) {
        float keep = score(&s_spots[cur], px, py, dir) + (in_reach(&s_spots[cur], px, py) ? 0.0f : 100000.0f);
        float sc = score(&s_spots[best], px, py, dir) + (in_reach(&s_spots[best], px, py) ? 0.0f : 100000.0f);

        if (sc > keep * KEEP) {
            best = cur;
        }
    }
    set_focus(best, 0);
}

/* L1 / R1: the next one to the left or right on screen, among those in
 * reach (all of them when none is). */
static void cycle(int px, int py, int step)
{
    int i, cur = find(s_focus.index, s_focus.type), any = 0, pick = -1;

    for (i = 0; i < s_count; i++) {
        any |= in_reach(&s_spots[i], px, py);
    }
    for (i = 0; i < s_count; i++) {
        const struct world_hotspot *h = &s_spots[i];
        int key, best_key, cur_key;

        if (any && !in_reach(h, px, py)) {
            continue;
        }
        key = h->x * 4096 + h->y;
        cur_key = cur >= 0 ? s_spots[cur].x * 4096 + s_spots[cur].y : (step > 0 ? -1 : 1 << 30);
        best_key = pick >= 0 ? s_spots[pick].x * 4096 + s_spots[pick].y : 0;
        if (i == cur || (step > 0 ? key <= cur_key : key >= cur_key)) {
            continue;
        }
        if (pick < 0 || (step > 0 ? key < best_key : key > best_key)) {
            pick = i;
        }
    }
    if (pick < 0) {
        /* Wrap around: the first (or last) of them. */
        for (i = 0; i < s_count; i++) {
            const struct world_hotspot *h = &s_spots[i];

            if (any && !in_reach(h, px, py)) {
                continue;
            }
            if (pick < 0 || (step > 0 ? h->x * 4096 + h->y < s_spots[pick].x * 4096 + s_spots[pick].y
                                      : h->x * 4096 + h->y > s_spots[pick].x * 4096 + s_spots[pick].y)) {
                pick = i;
            }
        }
    }
    if (pick >= 0) {
        set_focus(pick, 1);
    }
}

/* Of n points, the one that lies most in direction (dx, dy) from (x, y),
 * within 60 degrees of it; -1 if none. */
static int towards(const int (*points)[2], int n, int from, int x, int y, int dx, int dy)
{
    int i, best = -1;
    float best_d = 0.0f;

    for (i = 0; i < n; i++) {
        float ox = (float)(points[i][0] - x), oy = (float)(points[i][1] - y);
        float d = sqrtf(ox * ox + oy * oy), along = ox * (float)dx + oy * (float)dy;

        if (i == from || d < 1.0f || along < 0.5f * d * sqrtf((float)(dx * dx + dy * dy))) {
            continue;
        }
        /* Nearer, and closer to the line, is better. */
        d = d * (2.0f - along / (d * sqrtf((float)(dx * dx + dy * dy))));
        if (best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

static int pressed_direction(int *dx, int *dy)
{
    *dx = input_pressed(INPUT_RIGHT) - input_pressed(INPUT_LEFT);
    *dy = input_pressed(INPUT_DOWN) - input_pressed(INPUT_UP);
    if (*dx == 0 && *dy == 0) {
        /* The stick, once it leaves the middle. */
        static int was;
        float mx = g_input.move_x, my = g_input.move_y;
        int now = mx * mx + my * my > 0.5f;

        if (now && !was) {
            *dx = mx > 0.38f ? 1 : mx < -0.38f ? -1 : 0;
            *dy = my > 0.38f ? 1 : my < -0.38f ? -1 : 0;
        }
        was = now;
    }
    return *dx != 0 || *dy != 0;
}

/* A push that leaves the player in place (a wall, a desk): he walks
 * that way and his feet stay put. The first push focuses what lies that
 * way (the walk did); one made while that was already in focus moves
 * on to the next hotspot beyond it, as the d-pad does with the hotspots
 * shown. A hotspot behind another one (a key on a cabinet) is reached
 * so. A push is a new direction of the stick, the d-pad or the keys,
 * not their repeat. */
static void push(int px, int py)
{
    static int was_x, was_y;
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int dx = g_input.move_x > STICK_HELD ? 1 : g_input.move_x < -STICK_HELD ? -1 : 0;
    int dy = g_input.move_y > STICK_HELD ? 1 : g_input.move_y < -STICK_HELD ? -1 : 0;
    int fresh = (dx != 0 || dy != 0) && (dx != was_x || dy != was_y);

    was_x = dx;
    was_y = dy;
    if (fresh) {
        s_push.active = 1;
        s_push.walking = 0;
        s_push.dx = dx;
        s_push.dy = dy;
        s_push.index = s_focus.index;
        s_push.type = s_focus.type;
        return;
    }
    if (!s_push.active) {
        return;
    }
    if (dx != s_push.dx || dy != s_push.dy) {
        s_push.active = 0;     /* let go, or turned */
    } else if (!s_push.walking) {
        /* From when he walks that way (he may turn first, or wait for
         * a line to end). */
        if (rd_s32(p + ACTOR_STATUS) == ACTOR_STATUS_WALKING
            && walk_delta[rd_s32(p + ACTOR_DIRECTION) & 7][0] == dx
            && walk_delta[rd_s32(p + ACTOR_DIRECTION) & 7][1] == dy) {
            s_push.walking = 1;
            s_push.frame = g_world.frames;
            s_push.x = px;
            s_push.y = py;
        }
    } else if (distance(px - s_push.x, py - s_push.y) >= PUSH_STILL) {
        s_push.active = 0;     /* he walks */
    } else if (g_world.frames - s_push.frame >= PUSH_FRAMES) {
        int cur = find(s_focus.index, s_focus.type);

        s_push.active = 0;
        if (cur >= 0 && s_focus.index == s_push.index && s_focus.type == s_push.type) {
            int points[MAX_HOTSPOTS][2], i, k;

            for (i = 0; i < s_count; i++) {
                points[i][0] = s_spots[i].x;
                points[i][1] = s_spots[i].y;
            }
            k = towards((const int (*)[2])points, s_count, cur, s_spots[cur].x, s_spots[cur].y, dx, dy);
            if (k >= 0) {
                set_focus(k, 1);
            }
        }
    }
}

/* The ring: the directions move between the items, A takes one, B or Y
 * puts them away. */
static void update_inventory(void)
{
    int n = world_item_count(), i, dx, dy, points[8][2];

    if (n == 0) {
        return;
    }
    if (g_world.item_focus < 0 || g_world.item_focus >= n) {
        g_world.item_focus = 0;
    }
    for (i = 0; i < n; i++) {
        world_item_place(i, n, &points[i][0], &points[i][1]);
    }
    if (pressed_direction(&dx, &dy)) {
        int k = towards((const int (*)[2])points, n, g_world.item_focus,
                        points[g_world.item_focus][0], points[g_world.item_focus][1], dx, dy);

        if (k >= 0) {
            g_world.item_focus = k;
        }
    }
    if (input_pressed(INPUT_CONFIRM)) {
        world_pick_item(g_world.item_focus);
    } else if (input_pressed(INPUT_CANCEL) || input_pressed(INPUT_INVENTORY)) {
        world_toggle_inventory();
    }
}

int focus_update(void)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS), px, py, dx, dy;

    if (s_focus.scene != g_world.scene) {
        s_focus.scene = g_world.scene;
        focus_reset();
    }
    g_world.pointer_x = g_world.pointer_y = -1;
    if (world_inventory_open()) {
        s_focus.index = -1;
        update_inventory();
        return 1;
    }
    g_world.item_focus = -1;
    s_count = 0;
    if (status == ACTOR_STATUS_DISABLED || g_world.matte > 0) {
        focus_hold();
        return 0;
    }
    s_focus.hidden = 0;
    if (input_pressed(INPUT_INVENTORY) && world_toggle_inventory()) {
        g_world.item_focus = 0;
        return 1;
    }
    if (input_pressed(INPUT_CANCEL) && rd_s32(p + ACTOR_FIELD_638) != 0) {
        world_drop_item();
    }
    s_count = world_hotspots(s_spots, MAX_HOTSPOTS);
    player_feet(&px, &py);
    s_focus.marking = input_down(INPUT_SHOW_HOTSPOTS);
    if (s_focus.marking) {
        if (pressed_direction(&dx, &dy)) {
            int points[MAX_HOTSPOTS][2], i, cur = find(s_focus.index, s_focus.type), k;

            for (i = 0; i < s_count; i++) {
                points[i][0] = s_spots[i].x;
                points[i][1] = s_spots[i].y;
            }
            k = towards((const int (*)[2])points, s_count, cur, cur >= 0 ? s_spots[cur].x : px,
                        cur >= 0 ? s_spots[cur].y : py, dx, dy);
            if (k >= 0) {
                set_focus(k, 1);
            }
        }
    } else if (input_pressed(INPUT_NEXT_TARGET) || input_pressed(INPUT_PREV_TARGET)) {
        cycle(px, py, input_pressed(INPUT_NEXT_TARGET) ? 1 : -1);
    } else {
        choose(px, py, rd_s32(p + ACTOR_DIRECTION), g_world.steer == 2);
        push(px, py);
    }
    if (find(s_focus.index, s_focus.type) < 0) {
        s_focus.index = -1;
    }
    if (find(s_focus.index, s_focus.type) < 0) {
        s_focus.used = 0;
    }
    if (input_pressed(INPUT_CONFIRM) && s_focus.index >= 0) {
        world_use_hotspot(s_focus.index, s_focus.type);
        s_focus.used = 1;
    }
    return s_focus.marking;
}

static u8 bright(void)
{
    int i, best = 0, best_v = -1;

    for (i = 1; i < 256; i++) {
        int v = g_screen.palette[3 * i] + g_screen.palette[3 * i + 1] + g_screen.palette[3 * i + 2];

        if (v > best_v) {
            best_v = v;
            best = i;
        }
    }
    return (u8)best;
}

#define ICON_MAX 96

/* Each cursor is the pointer's arrow with an icon beside it. The arrow
 * is the shape that touches its hotspot: mark it (8-connected) in
 * `arrow`, frame pixels row by row. */
static void find_arrow(const struct graphic_frame *f, int tip_x, int tip_y, u8 *arrow)
{
    static short stack[ICON_MAX * ICON_MAX][2];
    int n = 0, dy, dx, best = 1 << 30;

    memset(arrow, 0, (size_t)(f->width * f->height));
    /* The tip, or the shape pixel nearest it. */
    for (dy = -3; dy <= 3; dy++) {
        for (dx = -3; dx <= 3; dx++) {
            int x = tip_x + dx, y = tip_y + dy;

            if (x >= 0 && y >= 0 && x < f->width && y < f->height
                && f->pixels[y * f->width + x] != 0 && dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                stack[0][0] = (short)x;
                stack[0][1] = (short)y;
                n = 1;
            }
        }
    }
    if (n) {
        arrow[stack[0][1] * f->width + stack[0][0]] = 1;
    }
    while (n > 0) {
        int x = stack[--n][0], y = stack[n][1];

        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                int nx = x + dx, ny = y + dy;

                if (nx < 0 || ny < 0 || nx >= f->width || ny >= f->height
                    || arrow[ny * f->width + nx] || f->pixels[ny * f->width + nx] == 0) {
                    continue;
                }
                arrow[ny * f->width + nx] = 1;
                stack[n][0] = (short)nx;
                stack[n][1] = (short)ny;
                n++;
            }
        }
    }
}

/* The icons, made once per cursor frame: the frame's pixels without
 * the arrow (colour 0 there) and the box around what is left. */
#define ICON_CACHE 96

struct icon {
    resource_id id;
    int frame;
    int width, x0, y0, x1, y1;     /* x1 < 0: nothing left */
    u8 *pixels;
};

static const struct icon *icon_get(resource_id id, int frame)
{
    static struct icon cache[ICON_CACHE];
    static int next;
    static u8 arrow[ICON_MAX * ICON_MAX];
    struct graphic_frame f;
    struct icon *c;
    int i, hx, hy, n;

    for (i = 0; i < ICON_CACHE; i++) {
        if (cache[i].pixels != NULL && cache[i].id == id && cache[i].frame == frame) {
            return &cache[i];
        }
    }
    if (!graphic_frame(id, frame, &f) || f.width > ICON_MAX || f.height > ICON_MAX) {
        return NULL;
    }
    n = f.width * f.height;
    c = &cache[next];
    next = (next + 1) % ICON_CACHE;
    free(c->pixels);
    c->pixels = (u8 *)malloc((size_t)n);
    if (c->pixels == NULL) {
        return NULL;
    }
    graphic_hotspot(id, frame, &hx, &hy);
    find_arrow(&f, hx - f.x, hy - f.y, arrow);
    c->id = id;
    c->frame = frame;
    c->width = f.width;
    c->x0 = f.width;
    c->y0 = f.height;
    c->x1 = c->y1 = -1;
    for (i = 0; i < n; i++) {
        int px = i % f.width, py = i / f.width;

        c->pixels[i] = arrow[i] ? 0 : f.pixels[i];
        if (c->pixels[i] != 0) {
            c->x0 = SAN_MIN(c->x0, px);
            c->y0 = SAN_MIN(c->y0, py);
            c->x1 = SAN_MAX(c->x1, px);
            c->y1 = SAN_MAX(c->y1, py);
        }
    }
    return c;
}

/* A cursor's icon without its arrow, centred on (x, y); returns the
 * icon's right edge. */
static int draw_icon(resource_id id, int frame, int x, int y)
{
    const struct icon *c = icon_get(id, frame);
    int px, py, left, top;

    if (c == NULL || c->x1 < 0) {
        return x;
    }
    left = x - (c->x0 + c->x1) / 2;
    top = y - (c->y0 + c->y1) / 2;
    for (py = SAN_MAX(c->y0, g_screen.clip.top - top); py <= SAN_MIN(c->y1, g_screen.clip.bottom - top); py++) {
        const u8 *in = c->pixels + py * c->width;
        u8 *out = g_screen.pixels + (size_t)(top + py) * (size_t)g_screen.pitch + left;
        int from = SAN_MAX(c->x0, g_screen.clip.left - left), to = SAN_MIN(c->x1, g_screen.clip.right - left);

        for (px = from; px <= to; px++) {
            if (in[px] != 0) {
                out[px] = in[px];
            }
        }
    }
    return left + c->x1;
}

/* The cursor the pointer would show over it, animated, without the
 * pointer's arrow: the icon centred on the point. */
static void draw_marker(const struct world_hotspot *h, int lit)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int held = rd_s32(p + ACTOR_FIELD_638), slot = world_hotspot_cursor(h->action);
    resource_id id;
    int count, frame, x, y;

    if (held > 0 && held <= 16) {
        id = rd_u32(g_world.file.world + WS_ITEM_CURSORS_ACTIVE + 4 * (u32)held);
    } else {
        id = rd_u32(g_world.file.world + WS_CURSORS + 4 * (u32)(slot >= 0 ? slot : CURSOR_SLOT_LOOK));
    }
    x = h->x - world_camera_x() + g_world.view_x;
    y = h->y - world_camera_y() + g_world.view_y;
    if (held <= 0 && slot < 0) {
        /* No cursor of its own (the pointer's plain arrow): a dot, larger
         * when lit. */
        int r = lit ? 4 + (int)(platform_ticks() / CURSOR_FRAME_MS) % 2 : 3, k;

        for (k = -r; k <= r; k++) {
            int half = r - (k < 0 ? -k : k);

            screen_fill_rect(x - half - 1, y + k, 2 * half + 3, 1, 0);
        }
        for (k = 1 - r; k < r; k++) {
            int half = r - 1 - (k < 0 ? -k : k);

            screen_fill_rect(x - half, y + k, 2 * half + 1, 1, bright());
        }
        if (lit) {
            text_load_font(PROMPT_FONT);
            text_set_position(x + r + 6, y - 6);
            text_draw(g_input.last_device == INPUT_DEVICE_PAD ? g_platform_confirm_name : "E");
        }
        return;
    }
    count = id != 0 ? graphic_frame_count(id) : 0;
    if (count <= 0) {
        return;
    }
    /* Bouncing, one frame each 100 ms by the clock, as the cursor
     * (world frames are 55 ms); the others still. */
    frame = lit ? (int)(platform_ticks() / CURSOR_FRAME_MS % (u32)(2 * count)) : 0;
    if (frame >= count) {
        frame = 2 * count - 1 - frame;
    }
    {
        int right = draw_icon(id, frame, x, y) + 6;

        if (lit) {
            text_load_font(PROMPT_FONT);
            text_set_position(right, y - 6);
            text_draw(g_input.last_device == INPUT_DEVICE_PAD ? g_platform_confirm_name : "E");
        }
    }
}

void focus_draw(void)
{
    int i, cur = find(s_focus.index, s_focus.type);

    if (s_focus.hidden) {
        return;
    }
    if (s_focus.marking) {
        for (i = 0; i < s_count; i++) {
            if (i != cur) {
                draw_marker(&s_spots[i], 0);
            }
        }
    }
    if (cur < 0) {
        return;
    }
    if (s_spots[cur].type == WORLD_HIT_AREA && g_debug.enabled) {
        world_outline_action(s_spots[cur].index, bright());
    }
    draw_marker(&s_spots[cur], 1);
}
