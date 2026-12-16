/*
 * world.c - the scene being played (see world.h).
 */

#include <string.h>

#include "actor.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "polygon.h"
#include "screen.h"
#include "script.h"
#include "world.h"

struct world g_world;

/* Cursor slot that Scene_enter sets: cursorResources[9]. */
#define WS_CURSOR_ENTER (WS_CURSORS + 9 * 4)

int world_camera_x(void)
{
    return rd_s32(g_world.file.world + WS_X_LEFT);
}

int world_camera_y(void)
{
    return rd_s32(g_world.file.world + WS_Y_TOP);
}

void world_set_camera(int x, int y)
{
    wr_s32(g_world.file.world + WS_X_LEFT, x);
    wr_s32(g_world.file.world + WS_Y_TOP, y);
}

void world_leave(void)
{
    if (g_world.file.world != NULL) {
        resource_release_pack((int)RESOURCE_PACK(rd_u32(g_world.file.world + WS_BACKGROUND)));
        scene_file_free(&g_world.file);
    }
    memset(&g_world, 0, sizeof(g_world));
}

/* The setup Scene_enter gives every actor after the player: visible,
 * direction 1, standing, the position moved from the top left to the feet,
 * and a bounding rect of 2 * x2 by y2 (0x40E5E1 .. 0x40E63B). */
static void enter_actor(int index)
{
    u8 *a = scene_actor(&g_world.file, index);

    wr_u32(a + ACTOR_FLAGS, rd_u32(a + ACTOR_FLAGS) | ACTOR_VISIBLE);
    wr_s32(a + ACTOR_DIRECTION, 1);
    actor_update_status(index, ACTOR_STATUS_ENABLED);
    wr_s32(a + ACTOR_X1, rd_s32(a + ACTOR_X1) - rd_s32(a + ACTOR_X2));
    wr_s32(a + ACTOR_Y1, rd_s32(a + ACTOR_Y1) - rd_s32(a + ACTOR_Y2));
    wr_s32(a + ACTOR_RECT + 12, rd_s32(a + ACTOR_Y2));
    wr_s32(a + ACTOR_RECT + 8, 2 * rd_s32(a + ACTOR_X2));
}

/* sntrm.exe 0x40E460 Scene_enter */
int world_enter(int scene)
{
    struct scene_file file;
    resource_id tables[3];
    u8 *player;
    int i, n;

    if (!scene_file_load(scene, &file)) {
        return 0;
    }
    world_leave();
    g_world.file = file;
    g_world.scene = scene;
    g_world.object_x = g_world.object_y = -1;
    g_world.frames = 0;
    g_world.next_frame = 0;
    g_world.steer = 0;
    script_reset();
    game_flag_set(183);
    g_world.player = 0;

    /* Objects: priorities 4091, 4087, ... in file order, and the flags
     * 0x4000 and 0x8000 cleared. */
    n = scene_object_count(&g_world.file);
    for (i = 0; i < n; i++) {
        u8 *o = scene_object(&g_world.file, i);

        wr_s32(o + OBJ_PRIORITY, 4091 - 4 * i);
        wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~0xC000u);
    }

    {
        resource_id cursor = rd_u32(g_world.file.world + WS_CURSOR_ENTER);

        cursor_set(cursor, 0, graphic_frame_count(cursor), 0, CURSOR_ANIM_BOUNCE);
    }
    wr_s32(g_world.file.world + WS_SCENE_RECT, 0);
    screen_queue_clear();
    wr_s32(g_world.file.world + WS_MOTION, WORLD_MOTION_FOLLOW);

    /* The player: the rect first, and the scroll rect from it, then
     * visible and standing, then the position, in that order. */
    player = scene_actor(&g_world.file, g_world.player);
    wr_s32(player + ACTOR_RECT + 12, rd_s32(player + ACTOR_Y2));
    wr_s32(player + ACTOR_RECT + 8, 2 * rd_s32(player + ACTOR_X2));
    wr_s32(g_world.file.world + WS_BOUNDING_RECT, 195);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 4, 115);
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 8, 445 - 2 * rd_s32(player + ACTOR_X2));
    wr_s32(g_world.file.world + WS_BOUNDING_RECT + 12, 345 - rd_s32(player + ACTOR_Y2));
    wr_u32(player + ACTOR_FLAGS, rd_u32(player + ACTOR_FLAGS) | ACTOR_VISIBLE);
    actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    wr_s32(player + ACTOR_X1, rd_s32(player + ACTOR_X1) - rd_s32(player + ACTOR_X2));
    wr_s32(player + ACTOR_Y1, rd_s32(player + ACTOR_Y1) - rd_s32(player + ACTOR_Y2));

    n = scene_actor_count(&g_world.file);
    for (i = 1; i < n; i++) {
        enter_actor(i);
    }

    for (i = 0; i < 3; i++) {
        tables[i] = rd_u32(g_world.file.world + WS_SHADE_TABLES + 4 * i);
    }
    screen_setup_trans_tables(3, tables);
    screen_select_trans_table(1);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Update                                                              */

