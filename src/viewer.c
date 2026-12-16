/*
 * viewer.c - the scene background viewer (see viewer.h).
 *
 *   Arrows, WASD, left stick, d-pad   scroll
 *   Mouse at the window's edge         scroll
 *   Right stick                        scroll faster
 *   Page Up / Page Down, L1 / R1       previous / next scene
 *   F2, Select                         wide <-> 4:3 with bars
 *   F11, Alt+Return, Cmd+Ctrl+F        full screen
 *   F12                                screenshot to the save folder
 *   Escape, Start, B                   quit
 */

#include <stdio.h>

#include "cursor.h"
#include "game.h"
#include "input.h"
#include "polygon.h"
#include "scene.h"
#include "screen.h"
#include "text.h"
#include "viewer.h"

#define FRAME_MS 16
#define SCROLL_SPEED 12.0f   /* pixels a frame at full tilt */
#define EDGE 12              /* mouse scroll border, frame pixels */
#define LABEL_FONT RESOURCE_ID(1, 0x20) /* a 256 frame font in pack 1 */

struct viewer {
    int scene;
    struct scene_file file;
    resource_id background;
    struct graphic_frame frame;
    float camera_x, camera_y;
    int label;      /* draw the scene number */
    int objects;    /* draw the objects */
    int hover;      /* the action area under the pointer, or -1 */
};

static int viewer_load(struct viewer *v, int scene)
{
    struct scene_file file;
    resource_id palette;

    if (!scene_file_load(scene, &file)) {
        fprintf(stderr, "scene %d: SCN.%03d not found\n", scene, scene);
        return 0;
    }
    if (v->file.world != NULL) {
        resource_release_pack((int)RESOURCE_PACK(v->background));
        scene_file_free(&v->file);
    }
    v->file = file;
    v->scene = scene;
    v->background = scene_world_u32(&file, WS_BACKGROUND);
    cursor_set(scene_world_u32(&file, WS_CURSORS), 0, 0x7FFF, -1, CURSOR_ANIM_LOOP);
    {
        resource_id tables[3];
        int i;

        for (i = 0; i < 3; i++) {
            tables[i] = scene_world_u32(&file, WS_SHADE_TABLES + 4 * i);
        }
        screen_setup_trans_tables(3, tables);
    }
    palette = scene_world_u32(&file, WS_PALETTE);
    if (!screen_load_palette(palette)) {
        fprintf(stderr, "scene %d: resource %08X has no palette\n", scene, (unsigned)palette);
    }
    if (!graphic_frame(v->background, 0, &v->frame)) {
        san_fatal("Scene %d: the background %08X has no frame", scene, (unsigned)v->background);
    }
    printf("scene %d (chapter %u): background %08X %d x %d, palette %08X\n", scene,
           (unsigned)scene_world_u32(&file, WS_CHAPTER), (unsigned)v->background, v->frame.width,
           v->frame.height, (unsigned)palette);
    return 1;
}

static void viewer_clamp(struct viewer *v)
{
    float max_x = (float)(v->frame.width - g_screen.width);
    float max_y = (float)(v->frame.height - g_screen.height);

    if (v->camera_x > max_x) v->camera_x = max_x;
    if (v->camera_y > max_y) v->camera_y = max_y;
    if (v->camera_x < 0) v->camera_x = 0;
    if (v->camera_y < 0) v->camera_y = 0;
}

/* sntrm.exe 0x40AC60 Object_isOnScreen. The original tests the object
 * against a 640 x 480 view; here the view is the whole frame. */
static int object_on_screen(const struct viewer *v, const u8 *o)
{
    int x = rd_s32(o + OBJ_X), y = rd_s32(o + OBJ_Y);
    int left = rd_s32(o + OBJ_RECT) + x, top = rd_s32(o + OBJ_RECT + 4) + y;
    int right = rd_s32(o + OBJ_RECT + 8) + x, bottom = rd_s32(o + OBJ_RECT + 12) + y;
    int view_x = (int)v->camera_x, view_y = (int)v->camera_y;
    s32 flags[OBJECT_FLAG_COUNT];
    int i;

    for (i = 0; i < OBJECT_FLAG_COUNT; i++) {
        flags[i] = rd_s32(o + OBJ_GAME_FLAGS + 4 * i);
    }
    if (!(rd_u32(o + OBJ_FLAGS) & OBJECT_VISIBLE) || !game_flags_match(flags, OBJECT_FLAG_COUNT)) {
        return 0;
    }
    /* Utils_IntersectRect: a non empty intersection. */
    return SAN_MAX(left, view_x) < SAN_MIN(right, view_x + g_screen.width)
           && SAN_MAX(top, view_y) < SAN_MIN(bottom, view_y + g_screen.height);
}

/* sntrm.exe 0x40E1A0 Object_draw, with the scene's objects in their
 * initial state. Positions are relative to the view, which is placed at
 * (ox, oy) on the screen. */
