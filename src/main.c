/*
 * main.c - program entry, options and the error helpers.
 *
 * Replaces WinMain (sntrm.exe 0x436EA0), Game_initSystem (0x436FF0) and
 * Utils_parseCommandLine. A plain launch plays the game from its start:
 * the logo, then the menu (or a new game when there is no save). The
 * options below that name a scene, a save, a movie or a shot go
 * straight there, for development (viewer.c).
 *
 * Options:
 *   --data=<folder>      the game data (also SANITARIUM_DATA_DIR): a copy
 *                        of the files, or a release's install folder
 *   --language=<xx>      the text's folder: en, de, fr (Enhanced); also
 *                        [Port] Language= in config.ini
 *   --scene=<5..17>      the first scene shown
 *   --aspect=<16:10|16:9>  the output's shape (default 16:10)
 *   --letterbox          start with the original 4:3 view, with bars
 *   --shot=<file.ppm>    draw one frame into a PPM and exit, without a window
 *   --camera=<x>,<y>     the camera position for --shot
 *   --cursor=<x>,<y>     draw the cursor there in --shot
 *   --label              draw the scene number and aspect
 *   --time=<ms>          run the scene this long before --shot
 *   --walk=<x>,<y>       the player walks there first, in --shot
 *   --steer=<0..7>       the player walks by hand that way, in --shot
 *   --place=<x>,<y>      the player starts there, in --shot
 *   --hits               list what can be clicked, in --shot
 *   --camera-check       sweep the camera over the scene, in --shot: its
 *                        range and any view past the art
 *   --palette=<file>     write the palette of the last frame (768 bytes
 *                        RGB), for tools/extension_pack.py
 *   --extension-shots=<folder>  write every fixed 640 x 480 screen in the
 *                        16:9 view, with black sides, and its palette into
 *                        the folder (it must exist), and exit: the start
 *                        of extension art (docs/widescreen.md); with
 *                        the sprites its puzzles draw against the 4:3
 *                        edges on their first frame (sprites.txt)
 *   --extension-sprites=<folder>  while playing, write each sprite a
 *                        fixed screen draws against the 4:3 view's left
 *                        or right edge, every frame of it, into the
 *                        folder (it must exist; sprites.txt lists them):
 *                        the start of sprite extension art
 *   --flags=<n>,...      set these game flags (up to 8), in --shot
 *   --mute               no sound
 *   --movie=<n>          play Vids/MOV<n>.SMK first; with --shot, its
 *                        frame at --time
 *   --movie-frames=<n>:<folder>  write every frame of Vids/MOV<n>.SMK, its
 *                        indices (PGM) and its palette, into the folder
 *                        (it must exist), and exit
 *   --movie-view=<v>     original (scan lines), lines, fit (default), fill
 *   --gamma=<0..8>       the gamma level (the menu's setting)
 *   --hd, --no-hd        the HD mode on or off (docs/hd.md); a --shot then
 *                        writes the HD frame, twice the size
 *   --items=<n>,...      give the player these items (1 .. 16), in --shot
 *   --script-again=ms    queue the --script script again then (from the
 *                        same line)
 *   --script=<n>[,<v>][:<line>]  queue script n (from that line) for the
 *                        player after the scene
 *                        script, with the player's field 0x638 set to v,
 *                        in --shot
 *   --click=<x>,<y>[,<ms>]  a left click on that background point after
 *                        ms, in --shot (up to 4); on the floor it walks
 *                        there by a route, two within 350 ms run
 *   --encounter=<n>[,<object1>,<object2>,<actor>][@<ms>]  start
 *                        encounter n after ms, in --shot (the original's
 *                        debug command 5)
 *   --direct             play without a pointer (as with a pad); in
 *                        --shot, the focus runs and is drawn
 *   --press=<action>[@<ms>]  press an action after ms, in --shot (up to
 *                        8): confirm, cancel, inventory, next, prev, up,
 *                        down, left, right, hotspots (held that frame)
 *   --debug              the debug menu can open (F1, Select + Start)
 *   --debug-menu         ... and starts open
 *   --walkthrough-panel  the walkthrough checklist open
 *   --overlay=<list>     areas, actors, hotspots, fps
 *   --free-camera        the debug menu's free camera
 *   --load=<slot>        start from save slot 0 .. 25 (25: the quick save)
 *   --save=<slot>[@<ms>]  save to that slot after ms, in --shot
 *   --menu=<screen>      open the menu on that screen (main, new, load,
 *                        save, delete, movies, quit, text, audio,
 *                        settings, keyboard, return, credits)
 *   --title              the scene's title card (SceneTitle_*), in --shot
 *   --flow               start as a plain launch does, also in --shot
 *                        (the movies are not played there)
 *   --walkthrough=<n>[@<ms>]  only in debug mode (--debug, SAN_DEBUG): play
 *                        walkthrough chapter n's steps from its start
 *                        (after ms), in --shot or the window; with --shot
 *                        it runs until the chapter ends or a step fails
 *                        (docs/walkthrough.md)
 *   --walkthrough-log=<file>  the autoplay's log (default: walkthrough.log
 *                        in the save folder)
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "debug.h"
#include "extension.h"
#include "extension_shots.h"
#include "hd.h"
#include "menu.h"
#include "movie.h"
#include "platform.h"
#include "release.h"
#include "resource.h"
#include "screen.h"
#include "viewer.h"
#include "walkthrough.h"

static int s_debug = -1;

void san_log(const char *format, ...)
{
    va_list args;

    if (s_debug < 0) {
        const char *env = getenv("SAN_DEBUG");

        s_debug = env != NULL && env[0] != 0 && env[0] != '0';
    }
    if (!s_debug) {
        return;
    }
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
}

/* sntrm.exe 0x430280 Utils_fatalError */
void san_fatal(const char *format, ...)
{
    char message[1024];
    va_list args;

    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    fprintf(stderr, "sanitarium: %s\n", message);
    if (!g_config_off) {
        /* Not for --shot and the other runs without a player: a box
         * would wait for a click nobody gives. */
        platform_error_box("Sanitarium", message);
    }
    exit(1);
}