/* The centre of the object's current frame, for objects that track it
 * (OBJ_TRACK == 1): g_object_x / g_object_y. */
static void track_frame(const u8 *o, int frame)
{
    struct graphic_frame f;

    if (rd_s32(o + OBJ_TRACK) != 1 || !graphic_frame(rd_u32(o + OBJ_RESOURCE), frame, &f)) {
        return;
    }
    g_world.object_x = rd_s32(o + OBJ_X) + f.x + f.width / 2;
    g_world.object_y = rd_s32(o + OBJ_Y) + f.y + f.height / 2;
}

static void untrack(const u8 *o)
{
    if (rd_s32(o + OBJ_TRACK) == 1) {
        g_world.object_x = -1;
        g_world.object_y = -1;
    }
}

/* sntrm.exe 0x40CBD0 Object_update. Not yet: the object sounds
 * (Object_updateSoundItems, Object_playSounds), the chapter hooks
 * (a table at 0x445158), and Object_getRandomResourceId. */
static void update_objects(void)
{
    int i, n = scene_object_count(&g_world.file);
    u32 now = g_world.tick;

    for (i = 0; i < n; i++) {
        u8 *o = scene_object(&g_world.file, i);
        u32 flags = rd_u32(o + OBJ_FLAGS);
        int frame = rd_s32(o + OBJ_FRAME), count = rd_s32(o + OBJ_FRAME_COUNT);
        int fps = rd_s32(o + OBJ_FPS);
        u32 since = now - rd_u32(o + OBJ_TICK);
        u32 step_ms, wait_ms = 1000u * (u32)rd_s32(o + OBJ_WAIT);
        int changed = 0;
        s32 conds[OBJECT_FLAG_COUNT];
        int k;

        if (rd_s32(o + OBJ_STATUS) != 4) {
            continue;
        }
        for (k = 0; k < OBJECT_FLAG_COUNT; k++) {
            conds[k] = rd_s32(o + OBJ_GAME_FLAGS + 4 * k);
        }
        if (!(flags & OBJECT_VISIBLE) || !game_flags_match(conds, OBJECT_FLAG_COUNT)) {
            continue;
        }
        if (count <= 0) {
            continue;
        }
        /* Original bug: an object with 0 frames a second divides by zero
         * once one of its animation flags is set. Fixed: it stays still. */
        step_ms = fps > 0 ? 1000u / (u32)fps : 0xFFFFFFFFu;

        if ((flags & OBJECT_LOOP)
            || ((flags & OBJECT_IDLE) && (frame != 0 || since < wait_ms))) {
            /* Loops; an idle object plays its loop to frame 0, then waits. */
            if (!(flags & OBJECT_LOOP) && frame == 0) {
                goto done;      /* waiting: frame 0 and within the wait */
            }
            if (since >= step_ms) {
                frame = (frame + 1) % count;
                changed = 1;
            }
        } else if (flags & OBJECT_IDLE) {
            /* Waited long enough at frame 0: restart now and then. */
            if (game_rand() % SAN_MAX(rd_s32(o + OBJ_CHANCE), 1) == 1) {
                if (rd_s32(o + OBJ_RANDOM_COUNT) != 0) {
                    san_log("object %d: random resources not written yet\n", i);
                }
                frame++;
            }
            changed = 1;    /* the wait starts again, rolled or not */
        } else if (flags & OBJECT_RANDOM_STEP) {
            if (since >= wait_ms) {
                if (game_rand() % SAN_MAX(rd_s32(o + OBJ_CHANCE), 1) == 1) {
                    frame = (frame + 1) % count;
                }
                changed = 1;
            }
        } else if (flags & OBJECT_ONCE) {
            if (since >= step_ms) {
                frame++;
                if (frame >= count - 1) {
                    flags &= ~(u32)OBJECT_ONCE;
                    untrack(o);
                } else {
                    track_frame(o, frame);
                }
                changed = 1;
            }
        } else if (flags & (OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN)) {
            if (since >= step_ms) {
                if (flags & OBJECT_BOUNCE_UP) {
                    if (frame == count - 1) {
                        frame--;
                        flags = (flags & ~(u32)(OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN))
                                | OBJECT_BOUNCE_DOWN;
                    } else {
                        frame++;
                    }
                } else if (frame != 0) {
                    frame--;
                } else {
                    frame = 1;
                    flags = (flags & ~(u32)(OBJECT_BOUNCE_UP | OBJECT_BOUNCE_DOWN))
                            | OBJECT_BOUNCE_UP;
                }
                changed = 1;
            }
        } else if (flags & OBJECT_ONCE_BACK) {
            if (since >= step_ms) {
                frame--;
                if (frame <= 0) {
                    flags &= ~(u32)OBJECT_ONCE_BACK;
                    untrack(o);
                } else {
                    track_frame(o, frame);
                }
                changed = 1;
            }
        }
        if (changed) {
            wr_u32(o + OBJ_TICK, now);
        }
    done:
        /* Slowing down at the last frame, two frames a second at a time,
         * from at most 15, until it stops. */
        if ((flags & OBJECT_SLOW_DOWN) && frame == count - 1) {
            fps = fps > 15 ? 15 : SAN_MAX(fps - 2, 0);
            wr_s32(o + OBJ_FPS, fps);
            if (fps == 0) {
                flags &= 0xFFFEF1C7u;
            }
        }
        wr_s32(o + OBJ_FRAME, frame);
        wr_u32(o + OBJ_FLAGS, flags);
    }
}

