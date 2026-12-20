/*
 * hd.h - the HD mode: the frame shown at twice the size, in true colour,
 * drawn from an HD pack of upscaled art. Not in the original.
 *
 * The game still draws its 8 bit frame as before: it decides everything
 * (positions, clipping, masks, the draw order, the colour key,
 * translucency, the palette). Beside each pixel of that frame, the draws
 * note where the pixel came from: a layer record. When the frame is
 * shown, each pixel becomes 2 x 2 pixels of the HD frame:
 *
 *   - from the HD image of the graphic that drew it, when the pack has
 *     one: the same place in the image, at twice the size, mirrored as
 *     the draw was. Its colours, made under the entry's palette, go
 *     through the transform that best maps that palette onto the palette
 *     now (fades, flashes, the grey of the matte, gamma).
 *   - translucent draws blend the image with what was under it, by the
 *     blend that best fits the translucency table;
 *   - soft edges (alpha) blend with the layer under them;
 *   - text, the cursor and filled boxes: 2 x 2 blocks of their colour;
 *   - anything else (a graphic the pack lacks, the movies, pixels written
 *     straight into the frame): the 8 bit frame through an edge-aware
 *     2x filter, in the palette now.
 *
 * A record holds only while the 8 bit pixel keeps the colour the draw
 * left (its `shadow`): a pixel written by any other code falls back to
 * the filter, so nothing is ever shown that the 8 bit frame does not.
 *
 * HD.pak is described in hdpack.c and docs/hd.md.
 */

#ifndef SAN_HD_H
#define SAN_HD_H

#include "resource.h"

#define HD_SCALE 2

/* ---- the pack (hdpack.c) ---------------------------------------------- */

struct hd_image {
    int width, height;      /* twice the frame's */
    int alpha;              /* the image has alpha */
    resource_id palette;    /* the palette its colours were made with */
    const u32 *pixels;      /* 0xAARRGGBB */
};

/* Loads the table of HD.pak from the data folder, or of the file
 * SANITARIUM_HD names. Returns the number of entries, 0 without one. */
int hd_pack_load(void);
void hd_pack_free(void);
int hd_pack_count(void);

/* The first entry of frame `frame` of graphic `id`, or -1. A frame may
 * have several, one per palette (hd.c draws the one that fits the
 * palette shown): hd_pack_next gives the next one of the same frame, or
 * -1. They are sorted by palette. */
int hd_pack_find(resource_id id, int frame);
int hd_pack_next(int entry);
resource_id hd_pack_palette(int entry);
void hd_pack_size(int entry, int *width, int *height);

/* The decoded image of `entry`, decoding it now if needed. Returns 0
 * when it cannot be read. */
int hd_pack_image(int entry, struct hd_image *out);

/* A new frame: images drawn before it may leave the cache. */
void hd_pack_tick(void);
size_t hd_pack_cached_bytes(void);

/* ---- the HD movies (hdmovie.c) ----------------------------------------- */

struct hd_movie;

/* data/HDMovies/MOV<number>.hdm, or NULL when there is none. */
struct hd_movie *hd_movie_open(int number);
void hd_movie_close(struct hd_movie *m);
int hd_movie_frame_count(const struct hd_movie *m);

/* Frame `frame` decoded: 0x00RRGGBB, *width x *height, valid until the
 * next call. A frame that repeats the one decoded last is not decoded
 * again. NULL when there is no such frame or it cannot be read. */
const u32 *hd_movie_frame(struct hd_movie *m, int frame, int *width, int *height);

/* ---- the HD frame (hd.c) ---------------------------------------------- */

/* What a layer record says drew a pixel. */
enum hd_kind {
    HD_FILTER,      /* nothing known: the 8 bit frame, filtered */
    HD_IMAGE,       /* an HD image */
    HD_BLOCK,       /* 2 x 2 of the pixel's colour (text, cursor, boxes) */
    HD_FLAT_TRANS   /* the source colour, translucent over the layer under */
};

/* Per pixel of the 8 bit output (indexed as g_screen.base): */
struct hd_layers {
    u8 *shadow;         /* the colour the record's draw left */
    u16 *top;           /* the draw (hd_op), 0 for HD_FILTER */
    u16 *under;         /* the draw under it, for soft edges and blends */
    u8 *under_index;    /* the colour under it */
    u8 *src;            /* the source colour of a translucent draw */
};

extern struct hd_layers g_hd_layers;

void hd_init(void);
void hd_shutdown(void);

/* On or off; on needs no pack (everything is filtered then). */
void hd_set_enabled(int on);
int hd_enabled(void);

/* Every pixel back to the filter (after the view changed). */
void hd_reset(void);

/* A draw: `kind` of pack entry `entry`, its frame's top left corner at
 * (ox, oy) in the view, `fw` wide, mirrored or not, through translucency
 * table `table` or -1. Returns its number for the records (never 0). */
u16 hd_op(enum hd_kind kind, int entry, int ox, int oy, int fw, int mirror, int table, u32 mask);

/* A mask for an image drawn from processed 8 bit pixels (`pixels`, w x
 * h, colour 0 left out, such as the portraits without their backdrop):
 * the image's alpha becomes theirs at 2x, softened by about a pixel.
 * Returns the handle for hd_op, 0 when none could be made. */
u32 hd_mask(int entry, const u8 *pixels, int w, int h);

/* Whether the image of draw `op` has alpha. */
int hd_op_alpha(u16 op);

/* Whether the image of draw `op` covers part of the pixel at (x, y) of
 * the view (for the soft edges past the frame's colour key). */
int hd_op_covers(u16 op, int x, int y);

/* The last palette loaded or faded to, noted for SANITARIUM_HD_LOG and
 * SANITARIUM_HD_USAGE. */
void hd_note_palette(resource_id id);

/* A frame drawn that the pack lacks (logged with SAN_DEBUG). */
void hd_note_missing(resource_id id, int frame);

/* Notes a frame drawn, for SANITARIUM_HD_LOG and SANITARIUM_HD_USAGE
 * (see hd.c). */
void hd_log_draw(resource_id id, int frame, int width, int height);

/* A true colour picture (`width` x `height`, 0x00RRGGBB) shown over the
 * rectangle (x, y, w, h) of the view, scaled to twice its size: every
 * pixel there that no draw holds (see hd_forget) takes the picture
 * instead of the filter. With `lines`, the rectangle's odd rows stay
 * black. NULL pixels: none. The pixels must stay until the frame is
 * shown. For the HD movies. */
void hd_set_picture(const u32 *pixels, int width, int height, int x, int y, int w, int h, int lines);

/* A box of the view where the picture shows at `percent` of its
 * brightness (the movies' caption box); 0 percent: none. */
void hd_dim_picture(int x, int y, int w, int h, int percent);

/* The records of a rectangle of the view dropped: what is drawn there
 * next holds it, the rest is the picture or the filter. */
void hd_forget(int x, int y, int w, int h);

/* Builds the HD frame from the 8 bit one and the records. */
void hd_compose(void);

/* The HD frame: 0x00RRGGBB, HD_SCALE times the output. */
const u32 *hd_frame(int *width, int *height, int *pitch);

/* Writes the HD frame as a binary PPM. Returns 1 on success. */
int hd_write_ppm(const char *path);

/* The time hd_compose took, in microseconds, averaged since the last
 * call; for the measures. */
int hd_compose_time_us(void);

#endif /* SAN_HD_H */