static const char *option(const char *arg, const char *name)
{
    size_t length = strlen(name);

    return strncmp(arg, name, length) == 0 && arg[length] == '=' ? arg + length + 1 : NULL;
}

int main(int argc, char **argv)
{
    struct viewer_options opt;
    const char *value;
    int letterbox = 0, fit_4_3 = 0;
    int straight = 0, flow = 0;    /* into a scene, or the whole start */
    const char *palette_out = NULL; /* --palette */
    const char *extension_shots = NULL; /* --extension-shots */
    const char *extension_sprites = NULL; /* --extension-sprites */
    const char *movie_frames = NULL; /* --movie-frames */
    int hd = -1;                    /* --hd, --no-hd */
    int i;

    setvbuf(stdout, NULL, _IOLBF, 0);
    memset(&opt, 0, sizeof(opt));
    opt.scene = 5;
    opt.aspect = SCREEN_ASPECT_16_10;
    opt.camera_x = -1;
    opt.camera_y = -1;
    opt.cursor_x = -1;
    opt.cursor_y = -1;
    opt.walk_x = -1;
    opt.walk_y = -1;
    opt.steer = -1;
    opt.place_x = -1;
    opt.place_y = -1;
    opt.script = -1;
    opt.movie = -1;
    opt.encounter[0] = -1;
    opt.field_638 = -1;
    opt.load_slot = -1;
    opt.save_slot = -1;
    opt.menu = -2;

    {
        const char *env = getenv("SAN_DEBUG");

        g_debug.enabled = env != NULL && env[0] != 0 && env[0] != '0';
    }
    /* The settings (config.ini), which the options override; a --shot
     * neither reads nor writes them. */
    for (i = 1; i < argc; i++) {
        if (option(argv[i], "--shot") != NULL || option(argv[i], "--extension-shots") != NULL
            || option(argv[i], "--movie-frames") != NULL) {
            g_config_off = 1;
        }
    }
    config_load();
    opt.aspect = g_config.aspect;
    letterbox = g_config.letterbox;
    {
        /* A display whose shape counts (a handheld): a 4:3 one shows the
         * 4:3 view on the whole output and starts in it; a wider one gets
         * the nearest wide shape. The options below still override. */
        int dw, dh;

        platform_display_size(&dw, &dh);
        if (dw > 0 && dh > 0) {
            int ratio = dw * 100 / dh;     /* 4:3 133, 16:10 160, 16:9 177 */

            if (ratio < 147) {
                fit_4_3 = 1;
                letterbox = 1;
            } else {
                opt.aspect = ratio < 169 ? SCREEN_ASPECT_16_10 : SCREEN_ASPECT_16_9;
            }
        }
    }
    for (i = 1; i < argc; i++) {
        if ((value = option(argv[i], "--data")) != NULL) {
            setenv("SANITARIUM_DATA_DIR", value, 1);
        } else if ((value = option(argv[i], "--language")) != NULL) {
            snprintf(g_config.language, sizeof(g_config.language), "%s", value);
        } else if ((value = option(argv[i], "--scene")) != NULL) {
            opt.scene = atoi(value);
            straight = 1;
        } else if ((value = option(argv[i], "--aspect")) != NULL) {
            int a;

            for (a = 0; a < SCREEN_ASPECT_COUNT; a++) {
                if (strcmp(value, screen_aspect_name((enum screen_aspect)a)) == 0) {
                    opt.aspect = (enum screen_aspect)a;
                }
            }
            /* The output is always wide; 4:3 is a view inside it. */
            if (opt.aspect == SCREEN_ASPECT_4_3) {
                opt.aspect = SCREEN_ASPECT_16_10;
                letterbox = 1;
            }
        } else if (strcmp(argv[i], "--letterbox") == 0) {
            letterbox = 1;
        } else if ((value = option(argv[i], "--shot")) != NULL) {
            opt.shot = value;
            straight = 1;
        } else if ((value = option(argv[i], "--camera")) != NULL) {
            sscanf(value, "%d,%d", &opt.camera_x, &opt.camera_y);
        } else if ((value = option(argv[i], "--cursor")) != NULL) {
            sscanf(value, "%d,%d", &opt.cursor_x, &opt.cursor_y);
        } else if ((value = option(argv[i], "--place")) != NULL) {
            sscanf(value, "%d,%d", &opt.place_x, &opt.place_y);
        } else if ((value = option(argv[i], "--click")) != NULL) {
            if (opt.clicks < 4) {
                opt.click_ms[opt.clicks] = 0;
                sscanf(value, "%d,%d,%d", &opt.click_x[opt.clicks], &opt.click_y[opt.clicks],
                       &opt.click_ms[opt.clicks]);
                opt.clicks++;
            }
        } else if ((value = option(argv[i], "--steer")) != NULL) {
            opt.steer = atoi(value);
        } else if ((value = option(argv[i], "--walk")) != NULL) {
            sscanf(value, "%d,%d", &opt.walk_x, &opt.walk_y);
        } else if ((value = option(argv[i], "--time")) != NULL) {
            opt.time_ms = atoi(value);
        } else if ((value = option(argv[i], "--script-again")) != NULL) {
            opt.script_again_ms = atoi(value);
        } else if ((value = option(argv[i], "--script")) != NULL) {
            sscanf(value, "%d,%d", &opt.script, &opt.field_638);
            if (strchr(value, ':') != NULL) {
                opt.script_line = atoi(strchr(value, ':') + 1);
            }
            if (strchr(value, '@') != NULL) {
                opt.script_ms = atoi(strchr(value, '@') + 1);
            }
        } else if ((value = option(argv[i], "--flags")) != NULL) {
            sscanf(value, "%d,%d,%d,%d,%d,%d,%d,%d", &opt.flags[0], &opt.flags[1], &opt.flags[2],
                   &opt.flags[3], &opt.flags[4], &opt.flags[5], &opt.flags[6], &opt.flags[7]);
        } else if ((value = option(argv[i], "--items")) != NULL) {
            sscanf(value, "%d,%d,%d,%d,%d,%d,%d,%d", &opt.items[0], &opt.items[1], &opt.items[2],
                   &opt.items[3], &opt.items[4], &opt.items[5], &opt.items[6], &opt.items[7]);
        } else if ((value = option(argv[i], "--encounter")) != NULL) {
            const char *at = strchr(value, '@');

            sscanf(value, "%d,%d,%d,%d", &opt.encounter[0], &opt.encounter[1], &opt.encounter[2],
                   &opt.encounter[3]);
            opt.encounter_ms = at != NULL ? atoi(at + 1) : 0;
        } else if (strcmp(argv[i], "--direct") == 0) {
            opt.direct = 1;
        } else if (strcmp(argv[i], "--run") == 0) {
            opt.run = 1;
        } else if ((value = option(argv[i], "--press")) != NULL) {
            const char *at = strchr(value, '@');
            char name[32];
            size_t n = at != NULL ? (size_t)(at - value) : strlen(value);
            int action;

            snprintf(name, sizeof(name), "%.*s", (int)SAN_MIN(n, sizeof(name) - 1), value);
            action = viewer_action_from_name(name);
            if (action < 0 || opt.presses >= VIEWER_PRESSES) {
                fprintf(stderr, "--press: confirm, cancel, inventory, next, prev, up, down, left, right, hotspots (256 at most)\n");
                return 1;
            }
            opt.press_action[opt.presses] = action;
            opt.press_ms[opt.presses] = at != NULL ? atoi(at + 1) : 0;
            opt.press_end_ms[opt.presses] = at != NULL && strchr(at, '-') != NULL ? atoi(strchr(at, '-') + 1) : 0;
            opt.presses++;
        } else if (strcmp(argv[i], "--debug") == 0) {
            g_debug.enabled = 1;
        } else if (strcmp(argv[i], "--debug-menu") == 0) {
            g_debug.enabled = 1;
            g_debug.open = 1;
        } else if (strcmp(argv[i], "--walkthrough-panel") == 0) {
            walkthrough_panel_open(1);
        } else if ((value = option(argv[i], "--overlay")) != NULL) {
            if (!debug_overlays(value)) {
                fprintf(stderr, "--overlay: areas, actors, hotspots, fps\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--free-camera") == 0) {
            g_debug.camera = DEBUG_CAMERA_FREE;
        } else if ((value = option(argv[i], "--load")) != NULL) {
            opt.load_slot = atoi(value);
            straight = 1;
        } else if ((value = option(argv[i], "--save")) != NULL) {
            const char *at = strchr(value, '@');

            opt.save_slot = atoi(value);
            opt.save_ms = at != NULL ? atoi(at + 1) : 0;
        } else if (strcmp(argv[i], "--hd") == 0) {
            hd = 1;
        } else if (strcmp(argv[i], "--no-hd") == 0) {
            hd = 0;
        } else if ((value = option(argv[i], "--gamma")) != NULL) {
            g_config.gamma = SAN_CLAMP(atoi(value), 0, 8);
        } else if ((value = option(argv[i], "--movie-view")) != NULL) {
            if (movie_view_from_name(value) < 0) {
                fprintf(stderr, "--movie-view: original, lines, fit or fill\n");
                return 1;
            }
            g_movie_view = (enum movie_view)movie_view_from_name(value);
        } else if ((value = option(argv[i], "--movie-frames")) != NULL) {
            movie_frames = value;
        } else if ((value = option(argv[i], "--movie")) != NULL) {
            opt.movie = atoi(value);
            straight = 1;
        } else if ((value = option(argv[i], "--menu")) != NULL) {
            opt.menu = menu_screen_from_name(value);
            straight = 1;
            if (opt.menu < -1) {
                fprintf(stderr, "--menu: main, new, load, save, delete, movies, quit, text, audio,"
                                " settings, keyboard, return or credits\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--title") == 0) {
            opt.title = 1;
        } else if (strcmp(argv[i], "--flow") == 0) {
            flow = 1;
        } else if ((value = option(argv[i], "--walkthrough-log")) != NULL) {
            walkthrough_set_log(value);
        } else if ((value = option(argv[i], "--walkthrough")) != NULL) {
            const char *at = strchr(value, '@');

            opt.walkthrough = atoi(value);
            opt.walkthrough_ms = at != NULL ? atoi(at + 1) : 0;
            if (opt.walkthrough < 1 || opt.walkthrough > 9) {
                fprintf(stderr, "--walkthrough: a chapter 1 .. 9\n");
                return 1;
            }
            opt.direct = 1;
            straight = 1;
        } else if (strcmp(argv[i], "--mute") == 0) {
            opt.mute = 1;
        } else if (strcmp(argv[i], "--hits") == 0) {
            opt.hits = 1;
        } else if (strcmp(argv[i], "--camera-check") == 0) {
            opt.camera_check = 1;
        } else if ((value = option(argv[i], "--extension-shots")) != NULL) {
            extension_shots = value;
        } else if ((value = option(argv[i], "--extension-sprites")) != NULL) {
            extension_sprites = value;
        } else if ((value = option(argv[i], "--palette")) != NULL) {
            palette_out = value;
        } else if (strcmp(argv[i], "--label") == 0) {
            opt.label = 1;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("sanitarium %s\n", SAN_VERSION);
            return 0;
        } else if (strncmp(argv[i], "-psn_", 5) == 0) {
            /* Finder's process serial number on old macOS: ignore. */
        } else {
            fprintf(stderr, "usage: %s [--data=dir] [--language=xx] [--scene=5..17] [--aspect=16:10|16:9] [--letterbox]"
                            " [--shot=file.ppm] [--camera=x,y] [--cursor=x,y] [--label] [--time=ms] [--walk=x,y] [--steer=dir] [--place=x,y] [--click=x,y,ms] [--hits] [--camera-check] [--palette=file] [--extension-shots=folder] [--extension-sprites=folder] [--flags=n,...] [--items=n,...] [--mute] [--movie=n] [--movie-frames=n:folder] [--encounter=n,o1,o2,actor@ms] [--direct] [--press=action@ms] [--debug] [--debug-menu] [--walkthrough-panel] [--overlay=list] [--free-camera] [--movie-view=original|lines|fit|fill] [--hd] [--no-hd] [--gamma=0..8] [--script=n,v[:line][@ms]] [--script-again=ms] [--load=slot] [--save=slot@ms] [--menu=screen] [--flow] [--title] [--walkthrough=n@ms] [--walkthrough-log=file]\n", argv[0]);
            return 2;
        }
    }

    opt.flow = flow || !straight;
    if (opt.walkthrough > 0 && !g_debug.enabled) {
        /* A testing tool, for the logs: the checklist (F3) is the
         * players' guide. */
        fprintf(stderr, "--walkthrough is a testing tool: it runs only in debug mode (add --debug,"
                        " or set SAN_DEBUG=1)\n");
        return 1;
    }
    if (opt.walkthrough > 0) {
        opt.scene = viewer_walkthrough_scene(opt.walkthrough);
        if (opt.shot != NULL && opt.time_ms == 0) {
            opt.time_ms = WALKTHROUGH_TIME_MS;
        }
    }

    if (extension_shots != NULL) {
        /* The widest view, the 4:3 middle at 107. */
        opt.aspect = SCREEN_ASPECT_16_9;
        letterbox = 0;
        fit_4_3 = 0;
    }
    release_set_language(g_config.language);
    resource_init();
    screen_init(opt.aspect, opt.aspect);
    g_screen.fit_4_3 = fit_4_3;
    screen_set_aspect(letterbox ? SCREEN_ASPECT_4_3 : opt.aspect);
    release_require();

    if (movie_frames != NULL) {
        const char *colon = strchr(movie_frames, ':');

        if (colon == NULL) {
            fprintf(stderr, "--movie-frames: <n>:<folder>\n");
            return 2;
        }
        i = movie_export_frames(atoi(movie_frames), colon + 1) ? 0 : 1;
        screen_shutdown();
        resource_shutdown();
        return i;
    }
    if (extension_shots != NULL) {
        i = extension_shots_run(extension_shots);
        screen_shutdown();
        resource_shutdown();
        return i;
    }
    extension_load();
    /* The HD mode: as the options say, else as the settings say (on
     * when there is a pack, unless turned off); a --shot only with --hd,
     * so that the shots stay those of the 8 bit frame. */
    hd_pack_load();
    if (hd < 0) {
        hd = g_config_off ? 0 : g_config.hd >= 0 ? g_config.hd : hd_pack_count() > 0;
    }
    hd_set_enabled(hd);
    if (extension_sprites != NULL && !extension_sprites_open(extension_sprites)) {
        return 1;
    }
    i = viewer_run(&opt);
    extension_sprites_close();
    if (palette_out != NULL) {
        /* --palette: the palette the last frame was shown with. */
        FILE *f = fopen(palette_out, "wb");

        if (f == NULL || fwrite(g_screen.palette, 768, 1, f) != 1) {
            fprintf(stderr, "cannot write %s\n", palette_out);
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    extension_free();
    hd_shutdown();
    hd_pack_free();
    g_config.aspect = g_screen.wide;
    g_config.letterbox = g_screen.aspect == SCREEN_ASPECT_4_3;
    config_save();

    screen_shutdown();
    resource_shutdown();
    return i;
}
