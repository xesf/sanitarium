/*
 * debug.c - the debug menu and overlays (see debug.h).
 */

#include <stdio.h>
#include <string.h>

#include "debug.h"
#include "encounter.h"
#include "game.h"
#include "savegame.h"
#include "graphic.h"
#include "input.h"
#include "movie.h"
#include "platform.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "text.h"
#include "walkthrough.h"
#include "world.h"

#define MENU_FONT RESOURCE_ID(1, 0x20)  /* the viewer's label font */
#define FONT_COLOURS RESOURCE_ID(1, 0x11)       /* the menu's palette */
#define LINE_H 16

struct debug_state g_debug = { 0, 0, 0, DEBUG_CAMERA_FOLLOW, 0, 0, 0, 0, 0, 0, 0,
                               SCENE_FIRST, 1, 0, 0, 0, 0.0f };

enum {
    L_CAMERA, L_EDGES, L_AREAS, L_ACTORS, L_HOTSPOTS, L_FPS, L_PAUSE, L_STEP, L_SCENE,
    L_FLAG, L_SCRIPT, L_TRACE, L_SOUND, L_MOVIE_VIEW, L_MOVIE, L_ENCOUNTER, L_VIEW, L_SAVE,
    L_LOAD, L_AUTOPLAY, L_WALKTHROUGH, L_COUNT
};

/* The save slot the save and load lines use: 25, the quick save's, at
 * first. */
static int s_slot = SAVEGAME_QUICK;

static const char *const s_views[4] = { "original", "lines", "fit", "fill" };

int debug_overlays(const char *list)
{
    char word[32];
    const char *p = list;

    while (*p != '\0') {
        size_t n = strcspn(p, ",");

        if (n >= sizeof(word)) {
            return 0;
        }
        memcpy(word, p, n);
        word[n] = '\0';
        if (strcmp(word, "areas") == 0) g_debug.show_areas = 1;
        else if (strcmp(word, "actors") == 0) g_debug.show_actors = 1;
        else if (strcmp(word, "hotspots") == 0) g_debug.show_hotspots = 1;
        else if (strcmp(word, "fps") == 0) g_debug.show_fps = 1;
        else return 0;
        p += n;
        if (*p == ',') p++;
    }
    return 1;
}

