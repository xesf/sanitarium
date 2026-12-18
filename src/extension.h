/*
 * extension.h - extension art: new side strips for the fixed 640 x 480
 * screens in the wide view (docs/widescreen.md). Not in the original.
 *
 * An optional pack the owner builds (tools/extension_pack.py). It holds
 * only new pixels, the strips left and right of an image (and, for a
 * picture whose sides fade out, a repainted inset over its outer
 * columns), never any of the original picture. Without it, or for an image it does not have,
 * the sides stay black.
 */

#ifndef SAN_EXTENSION_H
#define SAN_EXTENSION_H

#include "resource.h"

/* Loads Extension.pak from the data folder, or the file that
 * SANITARIUM_EXTENSION names. Returns the number of entries, 0 without
 * a pack. */
int extension_load(void);
void extension_free(void);

/* Draws the strips of frame `frame` of `id`, which is drawn at (x, y),
 * `width` wide: the left one ending at x, the right one from x + width,
 * and its insets over the image's outer columns. Call it after drawing
 * the image and before anything drawn over it.
 * Returns 1 when the pack has that image. */
int extension_draw(resource_id id, int frame, int x, int y, int width);

#endif
