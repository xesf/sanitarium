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
    screen_queue_clear();

    /* The player: the rect first, then visible and standing, then the
     * position, in that order. The original also sets the scene's scroll
     * rect from the player's size here; the camera code will. */
    player = scene_actor(&g_world.file, g_world.player);
    wr_s32(player + ACTOR_RECT + 12, rd_s32(player + ACTOR_Y2));
    wr_s32(player + ACTOR_RECT + 8, 2 * rd_s32(player + ACTOR_X2));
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
                    san_log("object %d: random resources not written yet", i);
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

void world_update(u32 tick)
{
    g_world.tick = tick;
    update_objects();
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
    int i;

    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
        s32 flags[10];
        int k;

        for (k = 0; k < 10; k++) {
            flags[k] = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);
        }
        if (poly != NULL && game_flags_match(flags, 10) && polygon_contains(poly, x, y)) {
            return i;
        }
    }
    return -1;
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