/* sntrm.exe 0x40B5B0 Scene_updateScene, without the mouse, the ambient
 * sounds, the music, the camera and the scripts. */
void world_walk_start(void)
{
    u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS);

    wr_s32(p + ACTOR_LAST_UPDATE, (int)g_world.frames);
    if (status == ACTOR_STATUS_6 || status == ACTOR_STATUS_10) {
        /* Also plays sound 0x80120005. */
        actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    } else if (status != ACTOR_STATUS_DISABLED) {
        actor_update_status(g_world.player, ACTOR_STATUS_WALKING);
    }
}

void world_walk_stop(void)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

    g_world.last_idle_line = g_world.frames;
    g_world.steer = 0;
    if (status == ACTOR_STATUS_WALKING) {
        actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
        status = ACTOR_STATUS_ENABLED;
    }
    if (status == ACTOR_STATUS_12) {
        actor_update_status(g_world.player, ACTOR_STATUS_14);
    }
}

/* sntrm.exe 0x40D190 Scene_updateMouse: the direction from the player's
 * box to the point, in background pixels. Near the box's edges it keeps
 * the direction it has, so that it does not flicker. Not yet: the cursor
 * that shows the direction (Scene_updateCursor). */
static int pointer_direction(int mx, int my)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int dir = rd_s32(p + ACTOR_DIRECTION), x = rd_s32(p + ACTOR_X1), y = rd_s32(p + ACTOR_Y1);
    int x2 = rd_s32(p + ACTOR_X2), y2 = rd_s32(p + ACTOR_Y2);
    int l, t, r, b, d = -1;

    if (scene_world_u32(&g_world.file, WS_CHAPTER) != 2 || g_world.player != 10) {
        l = x + 20;
        t = y;
        r = x + 2 * x2;
        b = y + y2;
    } else {
        l = x + 50;
        t = y + 60;
        r = x + x2 + 10;
        b = y + y2 - 20;
    }
    if (mx < l) {
        if (my < t) {
            d = dir == 0 ? (l - mx > 10 ? 1 : -1) : dir == 2 ? (t - my > 10 ? 1 : -1) : 1;
        } else if (my > b) {
            d = dir == 2 ? (my - b > 10 ? 3 : -1) : dir == 4 ? (l - mx > 10 ? 3 : -1) : 3;
        } else {
            d = dir == 1 ? (my - t > 10 ? 2 : -1) : dir == 3 ? (b - my > 10 ? 2 : -1) : 2;
        }
    } else if (mx > r) {
        if (my < t) {
            d = dir == 0 ? (mx - r > 10 ? 7 : -1) : dir == 6 ? (t - my > 10 ? 7 : -1) : 7;
        } else if (my > b) {
            d = (dir == 4 && mx - r <= 10) || (dir == 6 && my - b <= 10) ? -1 : 5;
        } else {
            d = dir == 5 ? (b - my > 10 ? 6 : -1) : dir == 7 ? (my - t > 10 ? 6 : -1) : 6;
        }
    } else if (my < t) {
        d = dir == 1 ? (mx - l > 10 ? 0 : -1) : dir == 7 ? (r - mx > 10 ? 0 : -1) : 0;
    } else if (my > b) {
        d = dir == 3 ? (mx - l > 10 ? 4 : -1) : dir == 5 ? (r - mx > 10 ? 4 : -1) : 4;
    }
    return d;
}

