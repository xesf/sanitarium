/*
 * viewer.c - the scene viewer (see viewer.h): enters a scene as the game
 * does, and lets you look around it until the game loop exists.
 *
 *   Click, tap                         use what is under the pointer; on the
 *                                      floor, walk there (double: run)
 *   Right button held                  walk towards the pointer
 *   Arrows, left stick, d-pad          walk that way
 *   E, Return, A; Q / R, L1 / R1; I, Y the hotspot in focus (focus.c)
 *   F2, Select                         wide <-> 4:3 with bars
 *   F11, Alt+Return, Cmd+Ctrl+F        full screen
 *   F12                                screenshot to the save folder
 *   F1, Select + Start                 the debug menu (--debug)
 *   Page Up / Page Down                previous / next scene (--debug)
 *   Escape, Start                      the menu (menu.c)
 *   F5 / F9                            quick save / quick load
 *
 * With --debug, the action area under the pointer is outlined. The
 * camera follows the player as in the game (the debug menu frees it).
 */

#include <stdio.h>
#include <string.h>

#include "actor.h"
#include "clip.h"
#include "cursor.h"
#include "debug.h"
#include "encounter.h"
#include "puzzles/puzzle.h"
#include "savegame.h"
#include "focus.h"
#include "game.h"
#include "hd.h"
#include "input.h"
#include "menu.h"
#include "movie.h"
#include "polygon.h"
#include "route.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "speech.h"
#include "text.h"
#include <stdlib.h>

#include "viewer.h"
#include "walk.h"
#include "walkthrough.h"
#include "world.h"

#define FRAME_MS 16
#define SCROLL_SPEED 12.0f   /* pixels a frame at full tilt */
#define EDGE 12              /* mouse scroll border, view pixels */
#define LABEL_FONT RESOURCE_ID(1, 0x20) /* a 256 frame font in pack 1 */
#define MOVIE_LOGO 0                    /* MOV000: the ASC logo */
#define MOVIE_OPENING 1                 /* MOV001: the opening cinematic */

struct viewer {
    float camera_x, camera_y;
    int label;      /* draw the scene number */
    int hover;      /* the action area under the pointer, or -1 */
    int steer;      /* walking by hand */
};

static int viewer_load(int scene)
{
    resource_id palette;

    route_cancel(0);
    if (!world_enter(scene)) {
        fprintf(stderr, "scene %d: SCN.%03d not found\n", scene, scene);
        return 0;
    }
    palette = rd_u32(g_world.file.world + WS_PALETTE);
    if (!screen_load_palette(palette)) {
        fprintf(stderr, "scene %d: resource %08X has no palette\n", scene, (unsigned)palette);
    }
    printf("scene %d (chapter %u): %d objects, %d actors, %d action areas\n", scene,
           (unsigned)rd_u32(g_world.file.world + WS_CHAPTER), scene_object_count(&g_world.file),
           scene_actor_count(&g_world.file), scene_action_count(&g_world.file));
    return 1;
}

/* A save file's game in place of this one (--load, the debug menu). */
static int viewer_load_save(int slot)
{
    route_cancel(0);
    if (!savegame_load(slot)) {
        fprintf(stderr, "save %d: cannot be loaded\n", slot);
        return 0;
    }
    if (!screen_load_palette(rd_u32(g_world.file.world + WS_PALETTE))) {
        fprintf(stderr, "save %d: the scene has no palette\n", slot);
    }
    printf("save %d: scene %d (chapter %u), frame %u, player %d\n", slot, g_world.scene,
           (unsigned)rd_u32(g_world.file.world + WS_CHAPTER), (unsigned)g_world.frames,
           g_world.player);
    return 1;
}

#define TITLE_SPINNER text_own(0x80120011u)   /* the progress bar's spinner */
#define TITLE_FONT text_own(0x80120012u)
#define TITLE_NAMES 0x80000713u     /* + chapter: "The Tower Cells" ... */

struct title {
    resource_id graphic;
    int frame, frames;
};

/* sntrm.exe 0x4119D0 SceneTitle_drawProgress */
static void title_progress(struct title *t, float done)
{
    screen_clear(0);
    screen_draw_opaque(t->graphic, 0, g_screen.origin_x, 0, 0);
    screen_draw_opaque(TITLE_SPINNER, t->frame, g_screen.origin_x - 290 + (int)(done * 580.0f), 0,
                       0);
    t->frame = t->frames > 0 ? (t->frame + 1) % t->frames : 0;
    text_load_font(TITLE_FONT);
    text_draw_centered(g_screen.origin_x + 320, 30, 24,
                       text_get(text_own(TITLE_NAMES + rd_u32(g_world.file.world + WS_CHAPTER))));
    screen_present();
    /* Not in the original: the view toggle works here too. */
    input_update();
    if (input_pressed(INPUT_TOGGLE_ASPECT)) {
        screen_cycle_view();
    }
}

static void title_touch(resource_id id)
{
    if (id != 0) {
        resource_try_get(id, NULL);
    }
}

/* sntrm.exe 0x410F10 SceneTitle_preload and 0x411940 SceneTitle_load:
 * the scene's title, faded in from black over 5 steps of 50 ms, its
 * bar moving as the scene's graphics are read. Here they are read in a
 * moment, so the title shows about as long as its fade. */
static void viewer_scene_title(void)
{
    static const u8 black[256 * 3];
    struct title t;
    resource_id palette = rd_u32(g_world.file.world + WS_TITLE_PALETTE);
    int objects = scene_object_count(&g_world.file), actors = scene_actor_count(&g_world.file);
    int total = objects + actors + 13, step = 0, i;

    t.graphic = rd_u32(g_world.file.world + WS_TITLE_GRAPHIC);
    if (!graphic_is_valid(t.graphic) || !graphic_is_valid(TITLE_SPINNER)) {
        return;
    }
    t.frame = 0;
    t.frames = graphic_frame_count(TITLE_SPINNER);
    screen_set_palette(black);
    title_progress(&t, 0.0f);
    screen_fade_to_palette(palette, 5, 50);
    while (screen_fade_running()) {
        title_progress(&t, 0.0f);
        platform_delay(FRAME_MS);
    }
    for (i = 0; i < 13; i++, step++) {
        title_touch(rd_u32(g_world.file.world + WS_BACKGROUND + 4 * i));
        title_progress(&t, (float)step / (float)total);
    }
    for (i = 0; i < objects; i++, step++) {
        title_touch(rd_u32(scene_object(&g_world.file, i) + OBJ_RESOURCE));
        title_progress(&t, (float)step / (float)total);
    }
    for (i = 0; i < actors; i++, step++) {
        title_touch(rd_u32(scene_actor(&g_world.file, i) + ACTOR_RESOURCE));
        title_progress(&t, (float)step / (float)total);
    }
    screen_load_palette(rd_u32(g_world.file.world + WS_PALETTE));
}