static void viewer_draw_objects(const struct viewer *v, int ox, int oy)
{
    int i, n = scene_object_count(&v->file);

    for (i = 0; i < n; i++) {
        const u8 *o = scene_object(&v->file, i);
        u32 flags = rd_u32(o + OBJ_FLAGS);
        int x, y, trans;

        if ((flags & OBJECT_MASKS_ACTORS) || (flags & OBJECT_HIDDEN) || !object_on_screen(v, o)) {
            continue;
        }
        /* Object_adjustCoordinates (0x40AC10) */
        x = rd_s32(o + OBJ_X) - (int)v->camera_x + ox;
        y = rd_s32(o + OBJ_Y) - (int)v->camera_y + oy;
        trans = rd_s32(o + OBJ_TRANSPARENCY);
        if (trans <= 0 || trans >= 4) {
            screen_queue_add(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                             (flags >> 11) & SCREEN_FLAG_MIRROR, trans - 3,
                             rd_s32(o + OBJ_PRIORITY));
        } else {
            /* Drawn at once, before the queue, as in the original. */
            screen_draw_crossfade(rd_u32(o + OBJ_RESOURCE), rd_s32(o + OBJ_FRAME), x, y,
                                  v->background, (int)v->camera_x - ox, (int)v->camera_y - oy,
                                  0, trans - 1);
        }
    }
}

/* The last action area whose polygon holds (x, y) in background pixels,
 * and whose flags match, as Scene_findActionArea type 2 searches; -1. */
