/*
 * scale.h - the frame scaled into a window by area, for the backends whose
 * system does not scale it (Linux, Windows). Not in the original.
 */

#ifndef SAN_SCALE_H
#define SAN_SCALE_H

#include "sanitarium.h"

/* A frame: 8 bit through a palette of 0x00RRGGBB, or `rgb` (0x00RRGGBB).
 * `pitch` counts pixels between rows. */
struct scale_frame {
    const u8 *indexed;      /* NULL: rgb */
    const u32 *palette;
    const u32 *rgb;
    int width, height, pitch;
};

/* The largest rectangle of the shape width x height centred in a window. */
void scale_fit(int win_w, int win_h, int width, int height, int *x, int *y, int *w, int *h);

/* Starts a frame scaled to out_w x out_h. Returns 0 without the memory. */
int scale_begin(const struct scale_frame *frame, int out_w, int out_h);

/* Row `y` of the scaled frame: out_w pixels, 0x00RRGGBB. The rows of a
 * frame come in order (a row shares its work with the next one). */
void scale_row(int y, u32 *out);

#endif /* SAN_SCALE_H */
