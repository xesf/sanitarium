/*
 * jpeg.h - a baseline JPEG decoder, for the HD movies (hdmovie.c). Not in
 * the original.
 *
 * Reads sequential Huffman JPEG (SOF0, SOF1) with 8 bit samples: one
 * component (grey) or three (YCbCr, JFIF), any sampling factors of 1 or
 * 2 (4:4:4, 4:2:2, 4:2:0), and restart markers. Not progressive (SOF2),
 * arithmetic or 12 bit files.
 *
 * It decodes as libjpeg does by default, so its output matches libjpeg's
 * (and Pillow's) to a level or so: the integer IDCT of jidctint.c ("islow"),
 * the "fancy" triangle upsampling of the chroma, and libjpeg's fixed
 * point YCbCr to RGB.
 */

#ifndef SAN_JPEG_H
#define SAN_JPEG_H

#include <stddef.h>

#include "sanitarium.h"

/* A decoded picture, and the memory the decoder keeps between calls. */
struct jpeg_image {
    int width, height;
    u32 *pixels;            /* width * height, 0x00RRGGBB */
    /* The decoder's own: */
    size_t pixels_size;
    u8 *planes;
    size_t planes_size;
};

/* The size of a JPEG without decoding it. Returns 0 when it is not one
 * this decoder reads. */
int jpeg_size(const u8 *data, size_t size, int *width, int *height);

/* Decodes `data` into `img`, growing its buffers when needed. Returns 0
 * on a file it cannot read (img->pixels is then not a picture). */
int jpeg_decode(const u8 *data, size_t size, struct jpeg_image *img);

void jpeg_image_free(struct jpeg_image *img);

#endif /* SAN_JPEG_H */