static int viewer_action_at(const struct viewer *v, int x, int y)
{
    int i;

    for (i = scene_action_count(&v->file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&v->file, i);
        const u8 *poly = scene_polygon(&v->file, rd_s32(a + ACTION_POLYGON));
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

static void viewer_outline(const struct viewer *v, int action, int ox, int oy)
{
    const u8 *poly = scene_polygon(&v->file, rd_s32(scene_action(&v->file, action) + ACTION_POLYGON));
    int n = (int)(rd_u32(poly) & 0xFFFF), i;
    int cx = (int)v->camera_x - ox, cy = (int)v->camera_y - oy;

    for (i = 0; i < n; i++) {
        int j = (i + 1) % n;

        screen_draw_line(rd_s32(poly + 4 + 8 * i) - cx, rd_s32(poly + 8 + 8 * i) - cy,
                         rd_s32(poly + 4 + 8 * j) - cx, rd_s32(poly + 8 + 8 * j) - cy, 255);
    }
}

/* sntrm.exe 0x40A140 Actor_getGraphicsFlags. The original never mirrors
 * one actor of the last chapter, matched by name; that waits for the
 * chapter code. */
static u32 actor_graphic_flags(const u8 *a)
{
    return rd_s32(a + ACTOR_DIRECTION) < 5 ? 0 : SCREEN_FLAG_MIRROR;
}

/* sntrm.exe 0x40E050 Actor_draw, with the actors in their initial state.
 * The masked path clears the masked flag after drawing in the original;
 * the scene update sets it again each frame. */
static void viewer_draw_actors(const struct viewer *v, int ox, int oy)
{
    int i, n = scene_actor_count(&v->file);

    for (i = 0; i < n; i++) {
        const u8 *a = scene_actor(&v->file, i);
        u32 flags = rd_u32(a + ACTOR_FLAGS);
        int frame = rd_s32(a + ACTOR_FRAME), count = rd_s32(a + ACTOR_FRAME_COUNT);
        int x, y;

        if (!(flags & ACTOR_VISIBLE)) {
            continue;
        }
        /* Actor_adjustCoordinates (0x40A1B0) plus the drawing offset */
        x = rd_s32(a + ACTOR_X1) - (int)v->camera_x + ox + rd_s32(a + ACTOR_X);
        y = rd_s32(a + ACTOR_Y1) - (int)v->camera_y + oy + rd_s32(a + ACTOR_Y);
        if (frame >= count) {
            frame = 2 * count - frame - 1;
        }
        if (flags & ACTOR_MASKED) {
            const u8 *o = scene_object(&v->file, rd_s32(a + ACTOR_MASK_OBJECT));

            screen_queue_add_masked(rd_u32(a + ACTOR_RESOURCE), frame, x, y,
                                    rd_u32(o + OBJ_RESOURCE),
                                    rd_s32(o + OBJ_X) - (int)v->camera_x + ox,
                                    rd_s32(o + OBJ_Y) - (int)v->camera_y + oy,
                                    actor_graphic_flags(a), rd_s32(a + ACTOR_PRIORITY));
        } else {
            screen_queue_add(rd_u32(a + ACTOR_RESOURCE), frame, x, y, actor_graphic_flags(a),
                             rd_s32(a + ACTOR_TRANSPARENCY), rd_s32(a + ACTOR_PRIORITY));
        }
    }
}

static void viewer_draw(const struct viewer *v)
{
    /* A background smaller than the frame (the last chapter is exactly
     * 640 x 480) is centred, with black on the sides until extension art
     * exists for it. */
    int x = v->frame.width < g_screen.width ? (g_screen.width - v->frame.width) / 2 : 0;
    int y = v->frame.height < g_screen.height ? (g_screen.height - v->frame.height) / 2 : 0;

    screen_clear(0);
    screen_draw_frame_region(&v->frame, (int)v->camera_x, (int)v->camera_y, g_screen.width,
                             g_screen.height, x, y);
    if (v->objects) {
        screen_queue_clear();
        viewer_draw_objects(v, x, y);
        viewer_draw_actors(v, x, y);
        screen_queue_draw();
    }
    if (v->hover >= 0) {
        viewer_outline(v, v->hover, x, y);
    }
    if (v->label) {
        char label[64];

        snprintf(label, sizeof(label), "Scene %d  %s", v->scene, screen_aspect_name(g_screen.aspect));
        text_load_font(LABEL_FONT);
        text_set_position(8, 8);
        text_draw(label);
    }
}

static void viewer_center(struct viewer *v)
{
    v->camera_x = (float)(v->frame.width - g_screen.width) / 2;
    v->camera_y = (float)(v->frame.height - g_screen.height) / 2;
    viewer_clamp(v);
}

static void viewer_step_scene(struct viewer *v, int step)
{
    int scene = v->scene;
    int tries;

    for (tries = 0; tries < SCENE_LAST - SCENE_FIRST + 1; tries++) {
        scene += step;
        if (scene > SCENE_LAST) scene = SCENE_FIRST;
        if (scene < SCENE_FIRST) scene = SCENE_LAST;
        if (viewer_load(v, scene)) {
            viewer_center(v);
            return;
        }
    }
}

static void viewer_update(struct viewer *v)
{
    float dx = g_input.move_x + 2.0f * g_input.look_x;
    float dy = g_input.move_y + 2.0f * g_input.look_y;

    if (input_pointer_mode() && g_input.pointer_inside) {
        if (g_input.pointer_x < EDGE) dx -= 1.0f;
        if (g_input.pointer_x >= g_screen.width - EDGE) dx += 1.0f;
        if (g_input.pointer_y < EDGE) dy -= 1.0f;
        if (g_input.pointer_y >= g_screen.height - EDGE) dy += 1.0f;
    }
    v->camera_x += dx * SCROLL_SPEED;
    v->camera_y += dy * SCROLL_SPEED;

    if (input_pressed(INPUT_PAGE_NEXT)) viewer_step_scene(v, 1);
    if (input_pressed(INPUT_PAGE_PREV)) viewer_step_scene(v, -1);
    if (input_pressed(INPUT_TOGGLE_ASPECT)) {
        /* Keep the centre of the view where it was. */
        float cx = v->camera_x + g_screen.width / 2.0f;

        screen_toggle_aspect();
        v->camera_x = cx - g_screen.width / 2.0f;
        printf("aspect %s (%d x %d)\n", screen_aspect_name(g_screen.aspect), g_screen.width,
               g_screen.height);
    }
    if (input_pressed(INPUT_TOGGLE_FULLSCREEN)) {
        platform_video_toggle_fullscreen();
    }
    if (input_pressed(INPUT_SCREENSHOT)) {
        char path[1200];

        snprintf(path, sizeof(path), "%s/scene%03d-%u.ppm", platform_save_dir(), v->scene,
                 (unsigned)platform_ticks());
        if (screen_write_ppm(path)) {
            printf("screenshot: %s\n", path);
        }
    }
    viewer_clamp(v);
    v->hover = -1;
    if (input_pointer_mode() && g_input.pointer_inside) {
        v->hover = viewer_action_at(v, g_input.pointer_x + (int)v->camera_x,
                                    g_input.pointer_y + (int)v->camera_y);
    }
}

int viewer_run(const struct viewer_options *opt)
{
    struct viewer v = { 0 };

    if (!viewer_load(&v, opt->scene)) {
        return 1;
    }
    viewer_center(&v);
    if (opt->camera_x >= 0) v.camera_x = (float)opt->camera_x;
    if (opt->camera_y >= 0) v.camera_y = (float)opt->camera_y;
    viewer_clamp(&v);

    v.label = opt->label;
    v.objects = !opt->no_objects;
    v.hover = -1;
    if (opt->shot != NULL) {
        if (opt->cursor_x >= 0) {
            v.hover = viewer_action_at(&v, opt->cursor_x + (int)v.camera_x,
                                       opt->cursor_y + (int)v.camera_y);
            printf("action area at the cursor: %d\n", v.hover);
        }
        viewer_draw(&v);
        if (opt->cursor_x >= 0) {
            cursor_show();
            cursor_draw(opt->cursor_x, opt->cursor_y);
        }
        if (!screen_write_ppm(opt->shot)) {
            fprintf(stderr, "cannot write %s\n", opt->shot);
            return 1;
        }
        scene_file_free(&v.file);
        return 0;
    }

    if (!platform_video_init("Sanitarium", g_screen.out_width, g_screen.height)) {
        san_fatal("Unable to open the window");
    }
    input_init();
    cursor_show();
    for (;;) {
        u32 start = platform_ticks();
        u32 spent;

        input_update();
        if (input_down(INPUT_QUIT) || input_pressed(INPUT_MENU) || input_pressed(INPUT_CANCEL)) {
            break;
        }
        viewer_update(&v);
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
    scene_file_free(&v.file);
    return 0;
}