static void background_size(int *w, int *h)
{
    struct graphic_frame bg;

    *w = *h = 0;
    if (graphic_frame(rd_u32(g_world.file.world + WS_BACKGROUND), 0, &bg)) {
        *w = bg.width;
        *h = bg.height;
    }
}

static void viewer_clamp(struct viewer *v)
{
    int w, h;

    background_size(&w, &h);
    if (v->camera_x > w - g_screen.width) v->camera_x = (float)(w - g_screen.width);
    if (v->camera_y > h - g_screen.height) v->camera_y = (float)(h - g_screen.height);
    if (v->camera_x < 0) v->camera_x = 0;
    if (v->camera_y < 0) v->camera_y = 0;
    world_set_camera((int)v->camera_x, (int)v->camera_y);
}

/* Centres the view on the player when it is placed, else on the scene. */
static void viewer_center(struct viewer *v)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int w, h, x, y;

    background_size(&w, &h);
    x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
    if (x < 0 || y < 0 || x >= w || y >= h) {
        x = w / 2;
        y = h / 2;
    }
    v->camera_x = (float)(x - g_screen.width / 2);
    v->camera_y = (float)(y - g_screen.height / 2);
    viewer_clamp(v);
}

/* After a load: the camera the save had. */
static void viewer_keep_camera(struct viewer *v)
{
    v->camera_x = (float)world_camera_x();
    v->camera_y = (float)world_camera_y();
}

static void viewer_draw(const struct viewer *v)
{
    world_draw();
    if (v->hover >= 0 && g_debug.enabled) {
        world_outline_action(v->hover, 255);
    }
    if (!input_pointer_mode() && !g_debug.open && !g_world.encounter && puzzle_current() < 0) {
        focus_draw();
    }
    debug_draw();
    if (v->label) {
        char label[64];

        snprintf(label, sizeof(label), "Scene %d  %s", g_world.scene,
                 screen_aspect_name(g_screen.aspect));
        text_load_font(LABEL_FONT);
        text_set_position(8, 8);
        text_draw(label);
    }
}

static void viewer_step_scene(struct viewer *v, int step)
{
    int scene = g_world.scene;
    int tries;

    for (tries = 0; tries < SCENE_LAST - SCENE_FIRST + 1; tries++) {
        scene += step;
        if (scene > SCENE_LAST) scene = SCENE_FIRST;
        if (scene < SCENE_FIRST) scene = SCENE_LAST;
        if (viewer_load(scene)) {
            viewer_center(v);
            return;
        }
    }
}

/* What the scene asked for in its last frames: a new scene (opcode 0x2B,
 * sntrm.exe 0x41BAC0 Game_switchScene), quitting (0x50), or the fade in from black that
 * Scene_updateScreen (0x40B297) does when g_sceneFlag1 is set: the
 * palette from black over 100 steps of 10 ms, blocking in the original.
 * Returns 0 to quit. */
static void viewer_scene_speech(int scene);

static int viewer_follow_world(struct viewer *v, int headless)
{
    if (g_world.next_scene < 0) {
        return 0;
    }
    if (g_world.next_scene > 0) {
        int scene = g_world.next_scene;

        if (!viewer_load(scene)) {
            return 0;
        }
        if (!headless) {
            viewer_scene_title();
        }
        viewer_center(v);
        viewer_scene_speech(scene);
    }
    if (g_world.scene_flag1) {
        static const u8 black[256 * 3];

        g_world.scene_flag1 = 0;
        if (!headless) {
            screen_set_palette(black);
            screen_fade_to_palette(rd_u32(g_world.file.world + WS_PALETTE), 100, 10);
        }
    }
    return 1;
}

/* The action area a click would use, for its outline. */
static int viewer_hover(int px, int py)
{
    int type, hit = world_hit_test(px - g_world.view_x + world_camera_x(),
                                   py - g_world.view_y + world_camera_y(), &type);

    return type == WORLD_HIT_AREA ? hit : -1;
}

/* --hits: the action areas, objects and actors a click can use, with a
 * point inside each (an area's polygon centre may lie outside it). */
static void viewer_list_hits(void)
{
    int i, n = scene_action_count(&g_world.file);

    for (i = 0; i < n; i++) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));
        u32 type = rd_u32(a + ACTION_TYPE);

        if ((type & 0x17) && poly != NULL) {
            int k;

            printf("area %d: game flags", i);
            for (k = 0; k < 10; k++) {
                if (rd_s32(a + ACTION_GAME_FLAGS + 4 * k) != 0) {
                    printf(" %d", rd_s32(a + ACTION_GAME_FLAGS + 4 * k));
                }
            }
            printf(", id %d, flags %X, script %d, rect (%d, %d) - (%d, %d)\n",
                   rd_s32(a + ACTION_ID), (unsigned)type, rd_s32(a + ACTION_SCRIPT),
                   rd_s32(poly + POLYGON_RECT), rd_s32(poly + POLYGON_RECT + 4),
                   rd_s32(poly + POLYGON_RECT + 8), rd_s32(poly + POLYGON_RECT + 12));
        }
    }
    n = scene_object_count(&g_world.file);
    for (i = 0; i < n; i++) {
        const u8 *o = scene_object(&g_world.file, i);

        if (rd_u32(o + OBJ_ACTION_FLAGS) != 0) {
            int px = -1, py = -1;

            world_object_point(i, &px, &py);
            printf("object %d: id %d, flags %X, script %d, click at (%d, %d)%s\n", i,
                   rd_s32(o + OBJ_ID), (unsigned)rd_u32(o + OBJ_ACTION_FLAGS),
                   rd_s32(o + OBJ_SCRIPT), px, py,
                   rd_u32(o + OBJ_FLAGS) & OBJECT_VISIBLE ? "" : ", hidden");
        }
    }
    n = scene_actor_count(&g_world.file);
    for (i = 0; i < n; i++) {
        const u8 *a = scene_actor(&g_world.file, i);

        if (rd_u32(a + ACTOR_ACTION_FLAGS) != 0) {
            printf("actor %d: flags %X, script %d, feet (%d, %d)\n", i,
                   (unsigned)rd_u32(a + ACTOR_ACTION_FLAGS), rd_s32(a + ACTOR_SCRIPT),
                   rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2),
                   rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2));
        }
    }
}