/* The palette entry nearest an RGB colour (the scene's palette varies). */
static u8 colour(int r, int g, int b)
{
    int i, best = 0, best_d = 1 << 30;

    for (i = 1; i < 256; i++) {
        int dr = g_screen.palette[3 * i] - r, dg = g_screen.palette[3 * i + 1] - g;
        int db = g_screen.palette[3 * i + 2] - b, d = dr * dr + dg * dg + db * db;

        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return (u8)best;
}

static int wrap(int v, int lo, int hi)
{
    return v < lo ? hi : v > hi ? lo : v;
}

static void change(int line, int by)
{
    int step = by < 0 ? -1 : 1;

    switch (line) {
    case L_CAMERA:
        g_debug.camera = g_debug.camera == DEBUG_CAMERA_FREE ? DEBUG_CAMERA_FOLLOW : DEBUG_CAMERA_FREE;
        if (g_debug.camera == DEBUG_CAMERA_FOLLOW) {
            wr_s32(g_world.file.world + WS_MOTION, WORLD_MOTION_FOLLOW);
        }
        break;
    case L_EDGES: g_debug.edge_scroll ^= 1; break;
    case L_AREAS: g_debug.show_areas ^= 1; break;
    case L_ACTORS: g_debug.show_actors ^= 1; break;
    case L_HOTSPOTS: g_debug.show_hotspots ^= 1; break;
    case L_FPS: g_debug.show_fps ^= 1; break;
    case L_PAUSE: g_debug.paused ^= 1; break;
    case L_SCENE: g_debug.scene = wrap(g_debug.scene + step, SCENE_FIRST, SCENE_LAST); break;
    case L_FLAG: g_debug.flag = SAN_CLAMP(g_debug.flag + by, 1, GAME_FLAG_COUNT - 1); break;
    case L_SCRIPT:
        g_debug.script = SAN_CLAMP(g_debug.script + by, 0, SAN_MAX((int)g_world.file.script_count - 1, 0));
        break;
    case L_TRACE: g_script_trace = g_script_trace > 0 ? 0 : 1; break;
    case L_SOUND: g_sound_muted ^= 1; break;
    case L_MOVIE_VIEW: g_movie_view = (enum movie_view)wrap((int)g_movie_view + step, 0, 3); break;
    case L_MOVIE: g_debug.movie = SAN_CLAMP(g_debug.movie + by, 0, 999); break;
    case L_ENCOUNTER: g_debug.encounter = SAN_CLAMP(g_debug.encounter + by, 0, 79); break;
    case L_VIEW: screen_toggle_aspect(); break;
    case L_SAVE:
    case L_LOAD: s_slot = wrap(s_slot + step, 0, SAVEGAME_QUICK); break;
    default: break;
    }
}

static void run(int line)
{
    switch (line) {
    case L_STEP:
        g_debug.paused = 1;
        g_debug.step++;
        break;
    case L_SCENE:
        g_world.next_scene = g_debug.scene;
        g_debug.open = 0;
        break;
    case L_FLAG:
        if (game_flag_get(g_debug.flag)) {
            game_flag_clear(g_debug.flag);
        } else {
            game_flag_set(g_debug.flag);
        }
        break;
    case L_SCRIPT:
        script_queue(g_debug.script, g_world.player);
        g_debug.open = 0;
        break;
    case L_ENCOUNTER:
        if (!g_world.encounter) {
            encounter_run(g_debug.encounter, 0, 0, 0, 0);
        }
        g_debug.open = 0;
        break;
    case L_SAVE:
        if (savegame_save(s_slot, s_slot == SAVEGAME_QUICK ? "Quick save" : "Debug save")) {
            g_debug.open = 0;
        }
        break;
    case L_WALKTHROUGH:
        walkthrough_panel_open(1);
        g_debug.open = 0;
        break;
    case L_AUTOPLAY:
        walkthrough_autoplay_toggle();
        g_debug.open = 0;
        break;
    case L_LOAD:
        if (savegame_info(s_slot, NULL, NULL)) {
            g_savegame_load_request = s_slot;
            g_debug.open = 0;
        }
        break;
    case L_MOVIE:
        if (!movie_play(g_debug.movie)) {
            g_world.next_scene = -1;
        }
        screen_load_palette(world_scene_palette());
        break;
    default:
        change(line, 1);
        break;
    }
}

/* The scene line starts at the scene shown. */
static void follow_scene(void)
{
    static int last = -1;

    if (g_world.scene != last) {
        last = g_world.scene;
        g_debug.scene = g_world.scene;
    }
}

int debug_update(void)
{
    if (g_debug.enabled) {
        follow_scene();
        if (input_pressed(INPUT_DEBUG)) {
            g_debug.open ^= 1;
            return 1;
        }
    }
    /* The checklist is a player's guide: it opens without --debug too. */
    if (input_pressed(INPUT_WALKTHROUGH)) {
        walkthrough_panel_open(!g_walkthrough_panel);
        g_debug.open = 0;
        return 1;
    }
    if (walkthrough_panel_update()) {
        return 1;
    }
    if (!g_debug.enabled || !g_debug.open) {
        /* An autoplay the menu started runs while the menu is shut. */
        walkthrough_autoplay_menu_frame();
        return 0;
    }
    if (input_pressed(INPUT_CANCEL) || input_pressed(INPUT_MENU)) {
        g_debug.open = 0;
        return 1;
    }
    if (input_pressed(INPUT_UP)) g_debug.line = wrap(g_debug.line - 1, 0, L_COUNT - 1);
    if (input_pressed(INPUT_DOWN)) g_debug.line = wrap(g_debug.line + 1, 0, L_COUNT - 1);
    if (input_pressed(INPUT_LEFT)) change(g_debug.line, -1);
    if (input_pressed(INPUT_RIGHT)) change(g_debug.line, 1);
    if (input_pressed(INPUT_PREV_TARGET)) change(g_debug.line, -10);
    if (input_pressed(INPUT_NEXT_TARGET)) change(g_debug.line, 10);
    if (input_pressed(INPUT_PAGE_PREV)) change(g_debug.line, -100);
    if (input_pressed(INPUT_PAGE_NEXT)) change(g_debug.line, 100);
    if (input_pressed(INPUT_CONFIRM)) run(g_debug.line);
    return 1;
}

int debug_run_frame(void)
{
    if (!g_debug.paused) {
        return 1;
    }
    if (g_debug.step > 0) {
        g_debug.step--;
        return 1;
    }
    return 0;
}

static const char *on(int v)
{
    return v ? "on" : "off";
}

static void line_text(int line, char *s, size_t size)
{
    switch (line) {
    case L_CAMERA:
        snprintf(s, size, "Camera: %s", g_debug.camera == DEBUG_CAMERA_FREE ? "free (WASD, right stick)" : "follow");
        break;
    case L_EDGES: snprintf(s, size, "Free camera at the edges: %s", on(g_debug.edge_scroll)); break;
    case L_AREAS: snprintf(s, size, "Action areas: %s", on(g_debug.show_areas)); break;
    case L_ACTORS: snprintf(s, size, "Actors: %s", on(g_debug.show_actors)); break;
    case L_HOTSPOTS: snprintf(s, size, "Hotspots: %s", on(g_debug.show_hotspots)); break;
    case L_FPS: snprintf(s, size, "Frame rate: %s", on(g_debug.show_fps)); break;
    case L_PAUSE: snprintf(s, size, "Pause: %s", on(g_debug.paused)); break;
    case L_STEP: snprintf(s, size, "Step one frame (frame %u)", (unsigned)g_world.frames); break;
    case L_SCENE: snprintf(s, size, "Go to scene %d", g_debug.scene); break;
    case L_FLAG:
        snprintf(s, size, "Game flag %d: %s", g_debug.flag, on(game_flag_get(g_debug.flag)));
        break;
    case L_SCRIPT: snprintf(s, size, "Run script %d", g_debug.script); break;
    case L_TRACE: snprintf(s, size, "Trace scripts: %s", on(g_script_trace > 0)); break;
    case L_SOUND: snprintf(s, size, "Sound: %s", g_sound_muted ? "muted" : "on"); break;
    case L_MOVIE_VIEW: snprintf(s, size, "Movie view: %s", s_views[g_movie_view & 3]); break;
    case L_MOVIE: snprintf(s, size, "Play movie %d", g_debug.movie); break;
    case L_ENCOUNTER: snprintf(s, size, "Run encounter %d", g_debug.encounter); break;
    case L_VIEW: snprintf(s, size, "View: %s", screen_aspect_name(g_screen.aspect)); break;
    case L_SAVE:
        snprintf(s, size, "Save to slot %d%s", s_slot, s_slot == SAVEGAME_QUICK ? " (quick)" : "");
        break;
    case L_LOAD: {
        char name[SAVEGAME_NAME_SIZE];
        int chapter;

        if (savegame_info(s_slot, &chapter, name)) {
            snprintf(s, size, "Load slot %d: chapter %d, %s", s_slot, chapter, name);
        } else {
            snprintf(s, size, "Load slot %d: empty", s_slot);
        }
        break;
    }
    case L_WALKTHROUGH: snprintf(s, size, "Walkthrough checklist (F3, Select + Y)"); break;
    case L_AUTOPLAY:
        if (walkthrough_autoplay_active()) {
            snprintf(s, size, "Stop autoplay (or Cancel)");
        } else {
            snprintf(s, size, "Autoplay this chapter (%d)", walkthrough_chapter_of_scene(g_world.scene));
        }
        break;
    default: s[0] = '\0'; break;
    }
}

static void cross(int x, int y, int r, u8 c)
{
    screen_draw_line(x - r, y, x + r, y, c);
    screen_draw_line(x, y - r, x, y + r, c);
}

static int vx(int x)
{
    return x - world_camera_x() + g_world.view_x;
}

static int vy(int y)
{
    return y - world_camera_y() + g_world.view_y;
}

static void draw_overlays(void)
{
    int i, n;

    if (g_debug.show_areas) {
        u8 walk = colour(0, 200, 0), hot = colour(255, 220, 0), other = colour(120, 120, 160);

        n = scene_action_count(&g_world.file);
        for (i = 0; i < n; i++) {
            const u8 *a = scene_action(&g_world.file, i);

            world_outline_action(i, (rd_u32(a + ACTION_TYPE) & 0x17) ? hot
                                    : (rd_u32(a + ACTION_FLAGS) & 1) ? walk : other);
        }
    }
    if (g_debug.show_actors) {
        u8 c = colour(255, 0, 255);

        n = scene_actor_count(&g_world.file);
        for (i = 0; i < n; i++) {
            int l, t, r, b;

            if (world_actor_box(i, &l, &t, &r, &b)) {
                const u8 *a = scene_actor(&g_world.file, i);

                screen_draw_line(vx(l), vy(t), vx(r), vy(t), c);
                screen_draw_line(vx(r), vy(t), vx(r), vy(b), c);
                screen_draw_line(vx(r), vy(b), vx(l), vy(b), c);
                screen_draw_line(vx(l), vy(b), vx(l), vy(t), c);
                cross(vx(rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2)),
                      vy(rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2)), 4, c);
            }
        }
    }
    if (g_debug.show_hotspots) {
        struct world_hotspot h[128];
        u8 c = colour(0, 255, 255);

        n = world_hotspots(h, 128);
        for (i = 0; i < n; i++) {
            cross(vx(h[i].x), vy(h[i].y), 5, c);
        }
    }
    if (g_debug.show_fps) {
        char s[32];

        snprintf(s, sizeof(s), "%.0f fps", (double)g_debug.fps);
        text_load_font(MENU_FONT);
        text_set_own_colours(FONT_COLOURS);
        text_draw_right(g_screen.width - 8, 8, s);
        text_set_own_colours(0);
    }
}

void debug_draw(void)
{
    static u32 last;
    u32 now = platform_ticks();
    int i, x, y, w = 350;

    if (now != last) {
        g_debug.fps = g_debug.fps * 0.9f + 100.0f / (float)(now - last);
    }
    last = now;
    draw_overlays();
    walkthrough_panel_draw();
    if (!g_debug.open) {
        return;
    }
    follow_scene();
    x = g_screen.origin_x + 16;
    y = 16;
    screen_fill_rect(x - 8, y - 6, w + 16, LINE_H * (L_COUNT + 1) + 18, colour(0, 0, 0));
    text_load_font(MENU_FONT);
    text_set_own_colours(FONT_COLOURS);
    text_set_position(x, y);
    text_draw("Debug");
    for (i = 0; i < L_COUNT; i++) {
        char s[96];

        line_text(i, s, sizeof(s));
        text_set_position(x, y + LINE_H * (i + 1));
        text_draw(i == g_debug.line ? ">" : " ");
        text_set_position(x + 14, y + LINE_H * (i + 1));
        text_draw(s);
    }
    text_set_own_colours(0);
}