static void steer(void)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);
    int dir = g_world.steer == 1 ? pointer_direction(g_world.steer_x, g_world.steer_y)
              : g_world.steer == 2 ? g_world.steer_dir : -1;

    if (dir >= 0 && (status == ACTOR_STATUS_WALKING || status == ACTOR_STATUS_12)) {
        actor_update_from_direction(g_world.player, dir);
    }
}

static void update_frame(void)
{
    int i, n = scene_actor_count(&g_world.file);

    steer();
    for (i = 0; i < n; i++) {
        actor_update(i);
    }
    update_objects();
    world_update_camera();
}

/* sntrm.exe 0x40DAE0 Scene_updateCoordinates. In WORLD_MOTION_FOLLOW the
 * camera keeps the player's top left inside the scroll rect
 * (WS_BOUNDING_RECT, in 640 x 480 screen pixels). The wider view moves
 * that rect to its centre and uses its own width at the edges. Not yet:
 * the scripted pans (motion 2 and 5). */
void world_update_camera(void)
{
    u8 *w = g_world.file.world;
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int view_w = g_screen.width, view_h = g_screen.height, pad = (view_w - 640) / 2;
    int x = world_camera_x(), y = world_camera_y(), k = rd_s32(w + WS_SCENE_RECT);
    int motion = rd_s32(w + WS_MOTION);

    if (motion == WORLD_MOTION_FOLLOW) {
        int px = rd_s32(p + ACTOR_X1) - x - pad, py = rd_s32(p + ACTOR_Y1) - y;
        int l = rd_s32(w + WS_BOUNDING_RECT), t = rd_s32(w + WS_BOUNDING_RECT + 4);
        int r = rd_s32(w + WS_BOUNDING_RECT + 8), b = rd_s32(w + WS_BOUNDING_RECT + 12);

        if (px < l) {
            x += px - l;
        } else if (px > r) {
            x += px - r;
        }
        if (py < t) {
            y += py - t;
        } else if (py > b) {
            y += py - b;
        }
        x = SAN_MIN(x, rd_s32(w + WS_WIDTH) - view_w);
        x = SAN_MAX(x, 0);
        y = SAN_MIN(y, rd_s32(w + WS_HEIGHT) - view_h);
        y = SAN_MAX(y, 0);
    } else if (motion == 2 || motion == 5) {
        static int said;

        if (!said) {
            said = 1;
            san_log("camera pans (motion %d) not written yet\n", motion);
        }
    }
    if (k >= 0 && k < 6) {
        const u8 *r = w + WS_SCENE_RECTS + 16 * k;

        x = SAN_MAX(x, rd_s32(r));
        y = SAN_MAX(y, rd_s32(r + 4));
        if (x + view_w - 1 > rd_s32(r + 8)) {
            x = rd_s32(r + 8) - (view_w - 1);
        }
        if (y + view_h - 1 > rd_s32(r + 12)) {
            y = rd_s32(r + 12) - (view_h - 1);
        }
    }
    /* A background narrower than the view is centred by world_draw. */
    world_set_camera(SAN_MAX(x, 0), SAN_MAX(y, 0));
}

void world_update(u32 tick)
{
    if (g_world.frames == 0 && g_world.next_frame == 0) {
        g_world.next_frame = tick;
    }
    /* At most a second of frames at once, after a pause. */
    if (tick - g_world.next_frame > 1000u && (s32)(tick - g_world.next_frame) > 0) {
        g_world.next_frame = tick - 1000u;
    }
    while ((s32)(tick - g_world.next_frame) >= 0) {
        g_world.tick = g_world.next_frame;
        update_frame();
        g_world.frames++;
        g_world.next_frame += WORLD_FRAME_MS;
    }
}