/* A left click on a background point, as the original's left button.
 * Not in the original: where it finds nothing to use, on the floor or
 * off it, the player walks there by a route (route.c), or as near as
 * the floor he can reach goes. A click replaces a route under way. */
static void viewer_click(int x, int y, int walking)
{
    static const char *const kind[] = { "", "", "area", "object", "actor" };
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int status = rd_s32(p + ACTOR_STATUS), type, hit;
    int walk = !walking && rd_s32(p + ACTOR_FIELD_638) == 0 && !world_hit_player(x, y)
               && (status == ACTOR_STATUS_ENABLED || status == ACTOR_STATUS_IDLE
                   || (status == ACTOR_STATUS_WALKING_PATH && route_active()));

    route_cancel(1);
    hit = world_click(x, y, walking, &type);
    if (hit >= 0) {
        printf("click (%d, %d): %s %d\n", x, y, kind[type], hit);
    } else if (walk) {
        route_start(x, y);
    }
}

/* Not in the original: a double click or tap runs, until the walk or
 * the route it started ends. A click at `now` ms, at (x, y). */
static int s_run_latched;
static int s_tap_known, s_tap_x, s_tap_y;
static u32 s_tap_ms;

static void viewer_tap_time(u32 now, int x, int y)
{
    s_run_latched = s_tap_known && now - s_tap_ms < 350 && abs(x - s_tap_x) < 24 && abs(y - s_tap_y) < 24;
    s_tap_known = !s_run_latched;   /* a third click starts again */
    s_tap_ms = now;
    s_tap_x = x;
    s_tap_y = y;
}

/* Whether a run the double click latched goes on. */
static int viewer_run_latched(int held)
{
    int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

    if (s_run_latched && status != ACTOR_STATUS_WALKING && status != ACTOR_STATUS_WALKING_PATH
        && !held && !route_active()) {
        s_run_latched = 0;
    }
    return s_run_latched;
}

/* Walking by hand, as the original's right mouse button: held, the
 * player walks towards the pointer. The stick, d-pad or keys do the same
 * in one of the 8 directions; the original has no such control. */
static int s_steer_wait;    /* see viewer_steer */

static void viewer_steer(struct viewer *v, int blocked, int gated)
{
    const float dead = 0.38f;
    int sx = g_input.move_x > dead ? 1 : g_input.move_x < -dead ? -1 : 0;
    int sy = g_input.move_y > dead ? 1 : g_input.move_y < -dead ? -1 : 0;
    int dir = -1, k, held;

    for (k = 0; k < 8 && (sx != 0 || sy != 0) && !blocked; k++) {
        if (walk_delta[k][0] == sx && walk_delta[k][1] == sy) {
            dir = k;
        }
    }
    held = dir != -1 || (!blocked && input_pointer_mode() && input_down(INPUT_POINTER_SECONDARY));
    if (held || (!gated && (input_pressed(INPUT_CONFIRM) || input_pressed(INPUT_INVENTORY)
                            || input_pressed(INPUT_CANCEL)))) {
        route_cancel(0);    /* walking by hand, or acting, ends a tap's route */
    }
    /* An interaction of his own (Confirm, a click) while a direction is
     * held: the walk does not go on after it until that direction is let
     * go. Only scripts that take over by themselves walk him on. */
    if (!held) {
        s_steer_wait = 0;
    } else if (!gated && (input_pressed(INPUT_CONFIRM) || input_pressed(INPUT_POINTER_PRIMARY))) {
        s_steer_wait = 1;
    }
    if (gated) {
        /* The buttons do not reach the scene: a walk neither starts nor
         * stops (the original gets no button messages). A direction
         * still held walks on once they do, below. */
        if (!held && v->steer) {
            /* Released meanwhile: his free walk stops (only a free walk:
             * world_walk_stop leaves a script's walk alone), and no
             * steering is left behind to walk him on by himself. */
            world_walk_stop();
            v->steer = 0;
        }
        return;
    }
    if (held && !v->steer) {
        wr_s32(g_world.file.world + WS_MOTION, WORLD_MOTION_FOLLOW);
        world_walk_start();
    } else if (held && v->steer) {
        /* Still held after a script or an animation stopped the player:
         * once he is standing and his again (the cursor back), walk on. */
        int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

        if ((status == ACTOR_STATUS_ENABLED || status == ACTOR_STATUS_IDLE) && !cursor_hidden()
            && !g_world.busy && !s_steer_wait) {
            world_walk_start();
        }
    } else if (!held && (v->steer || (rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS)
                                          == ACTOR_STATUS_WALKING && !route_stepping()))) {
        /* Also a free walk nothing holds any more: one released while a
         * script had the player. Not a tap's route stepping into the
         * stairs (route.c). */
        world_walk_stop();
    }
    v->steer = held;
    if (dir != -1) {
        g_world.steer = 2;
        g_world.steer_dir = dir;
    } else if (held) {
        g_world.steer = 1;
        g_world.steer_x = g_input.pointer_x - g_world.view_x + world_camera_x();
        g_world.steer_y = g_input.pointer_y - g_world.view_y + world_camera_y();
    }
}

/* The free camera of the debug menu: WASD, the right stick and (when
 * asked) the pointer at an edge. Walking brings back the follow camera. */
static void viewer_camera(struct viewer *v)
{
    float dx = 0.0f, dy = 0.0f;

    if (g_debug.camera == DEBUG_CAMERA_FREE && !g_debug.open) {
        dx = 2.0f * g_input.look_x;
        dy = 2.0f * g_input.look_y;
        if (g_debug.edge_scroll && input_pointer_mode() && g_input.pointer_inside) {
            if (g_input.pointer_x < EDGE) dx -= 1.0f;
            if (g_input.pointer_x >= g_screen.width - EDGE) dx += 1.0f;
            if (g_input.pointer_y < EDGE) dy -= 1.0f;
            if (g_input.pointer_y >= g_screen.height - EDGE) dy += 1.0f;
        }
    }
    if (dx != 0.0f || dy != 0.0f) {
        wr_s32(g_world.file.world + WS_MOTION, 0);
        v->camera_x += dx * SCROLL_SPEED;
        v->camera_y += dy * SCROLL_SPEED;
    } else {
        v->camera_x = (float)world_camera_x();
        v->camera_y = (float)world_camera_y();
    }
}

