/*
 * viewer.h - a scene background viewer: the first stage that runs, to check
 * the resource, graphic, palette, screen, platform and input paths end to
 * end before the game loop exists.
 */

#ifndef SAN_VIEWER_H
#define SAN_VIEWER_H

#include "screen.h"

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
};

/* Returns the exit status. */
int viewer_run(const struct viewer_options *opt);

#endif /* SAN_VIEWER_H */