int world_in_scene_rect(int x, int y)
{
    int k = (int)scene_world_u32(&g_world.file, WS_SCENE_RECT);
    const u8 *r;

    if (k < 0 || k >= 6) {
        return 0;
    }
    r = g_world.file.world + WS_SCENE_RECTS + 16 * k;
    return x <= rd_s32(r + 8) && x >= rd_s32(r) && y >= rd_s32(r + 4) && y <= rd_s32(r + 12);
}

int world_find_action_area(int type, int x, int y)
{
    int i;

    if (type != 1 && type != 2) {
        return type - 2;
    }
    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly;
        int k, ok = 1;

        if (type == 1 && !(rd_u32(a + ACTION_FLAGS) & 1)) {
            continue;
        }
        /* Type 1 stops at the first empty flag; type 2 skips them. */
        for (k = 0; k < 10 && ok; k++) {
            s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

            if (flag == 0) {
                if (type == 1) {
                    break;
                }
                continue;
            }
            ok = flag > 0 ? game_flag_get(flag) : !game_flag_get(-flag);
        }
        poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
        if (ok && poly != NULL && polygon_contains(poly, x, y)) {
            return i;
        }
    }
    return -1;
}

int world_random_action_by_id(int id)
{
    int found[5], count = 0, i;

    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        if (rd_s32(scene_action(&g_world.file, i) + ACTION_ID) == id && count < 5) {
            found[count++] = i;
        }
    }
    return count != 0 ? found[game_rand() % count] : -1;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */

/* sntrm.exe 0x40AC60 Object_isOnScreen with 0x40AD10 Object_isVisible.
 * The original tests against a 640 x 480 view; here the view's size. */
static int object_on_screen(const u8 *o)
{
    int x = rd_s32(o + OBJ_X), y = rd_s32(o + OBJ_Y);
    int left = rd_s32(o + OBJ_RECT) + x, top = rd_s32(o + OBJ_RECT + 4) + y;
    int right = rd_s32(o + OBJ_RECT + 8) + x, bottom = rd_s32(o + OBJ_RECT + 12) + y;
    int cx = world_camera_x(), cy = world_camera_y();
    s32 flags[OBJECT_FLAG_COUNT];
    int i;

    for (i = 0; i < OBJECT_FLAG_COUNT; i++) {
        flags[i] = rd_s32(o + OBJ_GAME_FLAGS + 4 * i);
    }
    if (!(rd_u32(o + OBJ_FLAGS) & OBJECT_VISIBLE) || !game_flags_match(flags, OBJECT_FLAG_COUNT)) {
        return 0;
    }
    /* Utils_IntersectRect: a non empty intersection. */
    return SAN_MAX(left, cx) < SAN_MIN(right, cx + g_screen.width)
           && SAN_MAX(top, cy) < SAN_MIN(bottom, cy + g_screen.height);
}

/* View coordinates of background point (x, y): Object_adjustCoordinates
 * (0x40AC10) and Actor_adjustCoordinates (0x40A1B0). */
static int view_x(int x)
{
    return x - world_camera_x() + g_world.view_x;
}

static int view_y(int y)
{
    return y - world_camera_y() + g_world.view_y;
}

/* sntrm.exe 0x40E1A0 Object_draw */
static void draw_objects(void)
{
    int i, n = scene_object_count(&g_world.file);

    for (i = 0; i < n; i++) {
        const u8 *o = scene_object(&g_world.file, i);
        u32 flags = rd_u32(o + OBJ_FLAGS);
        int x, y, trans;

        if ((flags & OBJECT_MASKS_ACTORS) || (flags & OBJECT_HIDDEN) || !object_on_screen(o)) {
            continue;
        }
        x = view_x(rd_s32(o + OBJ_X));
        y = view_y(rd_s32(o + OBJ_Y));
        trans = rd_s32(o + OBJ_TRANSPARENCY);
        if (trans <= 0 || trans >= 4) {
            screen_queue_add(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                             (flags >> 11) & SCREEN_FLAG_MIRROR, trans - 3,
                             rd_s32(o + OBJ_PRIORITY));
        } else {
            /* Drawn at once, before the queue, as in the original. */
            screen_draw_crossfade(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                                  rd_u32(g_world.file.world + WS_BACKGROUND),
                                  world_camera_x() - g_world.view_x,
                                  world_camera_y() - g_world.view_y, 0, trans - 1);
        }
    }
}