/* sntrm.exe 0x436EA0 WinMain's window procedure and 0x40F5A0
 * Scene_handleEvent: the mouse buttons reach the scene only while the
 * cursor shows or g_flag1 is set; and while g_flag2 is set (a script's
 * line that a click may cut, opcodes 0x40 .. 0x42 and 0x63), a left or
 * right button only stops the line (Scene_stopSpeech). The pad's
 * Confirm, Skip and Cancel count as buttons here. Returns 1 when the
 * scene's buttons are dropped this frame. */
static int viewer_gate(void)
{
    int pressed = input_pressed(INPUT_POINTER_PRIMARY) || input_pressed(INPUT_POINTER_SECONDARY)
                  || input_pressed(INPUT_CONFIRM) || input_pressed(INPUT_SKIP)
                  || input_pressed(INPUT_CANCEL);

    if (script_line_cut()) {
        if (pressed) {
            speech_stop();
        }
        return 1;
    }
    return !game_takes_clicks();
}

/* Scene_event_key's keys 0x70 .. 0x7B (F1 .. F12, Scene_speak): the
 * Remark action picks one of them (our F keys do other things), as the
 * Enhanced release's Random Remark. Keys are not gated by the cursor. */
static void viewer_remark(void)
{
    if (!input_pressed(INPUT_REMARK) || g_world.encounter || puzzle_current() >= 0) {
        return;
    }
    if (speech_remark(0x70 + game_rand() % 12)) {
        wr_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_LAST_UPDATE, (int)g_world.frames);
        printf("frame %u: a remark (%s)\n", (unsigned)g_world.frames,
               speech_sound() != 0 ? "playing" : "silent");
    }
}

static void viewer_update(struct viewer *v)
{
    int menu = debug_update(), blocked = menu, gated = 0;

    /* Run: held (Shift, R2), or a double click or tap, which lasts until
     * the walk it started ends. */
    if (input_pointer_mode() && input_pressed(INPUT_POINTER_PRIMARY)) {
        viewer_tap_time(platform_ticks(), g_input.pointer_x, g_input.pointer_y);
    }
    g_world.run = !menu && (input_down(INPUT_RUN) || viewer_run_latched(input_down(INPUT_POINTER_PRIMARY)));
    viewer_camera(v);
    if (puzzle_current() >= 0) {
        if (!menu) {
            puzzle_input(input_pointer_mode() && g_input.pointer_inside
                             ? g_input.pointer_x - g_screen.origin_x : -1,
                         g_input.pointer_y);
        }
        blocked = 1;
    } else if (g_world.encounter) {
        if (!menu) {
            encounter_input(input_pointer_mode() && g_input.pointer_inside
                                ? g_input.pointer_x - g_screen.origin_x : -1,
                            g_input.pointer_y);
        }
        blocked = 1;
    } else if (!menu && (gated = viewer_gate()) != 0) {
        focus_hold();
    } else if (!menu && !input_pointer_mode()) {
        blocked = focus_update();
    } else if (input_pointer_mode()) {
        focus_reset();
        /* A touch screen's Back button (iOS): what the right click does,
         * as focus_update's Cancel. */
        if (!menu && input_pressed(INPUT_CANCEL)) {
            if (world_inventory_open()) {
                world_toggle_inventory();
            } else if (rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_FIELD_638) != 0) {
                world_drop_item();
            }
        }
    }
    viewer_steer(v, blocked, gated);
    if (!menu) {
        viewer_remark();
    }
    if (!menu && !gated && !g_world.encounter && puzzle_current() < 0 && input_pointer_mode()
        && g_input.pointer_inside
        && input_pressed(INPUT_POINTER_PRIMARY)) {
        viewer_click(g_input.pointer_x - g_world.view_x + world_camera_x(),
                     g_input.pointer_y - g_world.view_y + world_camera_y(), v->steer != 0);
    }
    if (!menu) {
        route_update();
    }

    if (g_debug.enabled && !menu) {
        if (input_pressed(INPUT_PAGE_NEXT)) viewer_step_scene(v, 1);
        if (input_pressed(INPUT_PAGE_PREV)) viewer_step_scene(v, -1);
    }
    if (input_pressed(INPUT_TOGGLE_ASPECT)) {
        /* Keep the centre of the view where it was. */
        float cx = v->camera_x + g_screen.width / 2.0f;

        screen_cycle_view();
        v->camera_x = cx - g_screen.width / 2.0f;
        printf("view %s%s (%d x %d)\n", screen_aspect_name(g_screen.aspect), hd_enabled() ? " HD" : "",
               g_screen.width, g_screen.height);
    }
    if (input_pressed(INPUT_TOGGLE_FULLSCREEN)) {
        platform_video_toggle_fullscreen();
    }
    if (input_pressed(INPUT_SCREENSHOT)) {
        char path[1200];

        snprintf(path, sizeof(path), "%s/scene%03d-%u.ppm", platform_save_dir(), g_world.scene,
                 (unsigned)platform_ticks());
        if (screen_write_ppm(path)) {
            printf("screenshot: %s\n", path);
        }
    }
    viewer_clamp(v);
    v->hover = -1;
    if (input_pointer_mode()) {
        g_world.pointer_x = g_world.pointer_y = -1;
        g_world.item_focus = -1;
    }
    if (input_pointer_mode() && g_input.pointer_inside) {
        g_world.pointer_x = g_input.pointer_x - g_world.view_x + world_camera_x();
        g_world.pointer_y = g_input.pointer_y - g_world.view_y + world_camera_y();
        v->hover = viewer_hover(g_input.pointer_x, g_input.pointer_y);
        world_update_cursor(g_world.pointer_x, g_world.pointer_y, v->steer != 0);
    }
}

