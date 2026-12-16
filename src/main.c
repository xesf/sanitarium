/*
 * main.c - program entry, options and the error helpers.
 *
 * Replaces WinMain (sntrm.exe 0x436EA0), Game_initSystem (0x436FF0) and
 * Utils_parseCommandLine. Until the game loop is reimplemented, the program
 * runs the scene viewer (viewer.c).
 *
 * Options:
 *   --data=<folder>      the game data (also SANITARIUM_DATA_DIR)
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
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "resource.h"
#include "screen.h"
#include "viewer.h"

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
    platform_error_box("Sanitarium", message);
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
    int letterbox = 0;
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

    for (i = 1; i < argc; i++) {
        if ((value = option(argv[i], "--data")) != NULL) {
            setenv("SANITARIUM_DATA_DIR", value, 1);
        } else if ((value = option(argv[i], "--scene")) != NULL) {
            opt.scene = atoi(value);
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
        } else if ((value = option(argv[i], "--camera")) != NULL) {
            sscanf(value, "%d,%d", &opt.camera_x, &opt.camera_y);
        } else if ((value = option(argv[i], "--cursor")) != NULL) {
            sscanf(value, "%d,%d", &opt.cursor_x, &opt.cursor_y);
        } else if ((value = option(argv[i], "--place")) != NULL) {
            sscanf(value, "%d,%d", &opt.place_x, &opt.place_y);
        } else if ((value = option(argv[i], "--steer")) != NULL) {
            opt.steer = atoi(value);
        } else if ((value = option(argv[i], "--walk")) != NULL) {
            sscanf(value, "%d,%d", &opt.walk_x, &opt.walk_y);
        } else if ((value = option(argv[i], "--time")) != NULL) {
            opt.time_ms = atoi(value);
        } else if (strcmp(argv[i], "--label") == 0) {
            opt.label = 1;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("sanitarium %s\n", SAN_VERSION);
            return 0;
        } else if (strncmp(argv[i], "-psn_", 5) == 0) {
            /* Finder's process serial number on old macOS: ignore. */
        } else {
            fprintf(stderr, "usage: %s [--data=dir] [--scene=5..17] [--aspect=16:10|16:9] [--letterbox]"
                            " [--shot=file.ppm] [--camera=x,y] [--cursor=x,y] [--label] [--time=ms] [--walk=x,y] [--steer=dir] [--place=x,y]\n", argv[0]);
            return 2;
        }
    }

    resource_init();
    screen_init(opt.aspect, letterbox ? SCREEN_ASPECT_4_3 : opt.aspect);
    if (!resource_pack_exists(1)) {
        san_fatal("The game data was not found in \"%s\". Copy the game's files there, or "
                  "point SANITARIUM_DATA_DIR at them.", platform_data_dir());
    }

    i = viewer_run(&opt);

    screen_shutdown();
    resource_shutdown();
    return i;
}
