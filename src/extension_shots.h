/*
 * extension_shots.h - shots of every fixed 640 x 480 screen in the 16:9
 * view, for making extension art (docs/widescreen.md). Not in the
 * original.
 */

#ifndef SAN_EXTENSION_SHOTS_H
#define SAN_EXTENSION_SHOTS_H

#include "resource.h"

/* --extension-shots=<dir>: writes, for each fixed screen (the menu's,
 * the credits, the chapter titles, the puzzles, a background narrower
 * than the view), <dir>/<id>_<frame>.ppm, 854 x 480 with black sides,
 * and <dir>/<id>_<frame>.pal, its palette (768 bytes RGB), and lists
 * them in <dir>/screens.txt. Returns 0 when all were written. */
int extension_shots_run(const char *dir);

/* screen_draw and screen_draw_opaque call this for a 640 x 480 frame
 * drawn at the view's 4:3 middle: while the shots look for the
 * puzzles' screens, it notes the opaque ones with the palette now. */
void extension_shots_seen(resource_id id, int frame, int opaque);

#endif