int viewer_action_from_name(const char *name)
{
    static const struct {
        const char *name;
        int action;
    } names[] = {
        { "confirm", INPUT_CONFIRM }, { "cancel", INPUT_CANCEL }, { "inventory", INPUT_INVENTORY },
        { "next", INPUT_NEXT_TARGET }, { "prev", INPUT_PREV_TARGET }, { "up", INPUT_UP },
        { "down", INPUT_DOWN }, { "left", INPUT_LEFT }, { "right", INPUT_RIGHT },
        { "hotspots", INPUT_SHOW_HOTSPOTS }, { "menu", INPUT_MENU }, { "erase", INPUT_ERASE },
        { "skip", INPUT_SKIP }, { "quicksave", INPUT_QUICK_SAVE }, { "quickload", INPUT_QUICK_LOAD },
        { "remark", INPUT_REMARK },
    };
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(names); i++) {
        if (strcmp(names[i].name, name) == 0) {
            return names[i].action;
        }
    }
    return -1;
}

/* --shot: the actions pressed in the frame that ends at t. */
static void shot_input(const struct viewer_options *opt, u32 t)
{
    int k;

    /* A press lasts one frame: released on the next. */
    g_input.released = g_input.down;
    g_input.pressed = g_input.down = 0;
    for (k = 0; k < opt->presses; k++) {
        if (t - FRAME_MS < (u32)opt->press_ms[k] && t >= (u32)opt->press_ms[k]) {
            g_input.pressed |= 1u << opt->press_action[k];
            g_input.down |= 1u << opt->press_action[k];
            printf("frame %u: action %d pressed\n", (unsigned)g_world.frames, opt->press_action[k]);
        } else if (t >= (u32)opt->press_ms[k] && t <= (u32)opt->press_end_ms[k]) {
            g_input.down |= 1u << opt->press_action[k];     /* held */
        }
    }
    /* The directions held walk, as the arrow keys do. */
    g_input.move_x = (float)(input_down(INPUT_RIGHT) - input_down(INPUT_LEFT));
    g_input.move_y = (float)(input_down(INPUT_DOWN) - input_down(INPUT_UP));
}

/* sntrm.exe 0x40FE20 Scene_event_key's Escape, and Start: a line of
 * speech stops first; else the menu opens, unless the cursor is hidden
 * (a cut scene). Escape is also Cancel: it opens the menu only when
 * there is nothing to put away (the inventory, a held item). */
static int viewer_wants_menu(void)
{
    const u8 *p = scene_actor(&g_world.file, g_world.player);

    if (walkthrough_autoplay_cancel()) {
        return 0;   /* Cancel stops a debug autoplay in the window first */
    }
    if (!input_pressed(INPUT_MENU) || g_debug.open || g_world.encounter || puzzle_current() >= 0) {
        return 0;
    }
    if (input_pressed(INPUT_CANCEL)
        && (world_inventory_open() || rd_s32(p + ACTOR_FIELD_638) != 0)) {
        return 0;
    }
    if (speech_stop()) {
        return 0;
    }
    return !cursor_hidden();
}

/* Game_playIntro's line, after the opening movie: nothing moves until
 * it ends (the original waits in a loop); Skip ends it. */
static int s_intro_voice;
static resource_id s_intro_sound;   /* the line waited for */
static u32 s_intro_start;   /* the wait's clock when the line began */

/* Not in the original, which shows no text over black. Its text is in
 * res.000 all the same: 0x80000441 .. 0x80000443, between text groups 9
 * and 10 of Speech_playScene, used by nothing; the Enhanced release
 * shows them. They start at 0, 5.2 and 7.0 s, set by ear: the line's
 * quiet spots (6.2 and 9.0 s) came late. */
static const struct {
    u32 ms;
    resource_id text;
} s_intro_captions[] = {
    { 0, 0x80000441u },      /* "Move yer asses! ..." */
    { 5200, 0x80000442u },   /* "Hey, what about this one?" */
    { 7000, 0x80000443u }    /* "Aaa, leave him. ..." */
};

/* Two of those texts are not what the voice says: the Enhanced release
 * rewords them in its res.000, and so do we when the text read is the
 * original English one (other releases and languages keep theirs). */
static const struct {
    const char *original, *fixed;
} s_intro_fixes[] = {
    { "Move yer asses!  Come on!  That generator is going to blow any minute!",
      "Move yer asses!  Come on!  That generator got hotter . . . the fire's gonna spread!" },
    { "Aaa, leave him.  That's the bastard who stole some nurse's car.",
      "Aaa, leave him.  That's the bastard who stole my car." }
};

/* The caption of the line at `ms` into it. */
static void viewer_intro_caption(u32 ms)
{
    const char *text = NULL;
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_intro_captions); i++) {
        if (ms >= s_intro_captions[i].ms) {
            text = text_get(s_intro_captions[i].text);
        }
    }
    for (i = 0; text != NULL && i < SAN_ARRAY_SIZE(s_intro_fixes); i++) {
        if (strcmp(text, s_intro_fixes[i].original) == 0) {
            text = s_intro_fixes[i].fixed;
        }
    }
    movie_caption(text);
}

static int viewer_intro_wait(u32 now)
{
    if (!s_intro_voice) {
        return 0;
    }
    if (s_intro_voice == 1) {
        s_intro_start = now;
        s_intro_voice = 2;
    }
    sound_clock(now);   /* the sounds' time, without output */
    if (!sound_is_playing(s_intro_sound) || input_pressed(INPUT_SKIP)) {
        sound_stop(s_intro_sound);
        s_intro_voice = 0;
        printf("%s ends\n", s_intro_sound == SOUND_INTRO_VOICE ? "new game: the opening line"
                                                                 : "the scene's opening line");
        return 0;
    }
    screen_clear(0);
    if (s_intro_sound == SOUND_INTRO_VOICE) {
        viewer_intro_caption(now - s_intro_start);
    } else {
        speech_draw(0);     /* not in the original: its subtitle */
    }
    return 1;
}

/* sntrm.exe 0x40E750 Scene_playIntroSpeech, at the end of Scene_load:
 * scenes 7, 9 and 11 open with a line over black, waited for (the
 * original waits in a loop, its palette black; Skip ends it here, and
 * its subtitle shows). Only on a scene change: a --scene start or a
 * load goes straight in. */
static void viewer_scene_speech(int scene)
{
    int offset = scene == 7 ? 3 : scene == 9 ? 6 : scene == 11 ? 7 : -1;

    if (offset < 0) {
        return;
    }
    s_intro_sound = speech_play_scene(4, offset);
    s_intro_voice = s_intro_sound != 0;
    printf("scene %d: its opening line\n", scene);
}

