/*
 * extension_shots.c - shots of the fixed screens for extension art (see
 * extension_shots.h). Not in the original: a tool for the owner, who
 * paints or generates the strips from them (tools/extension_pack.py).
 *
 * The screens are found from the data, not listed by hand:
 *
 *   - the menu's (menu_fixed_screens);
 *   - each scene's title (WorldStats +0x2B8, palette +0x2BC);
 *   - a scene background narrower than the 16:9 view (SCN.017);
 *   - the puzzles: each scene's scripts are read for opcode 0x37 (run a
 *     puzzle), the puzzle is started in that scene and drawn once, and
 *     every opaque 640 x 480 frame it draws at the 4:3 middle is taken
 *     with the palette it set, and the other 640 x 480 frames of the
 *     same graphic too (the hive control's states).
 *
 * The scene's other 640 x 480 graphics that no puzzle drew on its first
 * frame are listed on stdout, for a look by hand.
 */

#include <stdio.h>
#include <string.h>

#include "extension.h"
#include "extension_shots.h"
#include "graphic.h"
#include "menu.h"
#include "puzzles/puzzle.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "world.h"

#define MAX_SHOTS 256
#define PUZZLE_COUNT 17                 /* g_puzzle_eventHandlers */
#define SCENE_RESOURCE_COUNT ((WS_TITLE_GRAPHIC - WS_RESOURCES) / 4)

struct shot {
    resource_id id;
    int frame;
    int keyed;                          /* drawn with colour key 0 */
    u8 palette[256 * 3];
    char what[48];
};

static struct shot s_shots[MAX_SHOTS];
static int s_count;
static int s_looking;                   /* a puzzle's first frame */
static char s_what[48];

/* --extension-sprites: the graphics written, and the fixed screen drawn
 * last (the one behind them). */
static char s_sprite_dir[1024];
static FILE *s_sprite_list;
static resource_id s_sprites[MAX_SHOTS];
static int s_sprite_count;
static resource_id s_behind;
static int s_behind_frame;

static int known(resource_id id, int frame)
{
    int i;

    for (i = 0; i < s_count; i++) {
        if (s_shots[i].id == id && s_shots[i].frame == frame) {
            return 1;
        }
    }
    return 0;
}

static int fixed_frame(resource_id id, int frame)
{
    struct graphic_frame f;

    return graphic_frame(id, frame, &f) && f.width == SCREEN_BASE_WIDTH && f.height == SCREEN_HEIGHT;
}

static void add(resource_id id, int frame, const u8 *palette, int keyed, const char *what)
{
    struct shot *s;

    if (s_count >= MAX_SHOTS || known(id, frame) || !fixed_frame(id, frame)) {
        return;
    }
    s = &s_shots[s_count++];
    s->id = id;
    s->frame = frame;
    s->keyed = keyed;
    memcpy(s->palette, palette, sizeof(s->palette));
    snprintf(s->what, sizeof(s->what), "%s", what);
}

/* A palette resource laid over black, as a screen after a fade from
 * black shows it. */
static void palette_of(resource_id id, u8 *rgb)
{
    memset(rgb, 0, 256 * 3);
    graphic_palette(id, rgb);
}

static void add_menu(resource_id id, int frame, resource_id palette, int keyed)
{
    u8 rgb[256 * 3];

    palette_of(palette, rgb);
    add(id, frame, rgb, keyed, "menu");
}

void extension_shots_seen(resource_id id, int frame, int opaque)
{
    int i, n;

    s_behind = id;
    s_behind_frame = frame;
    if (!s_looking || !opaque) {
        return;
    }
    add(id, frame, g_screen.palette, 0, s_what);
    n = graphic_frame_count(id);
    for (i = 0; i < n; i++) {
        add(id, i, g_screen.palette, 0, s_what);
    }
}

/* The puzzles the scene's scripts start (opcode 0x37's first parameter). */
static void scene_puzzles(int *used)
{
    u32 i;
    int line;

    memset(used, 0, sizeof(int) * PUZZLE_COUNT);
    for (i = 0; i < g_world.file.script_count; i++) {
        const u8 *rec = g_world.file.scripts + (size_t)i * SCRIPT_RECORD_SIZE;

        for (line = 0; line < SCRIPT_LINES; line++) {
            const u8 *cmd = rec + (u32)line * SCRIPT_COMMAND_SIZE;
            s32 n = rd_s32(cmd + CMD_PARAM(1));

            if (rd_s32(cmd + CMD_OPCODE) == SCRIPT_RUN_PUZZLE && n >= 0 && n < PUZZLE_COUNT) {
                used[n] = 1;
            }
        }
    }
}