/* sntrm.exe 0x40A140 Actor_getGraphicsFlags. The original never mirrors
 * one actor of the last chapter, matched by name; that waits for the
 * chapter code. */
static u32 actor_graphic_flags(const u8 *a)
{
    return rd_s32(a + ACTOR_DIRECTION) < 5 ? 0 : SCREEN_FLAG_MIRROR;
}

/* sntrm.exe 0x40E050 Actor_draw. The original clears the masked flag after
 * drawing; the scene update sets it again each frame. */
static void draw_actors(void)
{
    int i, n = scene_actor_count(&g_world.file);

    for (i = 0; i < n; i++) {
        u8 *a = scene_actor(&g_world.file, i);
        u32 flags = rd_u32(a + ACTOR_FLAGS);
        int frame = rd_s32(a + ACTOR_FRAME), count = rd_s32(a + ACTOR_FRAME_COUNT);
        int x, y;

        if (!(flags & ACTOR_VISIBLE)) {
            continue;
        }
        x = view_x(rd_s32(a + ACTOR_X1)) + rd_s32(a + ACTOR_X);
        y = view_y(rd_s32(a + ACTOR_Y1)) + rd_s32(a + ACTOR_Y);
        if (frame >= count) {
            frame = 2 * count - frame - 1;
        }
        if (flags & ACTOR_MASKED) {
            const u8 *o = scene_object(&g_world.file, rd_s32(a + ACTOR_MASK_OBJECT));

            screen_queue_add_masked(rd_u32(a + ACTOR_RESOURCE), frame, x, y,
                                    rd_u32(o + OBJ_RESOURCE), view_x(rd_s32(o + OBJ_X)),
                                    view_y(rd_s32(o + OBJ_Y)), actor_graphic_flags(a),
                                    rd_s32(a + ACTOR_PRIORITY));
            wr_u32(a + ACTOR_FLAGS, flags & ~(u32)ACTOR_MASKED);
        } else {
            screen_queue_add(rd_u32(a + ACTOR_RESOURCE), frame, x, y, actor_graphic_flags(a),
                             rd_s32(a + ACTOR_TRANSPARENCY), rd_s32(a + ACTOR_PRIORITY));
        }
    }
}

void world_draw(void)
{
    struct graphic_frame bg;
    int w, h;

    if (!graphic_frame(rd_u32(g_world.file.world + WS_BACKGROUND), 0, &bg)) {
        return;
    }
    /* A background smaller than the view (the last chapter is exactly
     * 640 x 480) is centred, with black or extension art around it. */
    g_world.view_x = bg.width < g_screen.width ? (g_screen.width - bg.width) / 2 : 0;
    g_world.view_y = bg.height < g_screen.height ? (g_screen.height - bg.height) / 2 : 0;
    w = SAN_MIN(bg.width, g_screen.width);
    h = SAN_MIN(bg.height, g_screen.height);
    screen_clear(0);
    screen_draw_frame_region(&bg, world_camera_x(), world_camera_y(), w, h, g_world.view_x,
                             g_world.view_y);
    screen_queue_clear();
    draw_objects();
    draw_actors();
    screen_queue_draw();
}

/* ------------------------------------------------------------------ */
/* Hit tests                                                           */

int world_action_at(int x, int y)
{
    return world_find_action_area(2, x, y);
}

void world_outline_action(int index, u8 colour)
{
    const u8 *poly = scene_polygon(&g_world.file,
                                   rd_s32(scene_action(&g_world.file, index) + ACTION_POLYGON));
    int n, i;

    if (poly == NULL) {
        return;
    }
    n = (int)(rd_u32(poly) & 0xFFFF);
    for (i = 0; i < n; i++) {
        int j = (i + 1) % n;

        screen_draw_line(view_x(rd_s32(poly + 4 + 8 * i)), view_y(rd_s32(poly + 8 + 8 * i)),
                         view_x(rd_s32(poly + 4 + 8 * j)), view_y(rd_s32(poly + 8 + 8 * j)),
                         colour);
    }
}