/* sntrm.exe 0x415830 Game_restart, 0x41B970 Game_startGame (mode 0,
 * from scene 5 as Game_parseCommandLineStartWorld, 0x40F2F0, gives) and 0x41B630
 * Game_playIntro: the opening movie, the scene's music, game flags 4
 * and 12, and a line spoken over black. Returns 0 when the window was
 * closed, -1 when the scene is missing. */
static int viewer_new_game(struct viewer *v, int headless)
{
    sound_play_music(0, 0);
    savegame_new_game();
    if (!viewer_load(SCENE_FIRST)) {
        return -1;
    }
    if (!headless) {
        viewer_scene_title();
    }
    viewer_center(v);
    cursor_hide();
    if (headless) {
        printf("new game: movie %d (not played in a shot)\n", MOVIE_OPENING);
    } else if (!movie_play(MOVIE_OPENING)) {
        return 0;
    }
    world_play_music();
    screen_clear(0);
    game_flag_set(GAME_FLAG_4);
    game_flag_set(GAME_FLAG_12);
    sound_play(SOUND_INTRO_VOICE, 0, g_sound_voice_volume, 0);
    s_intro_sound = SOUND_INTRO_VOICE;
    s_intro_voice = 1;
    cursor_show();
    return 1;
}

/* sntrm.exe 0x41A500 Menu_eventHandler's first WM_ASYLUM_INIT: the logo
 * movie, then a new game when there is no save, else the menu. Returns 0
 * to quit. */
static int viewer_start(struct viewer *v, int headless)
{
    if (headless) {
        printf("start: movie %d (not played in a shot)\n", MOVIE_LOGO);
    } else if (!movie_play(MOVIE_LOGO)) {
        return 0;
    }
    if (!savegame_any()) {
        return viewer_new_game(v, headless) > 0;
    }
    menu_open(0);
    return 1;
}

/* What the menu asked for. Returns 0 to quit. */
static int viewer_menu_request(struct viewer *v, enum menu_request r, int arg, int headless)
{
    switch (r) {
    case MENU_NEW:
        printf("menu: new game\n");
        return viewer_new_game(v, headless) > 0;
    case MENU_LOAD:
        printf("menu: load %d\n", arg);
        if (viewer_load_save(arg)) {
            if (!headless) {
                viewer_scene_title();
            }
            menu_close();
            viewer_keep_camera(v);
        } else {
            menu_load_failed();
        }
        return 1;
    case MENU_RESUME:
        printf("menu: back to the game\n");
        world_resume();
        return 1;
    case MENU_EXIT:
        printf("menu: quit\n");
        return 0;
    case MENU_PLAY_MOVIE:
        printf("menu: movie %d\n", arg);
        if (!headless && !movie_play(arg)) {
            return 0;
        }
        menu_after_movie();
        return 1;
    default:
        return 1;
    }
}

int viewer_walkthrough_scene(int chapter)
{
    int scene = walkthrough_chapter_scene(chapter);

    if (scene != 0) {
        return scene;
    }
    for (scene = SCENE_FIRST; scene <= SCENE_LAST; scene++) {
        if (walkthrough_chapter_of_scene(scene) == chapter) {
            return scene;
        }
    }
    return SCENE_FIRST;
}

