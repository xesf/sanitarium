/*
 * vp8.h - a VP8 video decoder, for the Enhanced release's movies (WebM,
 * webm.h). Not in the original.
 *
 * Written from the format's description, RFC 6386: the boolean decoder,
 * the frame header with segmentation and loop filter deltas, the modes
 * and motion vectors, the tokens with their probabilities and updates,
 * intra prediction (16 x 16, 4 x 4, chroma), inter prediction from the
 * last, golden and altref frames (six-tap, or bilinear in versions 1 to
 * 3), the inverse WHT and DCT, and the normal and simple loop filters.
 *
 * VP8 decoding is exact: the frames are the same, to the bit, as any
 * other decoder's (docs/releases.md says how this one was checked).
 */

#ifndef SAN_VP8_H
#define SAN_VP8_H

#include <stddef.h>

#include "sanitarium.h"

struct vp8;

/* A decoded frame, YUV 4:2:0: valid until the next vp8_decode. */
struct vp8_picture {
    int width, height;          /* the visible size; chroma is half, rounded up */
    const u8 *y, *u, *v;
    int y_stride, uv_stride;
};

struct vp8 *vp8_open(void);
void vp8_close(struct vp8 *d);

/* The frame's kind and, for a key frame, its size, without decoding it.
 * Returns 0 when it is not a VP8 frame. */
int vp8_frame_info(const u8 *data, size_t size, int *key, int *width, int *height);

/* Decodes one frame. Returns 0 on damaged data, or an inter frame
 * before the first key frame; the frames that depend on it are then
 * damaged too, until the next key frame. */
int vp8_decode(struct vp8 *d, const u8 *data, size_t size);

/* Whether the frame decoded last is to be shown (an altref frame is
 * decoded but not shown). */
int vp8_shown(const struct vp8 *d);

/* The frame shown last (an altref frame leaves the one before). Returns
 * 0 before the first key frame. */
int vp8_picture(const struct vp8 *d, struct vp8_picture *pic);

/* The picture as 0x00RRGGBB, width x height, `pitch` pixels a row: BT.601
 * with video levels (Y 16 .. 235), as players show VP8, each chroma
 * sample covering 2 x 2 pixels. */
void vp8_to_rgb(const struct vp8_picture *pic, u32 *out, int pitch);

#endif /* SAN_VP8_H */
