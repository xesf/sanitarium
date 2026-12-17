/*
 * viewer.h - a scene background viewer: the first stage that runs, to check
 * the resource, graphic, palette, screen, platform and input paths end to
 * end before the game loop exists.
 */

#ifndef SAN_VIEWER_H
#define SAN_VIEWER_H

#include "screen.h"

#define VIEWER_PRESSES 256

struct viewer_options {
    int scene;
    enum screen_aspect aspect;
    const char *shot;       /* draw one frame into this PPM, no window */
    int camera_x, camera_y; /* -1: centred */
    int cursor_x, cursor_y; /* --shot: draw the cursor here; -1: none */
    int label;              /* draw the scene number and aspect */
    int time_ms;            /* --shot: run the scene this long first */
    int walk_x, walk_y;     /* --shot: the player walks there; -1: no */
    int steer;              /* --shot: walks by hand that way; -1: no */
    int place_x, place_y;   /* --shot: the player's feet start there */
    int encounter[4], encounter_ms; /* --encounter; [0] -1: none */
    int script_line;        /* --script=n:line */
    int script_ms;          /* --script=n:line@ms: queued then, script 1 or not */
    int script_again_ms;    /* --script-again=ms: the same script queued again then */
    int direct;             /* --direct: play without a pointer */
    int run;                /* --run: the player runs the whole time */
    int presses;            /* --press: actions pressed, in --shot */
    int press_action[VIEWER_PRESSES], press_ms[VIEWER_PRESSES];
    int press_end_ms[VIEWER_PRESSES];   /* @ms-end: held until end; 0 one frame */
    int clicks;             /* --shot: left clicks on background points */
    int click_x[4], click_y[4], click_ms[4];
    int hits;               /* --shot: list what can be clicked */
    int camera_check;       /* --shot: sweep the camera over the scene */
    int script;             /* --shot: queue this script; -1: none */
    int field_638;          /* --shot: set the player's field 0x638 */
    int flags[8];           /* --shot: game flags to set (0: none) */
    int mute;               /* --mute: no audio output */
    int movie;              /* --movie: play this movie; -1: none */
    int items[8];           /* --shot: the player's items (0: none) */
    int load_slot;          /* --load: start from this save; -1: none */
    int save_slot, save_ms; /* --save=slot@ms, in --shot; -1: none */
    int flow;               /* a plain launch: the logo, then the menu or
                             * a new game (--flow forces it) */
    int title;              /* --title: the scene's title, in --shot */
    int menu;               /* --menu: open this screen (menu.h); -2: none */
    int walkthrough;        /* --walkthrough: its chapter (1 .. 9); 0: none */
    int walkthrough_ms;     /* when its autoplay starts */
};

/* --walkthrough in --shot without --time: the most it runs (game time). */
#define WALKTHROUGH_TIME_MS (60 * 60 * 1000)

/* The first scene of walkthrough chapter `chapter` (1 .. 9). */
int viewer_walkthrough_scene(int chapter);

/* Returns the exit status. */
int viewer_run(const struct viewer_options *opt);

/* An action's name for --press (input.h), or -1. */
int viewer_action_from_name(const char *name);

#endif /* SAN_VIEWER_H */
