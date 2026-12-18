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

/* --extension-sprites=<dir>: from now on, each graphic that a fixed
 * screen draws against the 4:3 view's left or right edge in a wide view
 * (the sprites whose art is cut there) is written once, every frame of
 * it: <dir>/<id>_<frame>.spr.ppm (the frame), .mask.pgm (255 where it
 * is not see-through) and .pal (the palette then), listed in
 * <dir>/sprites.txt with where it is drawn and the screen behind it.
 * --extension-shots writes those its puzzles draw on their first frame;
 * a play (the walkthrough) finds the others. Returns 0 if the list
 * cannot be written. */
int extension_sprites_open(const char *dir);
void extension_sprites_close(void);

/* screen_draw and screen_draw_opaque call this before drawing frame
 * `frame` of `id` at (x, y) of the 640 view, when it covers its left
 * (edges & 1) or right (edges & 2) edge. */
void extension_shots_sprite(resource_id id, int frame, int x, int y, int edges);

#endif