int viewer_run(const struct viewer_options *opt)
{
    struct viewer v = { 0 };
    u32 started, paused = 0;
    int again_script = -1;  /* --script-again */
    int walkthrough_result = 0;     /* --walkthrough: 1 passed, -1 failed */

    /* sntrm.exe 0x40F430 Game_init: the sound, the puzzles' table, an
     * empty script queue (world_enter). Heard only in the window; a
     * --shot keeps the sounds' timing. */
    sound_init(opt->shot == NULL && !opt->mute);
    puzzle_reset();     /* Game_reset's table: a new game */
    v.label = opt->label;
    v.hover = -1;
    if (opt->walkthrough == 1 && opt->load_slot < 0) {
        /* Chapter 1 starts as a new game does (the movie only in the
         * window). */
        g_script_headless = opt->shot != NULL;
        if (viewer_new_game(&v, opt->shot != NULL) <= 0) {
            return 1;
        }
    } else if (!opt->flow) {
        /* Straight into a scene or a save, as a game already started. */
        if (opt->load_slot >= 0 ? !viewer_load_save(opt->load_slot) : !viewer_load(opt->scene)) {
            return 1;
        }
        if (opt->load_slot >= 0) {
            viewer_keep_camera(&v);
        } else {
            viewer_center(&v);
        }
        if (opt->camera_x >= 0) v.camera_x = (float)opt->camera_x;
        if (opt->camera_y >= 0) v.camera_y = (float)opt->camera_y;
        viewer_clamp(&v);
        if (opt->camera_x >= 0 || opt->camera_y >= 0) {
            wr_s32(g_world.file.world + WS_MOTION, 0);
        }
        if (opt->menu > -2) {
            menu_open(1);
            menu_open_screen((enum menu_screen)opt->menu);
        }
    }

    if (opt->shot != NULL && opt->title) {
        struct title t = { 0, 0, 0 };

        /* The scene's title halfway through its load. */
        t.graphic = rd_u32(g_world.file.world + WS_TITLE_GRAPHIC);
        t.frames = graphic_frame_count(TITLE_SPINNER);
        screen_load_palette(rd_u32(g_world.file.world + WS_TITLE_PALETTE));
        title_progress(&t, 0.5f);
        return screen_write_ppm(opt->shot) ? 0 : 1;
    }
    if (opt->shot != NULL && opt->movie >= 0) {
        int ok = movie_shot(opt->movie, opt->time_ms);

        if (ok && !screen_write_ppm(opt->shot)) {
            fprintf(stderr, "cannot write %s\n", opt->shot);
            ok = 0;
        }
        world_leave();
        sound_shutdown();
        return ok ? 0 : 1;
    }
    if (opt->shot != NULL) {
        u32 t;

        g_script_headless = 1;
        if (opt->flow && !viewer_start(&v, 1)) {
            return 1;
        }
        if (g_world.file.world != NULL) {
            int k;

            for (k = 0; k < 8; k++) {
                if (opt->flags[k] > 0) {
                    game_flag_set(opt->flags[k]);
                }
                if (opt->items[0] != 0) {   /* --items: the player's items */
                    wr_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_REACTIONS + 4 * k,
                           opt->items[k]);
                }
            }
        }
        if (opt->place_x >= 0) {
            actor_set_position(g_world.player, opt->place_x, opt->place_y, 8, 0);
        }
        if (opt->save_slot >= 0 && opt->save_ms <= 0) {
            printf("save %d before the first frame: %s\n", opt->save_slot,
                   savegame_save(opt->save_slot, "Shot") ? "written" : "failed");
            ((struct viewer_options *)opt)->save_slot = -1;
        }
        if (g_world.file.world != NULL) {
            world_update(0);    /* the first frame sets each actor's area */
        }
        if (opt->walk_x >= 0) {
            const u8 *p = scene_actor(&g_world.file, g_world.player);

            printf("player in area %d, target in area %d\n", rd_s32(p + ACTOR_AREA),
                   world_find_action_area(1, opt->walk_x, opt->walk_y));
            printf("walk to (%d, %d): %s\n", opt->walk_x, opt->walk_y,
                   actor_walk_to(g_world.player, opt->walk_x, opt->walk_y, 0) ? "path found"
                                                                             : "no way");
        }
        if (opt->direct) {
            g_input.last_device = INPUT_DEVICE_PAD;
        }
        if (opt->steer >= 0) {
            world_walk_start();
            g_world.steer = 2;
            g_world.steer_dir = opt->steer & 7;
        }
        /* Run the scene for --time ms at 60 frames a second. */
        for (t = FRAME_MS; t <= (u32)opt->time_ms; t += FRAME_MS) {
            shot_input(opt, t);
            if (menu_active()) {
                int arg;
                enum menu_request r = menu_frame(t, &arg);

                paused += FRAME_MS;
                if (r != MENU_STAY && !viewer_menu_request(&v, r, arg, 1)) {
                    break;
                }
                /* The last chapter's last step waits for the end credits. */
                if (walkthrough_result == 0 && walkthrough_autoplay_active()
                    && (walkthrough_result = walkthrough_autoplay_frame()) != 0) {
                    break;
                }
                continue;
            }
            if (viewer_intro_wait(t)) {
                paused += FRAME_MS;
                continue;
            }
            if (opt->direct && viewer_wants_menu()) {
                printf("frame %u: the menu opens\n", (unsigned)g_world.frames);
                menu_open(1);
                paused += FRAME_MS;
                continue;
            }
            g_world.run = opt->run || viewer_run_latched(0);
            if (opt->walkthrough > 0 && t >= (u32)opt->walkthrough_ms && walkthrough_result == 0) {
                if (!walkthrough_autoplay_active()) {
                    if (!walkthrough_autoplay_start(opt->walkthrough)) {
                        walkthrough_result = -1;
                        break;
                    }
                }
                walkthrough_result = walkthrough_autoplay_frame();
                if (walkthrough_result != 0) {
                    break;
                }
            }
            if (opt->encounter[0] >= 0 && t - FRAME_MS < (u32)opt->encounter_ms
                && t >= (u32)opt->encounter_ms) {
                encounter_run(opt->encounter[0], opt->encounter[1], opt->encounter[2],
                              opt->encounter[3], 0);
            }
            if (opt->direct) {
                world_draw();   /* the camera and view the focus works in */
                if (puzzle_current() >= 0) {
                    puzzle_input(-1, -1);
                } else if (g_world.encounter) {
                    encounter_input(-1, -1);
                } else {
                    static struct viewer walker;    /* only its steer is used */
                    int gated = viewer_gate();

                    if (gated) {
                        focus_hold();
                        if (g_input.pressed) {
                            printf("frame %u: buttons dropped (%s)\n", (unsigned)g_world.frames,
                                   script_line_cut() ? "the line stops"
                                                                       : "the cursor is hidden");
                        }
                    }
                    viewer_steer(&walker, gated ? 0 : focus_update(), gated);
                    viewer_remark();
                }
            }
            route_update();
            world_update(t - paused);
            if (g_world.show_menu) {
                g_world.show_menu = 0;
                printf("frame %u: the menu (the end of the game)\n", (unsigned)g_world.frames);
                menu_show();
            }
            if (opt->save_slot >= 0 && t >= (u32)opt->save_ms) {
                printf("frame %u: save %d %s\n", (unsigned)g_world.frames, opt->save_slot,
                       savegame_save(opt->save_slot, "Shot") ? "written" : "failed");
                ((struct viewer_options *)opt)->save_slot = -1;
            }
            if (opt->script >= 0 && g_world.scene == opt->scene
                && (opt->script_ms > 0 ? t >= (u32)opt->script_ms : script_in_queue(1) == 0)) {
                if (opt->field_638 >= 0) {
                    wr_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_FIELD_638,
                           opt->field_638);
                }
                script_queue(opt->script, g_world.player);
                g_scripts.entries[g_scripts.last].line = opt->script_line;
                again_script = opt->script;
                ((struct viewer_options *)opt)->script = -1;
            }
            if (again_script >= 0 && opt->script_again_ms > 0 && t >= (u32)opt->script_again_ms) {
                printf("frame %u: script %d again\n", (unsigned)g_world.frames, again_script);
                script_queue(again_script, g_world.player);
                g_scripts.entries[g_scripts.last].line = opt->script_line;
                again_script = -1;
            }
            {
                int k;

                for (k = 0; k < opt->clicks; k++) {
                    if (t - FRAME_MS < (u32)opt->click_ms[k] && t >= (u32)opt->click_ms[k]) {
                        int status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);

                        if (status == ACTOR_STATUS_ENABLED && world_hit_test(opt->click_x[k], opt->click_y[k], &status) < 0) {
                            /* For the routes' tests: what the game's own walk finds. */
                            printf("frame %u: the game's walk to (%d, %d): %s\n", (unsigned)g_world.frames,
                                   opt->click_x[k], opt->click_y[k],
                                   walk_find_path(g_world.player, opt->click_x[k], opt->click_y[k]) ? "a path" : "no way");
                            walk_path_set(g_world.player, 0, 0);
                        }
                        viewer_tap_time(t, opt->click_x[k], opt->click_y[k]);
                        viewer_click(opt->click_x[k], opt->click_y[k], 0);
                        if (s_run_latched) {
                            printf("frame %u: a double click: run\n", (unsigned)g_world.frames);
                        }
                    }
                }
            }
            if (g_world.next_scene != 0) {
                printf("frame %u: the script asks for scene %d\n", (unsigned)g_world.frames,
                       g_world.next_scene);
                if (!viewer_follow_world(&v, 1)) {
                    break;
                }
            }
        }
        if (opt->walkthrough > 0) {
            if (walkthrough_result == 0) {
                printf("walkthrough: chapter %d stopped by --time at frame %u\n", opt->walkthrough,
                       (unsigned)g_world.frames);
            }
            printf("walkthrough: chapter %d %s, scene %d\n", opt->walkthrough,
                   walkthrough_result > 0 ? "PASS" : "FAIL", g_world.scene);
            if (walkthrough_result <= 0) {
                walkthrough_result = -1;
            }
        }
        printf("after %u ms: %s, scene %d\n", (unsigned)opt->time_ms,
               menu_active() ? "the menu" : s_intro_voice ? "an opening line" : "the game", g_world.scene);
        if (menu_active() || s_intro_voice || g_world.file.world == NULL) {
            /* The menu, or the opening line's wait, drew its last frame. */
            if (!screen_write_ppm(opt->shot)) {
                fprintf(stderr, "cannot write %s\n", opt->shot);
                return 1;
            }
            world_leave();
            sound_shutdown();
            return 0;
        }
        if (opt->camera_check) {
            world_camera_check();
        }
        if (opt->hits) {
            viewer_list_hits();
        }
        world_draw();   /* sets the view offsets the hit test needs */
        if (opt->walk_x >= 0 || opt->steer >= 0 || opt->clicks > 0 || opt->presses > 0) {
            const u8 *p = scene_actor(&g_world.file, g_world.player);

            printf("player at (%d, %d), status %d, holding %d, after %u frames\n",
                   rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2),
                   rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2), rd_s32(p + ACTOR_STATUS),
                   rd_s32(p + ACTOR_FIELD_638), (unsigned)g_world.frames);
            if (opt->direct) {
                int type, f = focus_current(&type);

                printf("focus %d (type %d)\n", f, type);
            }
        }
        if (opt->cursor_x >= 0) {
            g_world.pointer_x = opt->cursor_x - g_world.view_x + world_camera_x();
            g_world.pointer_y = opt->cursor_y - g_world.view_y + world_camera_y();
            v.hover = viewer_hover(opt->cursor_x, opt->cursor_y);
            printf("action area at the cursor: %d\n", v.hover);
        }
        if (opt->direct) {
            g_input.last_device = INPUT_DEVICE_PAD;     /* the focus shows */
        }
        viewer_draw(&v);
        if (opt->cursor_x >= 0) {
            cursor_draw(opt->cursor_x, opt->cursor_y);
        }
        if (!screen_write_ppm(opt->shot)) {
            fprintf(stderr, "cannot write %s\n", opt->shot);
            return 1;
        }
        world_leave();
        sound_shutdown();
        return walkthrough_result < 0 ? 1 : 0;
    }

    if (!platform_video_init("Sanitarium", g_screen.out_width, g_screen.height)) {
        san_fatal("Unable to open the window");
    }
    input_init();
    if (opt->movie >= 0 && !movie_play(opt->movie)) {
        platform_video_shutdown();
        world_leave();
        sound_shutdown();
        return 0;
    }
    if (opt->flow && !viewer_start(&v, 0)) {
        platform_video_shutdown();
        world_leave();
        sound_shutdown();
        return 0;
    }
    started = platform_ticks();
    for (;;) {
        u32 start = platform_ticks();
        u32 spent;

        input_update();
        if (input_down(INPUT_QUIT)) {
            break;
        }
        /* The opening line's wait runs on real time: the world's clock
         * (less `paused`) stands still while it waits. */
        if (menu_active() || viewer_intro_wait(start - started)) {
            /* The world waits: its clock does not run. */
            u32 before = start;

            clip_update();
            if (menu_active()) {
                int arg;
                enum menu_request r = menu_frame(start, &arg);

                if (r != MENU_STAY && !viewer_menu_request(&v, r, arg, 0)) {
                    break;
                }
                if (menu_shows_cursor() && input_pointer_mode() && g_input.pointer_inside) {
                    cursor_draw(g_input.pointer_x, g_input.pointer_y);
                }
            }
            /* The intro's wait drew its black screen and caption. */
            screen_present();
            spent = platform_ticks() - start;
            if (spent < FRAME_MS) {
                platform_delay(FRAME_MS - spent);
            }
            paused += platform_ticks() - before;
            continue;
        }
        if (viewer_wants_menu()) {
            menu_open(1);
            continue;
        }
        if (input_pressed(INPUT_QUICK_SAVE)) {
            printf("quick save: %s\n", savegame_quick_save() ? "written" : "not now");
        }
        if (input_pressed(INPUT_QUICK_LOAD)) {
            g_savegame_load_request = SAVEGAME_QUICK;
        }
        if (opt->walkthrough > 0 && start - started >= (u32)opt->walkthrough_ms
            && walkthrough_result == 0) {
            if (!walkthrough_autoplay_active() && !walkthrough_autoplay_start(opt->walkthrough)) {
                walkthrough_result = -1;
            } else {
                walkthrough_result = walkthrough_autoplay_frame();
            }
        }
        viewer_update(&v);
        if (debug_run_frame()) {
            world_update(platform_ticks() - started - paused);
        }
        if (g_savegame_load_request >= 0) {
            int slot = g_savegame_load_request;

            g_savegame_load_request = -1;
            if (viewer_load_save(slot)) {
                viewer_keep_camera(&v);
            }
        }
        if (!viewer_follow_world(&v, 0)) {
            break;
        }
        if (g_world.show_menu) {
            g_world.show_menu = 0;
            menu_show();
            continue;
        }
        viewer_draw(&v);
        if (input_pointer_mode() && g_input.pointer_inside) {
            cursor_draw(g_input.pointer_x, g_input.pointer_y);
        }
        screen_present();

        spent = platform_ticks() - start;
        if (spent < FRAME_MS) {
            platform_delay(FRAME_MS - spent);
        }
    }
    platform_video_shutdown();
    world_leave();
    sound_shutdown();
    return 0;
}
