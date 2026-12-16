/*
 * viewer.c - the scene background viewer (see viewer.h).
 *
 *   Arrows, WASD, left stick, d-pad   scroll
 *   Mouse at the window's edge         scroll
 *   Right stick                        scroll faster
 *   Page Up / Page Down, L1 / R1       previous / next scene
 *   F2, Select                         4:3, 16:10, 16:9
 *   F11, Alt+Return, Cmd+Ctrl+F        full screen
 *   F12                                screenshot to the save folder
 *   Escape, Start, B                   quit
 */

#include <stdio.h>

#include "cursor.h"
#include "input.h"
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

        screen_set_aspect((enum screen_aspect)((g_screen.aspect + 1) % SCREEN_ASPECT_COUNT));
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
    if (opt->shot != NULL) {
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

    if (!platform_video_init("Sanitarium", g_screen.width, g_screen.height)) {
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