static void scene_screens(int scene)
{
    int used[PUZZLE_COUNT], n, i, f;
    u8 rgb[256 * 3];
    struct graphic_frame bg;
    resource_id id;

    if (!world_enter(scene)) {
        return;
    }
    palette_of(rd_u32(g_world.file.world + WS_TITLE_PALETTE), rgb);
    snprintf(s_what, sizeof(s_what), "scene %d title", scene);
    add(rd_u32(g_world.file.world + WS_TITLE_GRAPHIC), 0, rgb, 0, s_what);

    id = rd_u32(g_world.file.world + WS_BACKGROUND);
    if (graphic_frame(id, 0, &bg) && bg.width < g_screen.width) {
        palette_of(rd_u32(g_world.file.world + WS_PALETTE), rgb);
        snprintf(s_what, sizeof(s_what), "scene %d background", scene);
        add(id, 0, rgb, 0, s_what);
    }

    scene_puzzles(used);
    for (n = 0; n < PUZZLE_COUNT; n++) {
        if (!used[n] || !world_enter(scene)) {
            continue;
        }
        palette_of(rd_u32(g_world.file.world + WS_PALETTE), rgb);
        screen_set_palette(rgb);
        screen_clear(0);
        snprintf(s_what, sizeof(s_what), "scene %d puzzle %d", scene, n);
        puzzle_start(n);
        if (puzzle_current() != n) {
            continue;
        }
        s_looking = 1;
        puzzle_frame();
        puzzle_draw();
        s_looking = 0;
    }

    /* The scene's own 640 x 480 graphics no puzzle drew. */
    for (i = 0; i < SCENE_RESOURCE_COUNT; i++) {
        id = rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)i);
        n = id != 0 && graphic_is_valid(id) ? graphic_frame_count(id) : 0;
        for (f = 0; f < n; f++) {
            if (fixed_frame(id, f) && !known(id, f)) {
                printf("scene %d: graphic %d (%08X) frame %d is 640 x 480, not taken\n", scene, i,
                       (unsigned)id, f);
            }
        }
    }
}

int extension_sprites_open(const char *dir)
{
    char list[1024];

    extension_sprites_close();
    snprintf(list, sizeof(list), "%s/sprites.txt", dir);
    s_sprite_list = fopen(list, "w");
    if (s_sprite_list == NULL) {
        fprintf(stderr, "cannot write %s (does the folder exist?)\n", list);
        return 0;
    }
    snprintf(s_sprite_dir, sizeof(s_sprite_dir), "%s", dir);
    s_sprite_count = 0;
    fprintf(s_sprite_list, "# id:frame:x:y:width:height:edges:behind  what "
            "(x, y in the 640 view; edges L, R or LR; sanitarium --extension-sprites)\n");
    fflush(s_sprite_list);
    return 1;
}

void extension_sprites_close(void)
{
    if (s_sprite_list != NULL) {
        fclose(s_sprite_list);
        s_sprite_list = NULL;
    }
}

static int write_palette(const char *path, const u8 *rgb);

/* Frame `frame` of `id`: its pixels through the palette now, and its
 * see-through ones as a mask. */
static int write_sprite(resource_id id, int frame, const char *stem)
{
    struct graphic_frame f;
    char path[1100];
    FILE *rgb, *mask;
    int x, y, ok;

    if (!graphic_frame(id, frame, &f)) {
        return 0;
    }
    snprintf(path, sizeof(path), "%s.spr.ppm", stem);
    rgb = fopen(path, "wb");
    snprintf(path, sizeof(path), "%s.mask.pgm", stem);
    mask = fopen(path, "wb");
    ok = rgb != NULL && mask != NULL;
    if (ok) {
        fprintf(rgb, "P6\n%d %d\n255\n", f.width, f.height);
        fprintf(mask, "P5\n%d %d\n255\n", f.width, f.height);
        for (y = 0; y < f.height; y++) {
            for (x = 0; x < f.width; x++) {
                u8 c = f.pixels[(size_t)y * f.width + x], on = c != 0 ? 255 : 0;

                fwrite(&g_screen.palette[3 * c], 3, 1, rgb);
                fwrite(&on, 1, 1, mask);
            }
        }
    }
    if (rgb != NULL && fclose(rgb) != 0) {
        ok = 0;
    }
    if (mask != NULL && fclose(mask) != 0) {
        ok = 0;
    }
    snprintf(path, sizeof(path), "%s.pal", stem);
    return ok && write_palette(path, g_screen.palette);
}

void extension_shots_sprite(resource_id id, int frame, int x, int y, int edges)
{
    char stem[1100], what[48];
    int i, n;

    (void)frame;
    (void)edges;
    if (s_sprite_list == NULL || s_sprite_count >= MAX_SHOTS) {
        return;
    }
    for (i = 0; i < s_sprite_count; i++) {
        if (s_sprites[i] == id) {
            return;
        }
    }
    s_sprites[s_sprite_count++] = id;
    if (puzzle_current() >= 0) {
        snprintf(what, sizeof(what), "scene %d puzzle %d", g_world.scene, puzzle_current());
    } else {
        snprintf(what, sizeof(what), "%s", menu_active() ? "menu" : "fixed screen");
    }
    /* Every frame of it, at the same place: an animated sprite has its
     * frames' strips. */
    n = graphic_frame_count(id);
    for (i = 0; i < n; i++) {
        struct graphic_frame f;
        int left, right, e = 0;

        if (!graphic_frame(id, i, &f)) {
            continue;
        }
        left = x + f.x;
        right = left + f.width;
        e |= left <= 0 && right > 0 ? 1 : 0;
        e |= left < SCREEN_BASE_WIDTH && right >= SCREEN_BASE_WIDTH ? 2 : 0;
        snprintf(stem, sizeof(stem), "%s/%08X_%d", s_sprite_dir, (unsigned)id, i);
        if (!write_sprite(id, i, stem)) {
            fprintf(stderr, "cannot write %s.spr.ppm\n", stem);
            continue;
        }
        fprintf(s_sprite_list, "0x%08X:%d:%d:%d:%d:%d:%s:0x%08X_%d  %s\n", (unsigned)id, i, left,
                y + f.y, f.width, f.height, e == 3 ? "LR" : e == 2 ? "R" : e == 1 ? "L" : "-",
                (unsigned)s_behind, s_behind_frame, what);
    }
    fflush(s_sprite_list);
}

static int write_palette(const char *path, const u8 *rgb)
{
    FILE *f = fopen(path, "wb");
    int ok = f != NULL && fwrite(rgb, 768, 1, f) == 1;

    if (f != NULL && fclose(f) != 0) {
        ok = 0;
    }
    return ok;
}

int extension_shots_run(const char *dir)
{
    char ppm[1024], pal[1024], list[1024];
    FILE *index;
    int scene, i, failed = 0;

    extension_free();       /* the sides stay black */
    if (!extension_sprites_open(dir)) {
        return 1;
    }
    sound_init(0);
    puzzle_reset();
    s_count = 0;
    menu_fixed_screens(add_menu);
    for (scene = SCENE_FIRST; scene <= SCENE_LAST; scene++) {
        scene_screens(scene);
    }
    world_leave();
    sound_shutdown();

    snprintf(list, sizeof(list), "%s/screens.txt", dir);
    index = fopen(list, "w");
    if (index == NULL) {
        fprintf(stderr, "cannot write %s (does the folder exist?)\n", list);
        return 1;
    }
    fprintf(index, "# id:frame:shot:palette  what (sanitarium --extension-shots)\n");
    for (i = 0; i < s_count; i++) {
        const struct shot *s = &s_shots[i];

        snprintf(ppm, sizeof(ppm), "%s/%08X_%d.ppm", dir, (unsigned)s->id, s->frame);
        snprintf(pal, sizeof(pal), "%s/%08X_%d.pal", dir, (unsigned)s->id, s->frame);
        screen_set_palette(s->palette);
        screen_clear(0);
        if (s->keyed) {
            screen_draw(s->id, s->frame, g_screen.origin_x, 0, 0);
        } else {
            screen_draw_opaque(s->id, s->frame, g_screen.origin_x, 0, 0);
        }
        if (!screen_write_ppm(ppm) || !write_palette(pal, s->palette)) {
            fprintf(stderr, "cannot write %s\n", ppm);
            failed = 1;
            continue;
        }
        fprintf(index, "0x%08X:%d:%08X_%d.ppm:%08X_%d.pal  %s\n", (unsigned)s->id, s->frame,
                (unsigned)s->id, s->frame, (unsigned)s->id, s->frame, s->what);
    }
    fclose(index);
    extension_sprites_close();
    printf("%d fixed screens and %d sprites at their edges in %s\n", s_count, s_sprite_count, dir);
    return failed;
}
