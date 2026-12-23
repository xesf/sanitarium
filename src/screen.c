/*
 * screen.c - the 8 bit frame, the blits, the draw queue and the palette
 * (see screen.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "extension.h"
#include "extension_shots.h"
#include "hd.h"
#include "screen.h"
#include "config.h"

struct screen g_screen;

static void hd_fill(int x0, int y0, int x1, int y1, u8 colour);

static const struct {
    int width;
    const char *name;
} s_aspects[SCREEN_ASPECT_COUNT] = {
    { 640, "4:3" },
    { 768, "16:10" },
    { 854, "16:9" },
};

int screen_aspect_width(enum screen_aspect aspect)
{
    return s_aspects[aspect].width;
}

const char *screen_aspect_name(enum screen_aspect aspect)
{
    return s_aspects[aspect].name;
}

void screen_init(enum screen_aspect wide, enum screen_aspect aspect)
{
    memset(&g_screen, 0, sizeof(g_screen));
    g_screen.pitch = SCREEN_MAX_WIDTH;
    g_screen.height = SCREEN_HEIGHT;
    g_screen.mirror_axis = -1;
    g_screen.wide = wide == SCREEN_ASPECT_16_9 ? SCREEN_ASPECT_16_9 : SCREEN_ASPECT_16_10;
    g_screen.base = calloc((size_t)SCREEN_MAX_WIDTH * SCREEN_HEIGHT, 1);
    if (g_screen.base == NULL) {
        san_fatal("Out of memory for the screen");
    }
    screen_set_aspect(aspect);
}

void screen_shutdown(void)
{
    screen_clear_trans_tables();
    free(g_screen.base);
    g_screen.base = NULL;
    g_screen.pixels = NULL;
}

void screen_set_aspect(enum screen_aspect aspect)
{
    if ((int)aspect < 0 || aspect >= SCREEN_ASPECT_COUNT) {
        aspect = g_screen.wide;
    }
    if (aspect != SCREEN_ASPECT_4_3) {
        g_screen.wide = aspect;
    }
    g_screen.aspect = aspect;
    g_screen.out_width = g_screen.fit_4_3 && aspect == SCREEN_ASPECT_4_3
                         ? s_aspects[SCREEN_ASPECT_4_3].width : s_aspects[g_screen.wide].width;
    g_screen.width = s_aspects[aspect].width;
    g_screen.view_x = (g_screen.out_width - g_screen.width) / 2;
    g_screen.pixels = g_screen.base + g_screen.view_x;
    g_screen.origin_x = (g_screen.width - SCREEN_BASE_WIDTH) / 2;
    screen_reset_clip();
    memset(g_screen.base, 0, (size_t)g_screen.pitch * g_screen.height);
    hd_reset();
}

void screen_toggle_aspect(void)
{
    screen_set_aspect(g_screen.aspect == SCREEN_ASPECT_4_3 ? g_screen.wide : SCREEN_ASPECT_4_3);
}

/* Not in the original. The view toggle goes round the 4:3 view, the wide
 * view, and the wide view in HD (only with an HD pack); from any other
 * state it starts at the 4:3 view. The menu's HD Art setting follows. */
void screen_cycle_view(void)
{
    int wide = g_screen.aspect != SCREEN_ASPECT_4_3;

    if (!wide) {
        hd_set_enabled(0);
        screen_toggle_aspect();
    } else if (!hd_enabled() && hd_pack_count() > 0) {
        hd_set_enabled(1);
        hd_reset();
    } else {
        hd_set_enabled(0);
        screen_toggle_aspect();
    }
    g_config.hd = hd_enabled();
    /* Kept at once: a phone's app is closed without a word to it. */
    g_config.aspect = g_screen.wide;
    g_config.letterbox = g_screen.aspect == SCREEN_ASPECT_4_3;
    config_save();
}

void screen_clear(u8 colour)
{
    int y;

    if (hd_enabled()) {
        hd_fill(0, 0, g_screen.width - 1, g_screen.height - 1, colour);
        return;
    }
    for (y = 0; y < g_screen.height; y++) {
        memset(g_screen.pixels + (size_t)y * g_screen.pitch, colour, (size_t)g_screen.width);
    }
}

void screen_set_clip(int left, int top, int right, int bottom)
{
    g_screen.clip.left = SAN_MAX(left, 0);
    g_screen.clip.top = SAN_MAX(top, 0);
    g_screen.clip.right = SAN_MIN(right, g_screen.width - 1);
    g_screen.clip.bottom = SAN_MIN(bottom, g_screen.height - 1);
}

void screen_reset_clip(void)
{
    screen_set_clip(0, 0, g_screen.width - 1, g_screen.height - 1);
}

/* sntrm.exe 0x431EA0 Screen_setFlag */
void screen_set_mirror_axis(int x)
{
    g_screen.mirror_axis = x < -1 ? -1 : x;
}

/* ------------------------------------------------------------------ */
/* Blits                                                               */

/* Rectangles with exclusive right and bottom, like Win32's RECT. */
struct rect {
    int left, top, right, bottom;
};

/* sntrm.exe 0x432840 Screen_clip. A mirrored source loses its columns on
 * the opposite side. The original clips the top without checking that
 * the rectangle is still not empty; callers test that afterwards. */
static void screen_clip(struct rect *src, struct rect *dst, u32 flags, const struct screen_clip *clip)
{
    int diff;

    diff = clip->left - dst->left;
    if (diff > 0) {
        dst->left = clip->left;
        if (flags & SCREEN_FLAG_MIRROR) {
            src->right -= diff;
        } else {
            src->left += diff;
        }
    }
    diff = dst->right - clip->right - 1;
    if (diff > 0) {
        dst->right -= diff;
        if (flags & SCREEN_FLAG_MIRROR) {
            src->left += diff;
        } else {
            src->right -= diff;
        }
    }
    diff = clip->top - dst->top;
    if (diff > 0) {
        dst->top = clip->top;
        src->top += diff;
    }
    diff = dst->bottom - clip->bottom - 1;
    if (diff > 0) {
        src->bottom -= diff;
        dst->bottom -= diff;
    }
}

static const u8 *s_trans_table;     /* g_transTable_index */
static u8 *s_trans_tables;
static int s_trans_count;

/* ------------------------------------------------------------------ */
/* The HD records (hd.h). Not in the original: with the HD mode on, the
 * blits below also note, for each pixel they write, which draw it came
 * from. */

static int s_hd_block;      /* screen_hd_block */
static u32 s_hd_mask;       /* the mask of the draw (screen_draw_pixels_of) */

void screen_hd_block(int on)
{
    s_hd_block = on;
}

const u8 *screen_trans_table(int index)
{
    return index >= 0 && index < s_trans_count ? s_trans_tables + ((size_t)index << 16) : NULL;
}

/* The HD pack's entry for frame `f` of `id`, or -1 (none, or not twice
 * the frame's size). */
static int hd_entry(resource_id id, int index, const struct graphic_frame *f)
{
    int entry, w, h;

    if (!hd_enabled()) {
        return -1;
    }
    hd_log_draw(id, index, f->width, f->height);
    entry = hd_pack_find(id, index);
    if (entry >= 0) {
        hd_pack_size(entry, &w, &h);
        if (w != HD_SCALE * f->width || h != HD_SCALE * f->height) {
            entry = -1;
        }
    }
    if (entry < 0) {
        hd_note_missing(id, index);
    }
    return entry;
}

/* The draw that a blit of `src` (of a frame `fw` wide) to `dst` is, for
 * the records: pack entry `entry` if not -1, else the source colours. */
static u16 hd_draw_op(int entry, const u8 *table, struct rect src, struct rect dst, int fw, int mirror)
{
    int t = table != NULL ? (int)((table - s_trans_tables) >> 16) : -1;

    if (entry >= 0) {
        int ox = mirror ? dst.left - (fw - src.right) : dst.left - src.left;

        return hd_op(HD_IMAGE, entry, ox, dst.top - src.top, fw, mirror, t, s_hd_mask);
    }
    if (t >= 0) {
        return hd_op(HD_FLAT_TRANS, -1, 0, 0, 0, 0, t, 0);
    }
    return s_hd_block ? hd_op(HD_BLOCK, -1, 0, 0, 0, 0, -1, 0) : 0;
}

/* Pixel `at` of the output goes from `before` to `after`, drawn by `op`
 * from source colour `src`. What it covers stays as the layer under. */
static void hd_put(size_t at, u8 before, u8 after, u8 src, u16 op)
{
    struct hd_layers *l = &g_hd_layers;

    l->under[at] = l->top[at] != 0 && l->shadow[at] == before ? l->top[at] : 0;
    l->under_index[at] = before;
    l->top[at] = op;
    l->src[at] = src;
    l->shadow[at] = after;
}

/* blit with the records. */
static void blit_hd(const u8 *pixels, int pitch, struct rect src, struct rect dst,
                    u32 flags, int colorkey, int entry)
{
    int w = dst.right - dst.left;
    int h = dst.bottom - dst.top;
    int mirror = (flags & SCREEN_FLAG_MIRROR) != 0;
    const u8 *table = (flags & SCREEN_FLAG_TRANS) ? s_trans_table : NULL;
    u16 op = hd_draw_op(entry, table, src, dst, pitch, mirror);
    int keyed = colorkey || table != NULL;
    int soft = keyed && op != 0 && hd_op_alpha(op);
    int step = mirror ? -1 : 1;
    int x, y;

    for (y = 0; y < h; y++) {
        const u8 *in = pixels + (size_t)(src.top + y) * pitch + (mirror ? src.right - 1 : src.left);
        u8 *out = g_screen.pixels + (size_t)(dst.top + y) * g_screen.pitch + dst.left;
        size_t at = (size_t)(out - g_screen.base);

        for (x = 0; x < w; x++) {
            u8 c = in[x * step], before = out[x], after;

            if (c == 0 && keyed) {
                if (soft && hd_op_covers(op, dst.left + x, dst.top + y)) {
                    hd_put(at + x, before, before, 0, op);
                }
                continue;
            }
            after = table != NULL ? table[(c << 8) | before] : c;
            out[x] = after;
            hd_put(at + x, before, after, c, op);
        }
    }
}

/* Every pixel of the rectangle (inclusive) set to `colour` as a flat
 * block, for the records. */
static void hd_fill(int x0, int y0, int x1, int y1, u8 colour)
{
    u16 op = hd_op(HD_BLOCK, -1, 0, 0, 0, 0, -1, 0);
    int x, y;

    for (y = y0; y <= y1; y++) {
        u8 *out = g_screen.pixels + (size_t)y * g_screen.pitch;
        size_t at = (size_t)(out - g_screen.base);

        for (x = x0; x <= x1; x++) {
            hd_put(at + x, out[x], colour, colour, op);
            out[x] = colour;
        }
    }
}

/* sntrm.exe 0x433790 Screen_blit and the routines it calls:
 * 0x432A90 Screen_blitRaw, 0x432B40 Screen_blitRawColorKey,
 * 0x432AD0 Screen_blitMirrored, 0x432BF0 Screen_blitMirroredColorKey,
 * 0x432990 Screen_blitTransTable, 0x432A40 Screen_blitTranstableMirrored.
 * The translucent routines skip source pixels of colour 0 whatever the
 * colour key. Only colour key 0 is ever used, so `colorkey` is a flag. */
static void blit(const u8 *pixels, int pitch, struct rect src, struct rect dst,
                 u32 flags, int colorkey, int entry)
{
    int w = dst.right - dst.left;
    int h = dst.bottom - dst.top;
    int mirror = (flags & SCREEN_FLAG_MIRROR) != 0;
    const u8 *table = (flags & SCREEN_FLAG_TRANS) ? s_trans_table : NULL;
    int x, y;

    if (w <= 0 || h <= 0 || src.right <= src.left || src.bottom <= src.top) {
        return;
    }
    if (hd_enabled()) {
        blit_hd(pixels, pitch, src, dst, flags, colorkey, entry);
        return;
    }
    for (y = 0; y < h; y++) {
        const u8 *in = pixels + (size_t)(src.top + y) * pitch;
        u8 *out = g_screen.pixels + (size_t)(dst.top + y) * g_screen.pitch + dst.left;
        int step = 1;

        if (mirror) {
            /* The leftmost output column is the rightmost source column. */
            in += src.right - 1;
            step = -1;
        } else {
            in += src.left;
        }
        if (table != NULL) {
            for (x = 0; x < w; x++) {
                u8 c = in[x * step];

                if (c != 0) {
                    out[x] = table[(c << 8) | out[x]];
                }
            }
        } else if (colorkey) {
            for (x = 0; x < w; x++) {
                u8 c = in[x * step];

                if (c != 0) {
                    out[x] = c;
                }
            }
        } else if (!mirror) {
            memcpy(out, in, (size_t)w);
        } else {
            for (x = 0; x < w; x++) {
                out[x] = in[-x];
            }
        }
    }
}

/* Where frame `f` of graphic `id` lands for a draw at (x, y), with the
 * mirroring of Screen_drawCore (0x434C00). Returns 0 when nothing shows. */
static int frame_rects(resource_id id, const struct graphic_frame *f, int x, int y, u32 flags,
                       struct rect *src, struct rect *dst)
{
    dst->left = x + f->x;
    if (flags & SCREEN_FLAG_MIRROR) {
        if (g_screen.mirror_axis == -1) {
            /* Turned inside the graphic's max width when its low flag
             * nibble says so. */
            if ((graphic_flags(id) & 0x0F) >= 2) {
                dst->left = x + graphic_max_width(id) - f->width - f->x;
            }
        } else {
            dst->left += 2 * (g_screen.mirror_axis - f->width / 2 - f->x);
        }
    }
    dst->top = y + f->y;
    dst->right = dst->left + f->width;
    dst->bottom = dst->top + f->height;
    src->left = 0;
    src->top = 0;
    src->right = f->width;
    src->bottom = f->height;
    screen_clip(src, dst, flags, &g_screen.clip);
    return src->bottom > src->top && src->right > src->left;
}

/* A 1 bit mask resource: u32 height, u32 width, then rows of width / 8
 * bytes, the leftmost pixel in bit 0. Checked against the masks of scenes
 * 5 and 6, whose widths are all multiples of 8. */
struct mask {
    const u8 *bits;
    int width, height, pitch;
};

static int mask_get(resource_id id, struct mask *m)
{
    u32 size;
    const u8 *data = resource_get(id, &size);

    if (size < 8) {
        return 0;
    }
    m->height = (int)rd_u32(data);
    m->width = (int)rd_u32(data + 4);
    m->pitch = m->width / 8;
    m->bits = data + 8;
    if (m->width <= 0 || m->height <= 0 || (u32)m->pitch * (u32)m->height > size - 8) {
        return 0;
    }
    return 1;
}

/* sntrm.exe 0x434380 Screen_blitMasked and 0x432CF0 Screen_bltMasked. The
 * original splits the frame into the parts left, right, above and below
 * the mask, which it blits with the colour key, and the part over the
 * mask, where a set bit hides the pixel. Testing each pixel against the
 * mask's rectangle does the same. Translucency is not applied on this
 * path, as in the original. */
static void blit_masked(const u8 *pixels, int pitch, struct rect src, struct rect dst,
                        u32 flags, const struct mask *m, const struct rect *mdst, int mx, int my,
                        int entry)
{
    int w = dst.right - dst.left;
    int h = dst.bottom - dst.top;
    int mirror = (flags & SCREEN_FLAG_MIRROR) != 0;
    int hd = hd_enabled();
    u16 op = hd ? hd_draw_op(entry, NULL, src, dst, pitch, mirror) : 0;
    int soft = op != 0 && hd_op_alpha(op);
    int x, y;

    for (y = 0; y < h; y++) {
        int sy = dst.top + y;
        const u8 *in = pixels + (size_t)(src.top + y) * pitch + (mirror ? src.right - 1 : src.left);
        u8 *out = g_screen.pixels + (size_t)sy * g_screen.pitch + dst.left;
        int in_rows = sy >= mdst->top && sy < mdst->bottom;
        const u8 *row = in_rows ? m->bits + (size_t)(sy - my) * m->pitch : NULL;

        for (x = 0; x < w; x++) {
            int sx = dst.left + x;
            u8 c = mirror ? in[-x] : in[x];

            if (in_rows && sx >= mdst->left && sx < mdst->right) {
                int bx = sx - mx;

                if ((row[bx >> 3] >> (bx & 7)) & 1) {
                    continue;
                }
            }
            if (c == 0) {
                if (soft && hd_op_covers(op, sx, sy)) {
                    hd_put((size_t)(out + x - g_screen.base), out[x], out[x], 0, op);
                }
                continue;
            }
            if (hd) {
                hd_put((size_t)(out + x - g_screen.base), out[x], c, c, op);
            }
            out[x] = c;
        }
    }
}

/* sntrm.exe 0x434C00 Screen_drawCore */
static int draw_core(resource_id id, int index, int x, int y, u32 flags,
                     resource_id mask_id, int mask_x, int mask_y, int colorkey)
{
    struct graphic_frame f;
    struct rect src, dst;

    int entry;

    if (!graphic_frame(id, index, &f)) {
        return 0;
    }
    if (!frame_rects(id, &f, x, y, flags, &src, &dst)) {
        return 0;
    }
    entry = hd_entry(id, index, &f);
    if (mask_id != 0) {
        struct mask m;
        struct rect msrc, mdst;

        if (!mask_get(mask_id, &m)) {
            return 0;
        }
        mdst.left = mask_x;
        mdst.top = mask_y;
        mdst.right = mask_x + m.width;
        mdst.bottom = mask_y + m.height;
        msrc.left = 0;
        msrc.top = 0;
        msrc.right = m.width;
        msrc.bottom = m.height;
        screen_clip(&msrc, &mdst, 0, &g_screen.clip);
        if (!(dst.right <= mdst.left || dst.left >= mdst.right
              || dst.top >= mdst.bottom || dst.bottom <= mdst.top)) {
            blit_masked(f.pixels, f.width, src, dst, flags, &m, &mdst, mask_x, mask_y, entry);
            return 1;
        }
    }
    blit(f.pixels, f.width, src, dst, flags, colorkey, entry);
    return 1;
}

/* Not in the original: frame `f` drawn from other pixels of its size
 * (colour 0 left out), through translucency table `table` if it is not
 * -1. */
int screen_draw_pixels(const struct graphic_frame *f, const u8 *pixels, int x, int y, int table)
{
    return screen_draw_pixels_of(0, -1, f, pixels, x, y, table);
}

int screen_draw_pixels_of(resource_id id, int index, const struct graphic_frame *f, const u8 *pixels,
                          int x, int y, int table)
{
    int entry = -1;
    const u8 *saved = s_trans_table;
    struct rect src, dst;
    u32 flags = 0;

    dst.left = x + f->x;
    dst.top = y + f->y;
    dst.right = dst.left + f->width;
    dst.bottom = dst.top + f->height;
    src.left = 0;
    src.top = 0;
    src.right = f->width;
    src.bottom = f->height;
    screen_clip(&src, &dst, 0, &g_screen.clip);
    if (src.bottom <= src.top || src.right <= src.left) {
        return 0;
    }
    if (table >= 0) {
        screen_select_trans_table(table);
        if (s_trans_table != NULL) {
            flags = SCREEN_FLAG_TRANS;
        }
    }
    if (id != 0) {
        entry = hd_entry(id, index, f);
        if (entry >= 0) {
            s_hd_mask = hd_mask(entry, pixels, f->width, f->height);
            if (s_hd_mask == 0) {
                entry = -1;
            }
        }
    }
    blit(pixels, f->width, src, dst, flags, 1, entry);
    s_hd_mask = 0;
    s_trans_table = saved;
    return 1;
}

/* Not in the original: as screen_draw_pixels, with mask `mask_id` at
 * (mask_x, mask_y) hiding the pixels under its set bits (as
 * screen_draw_masked). */
int screen_draw_pixels_masked(const struct graphic_frame *f, const u8 *pixels, int x, int y,
                              resource_id mask_id, int mask_x, int mask_y)
{
    struct rect src, dst, msrc, mdst;
    struct mask m;

    dst.left = x + f->x;
    dst.top = y + f->y;
    dst.right = dst.left + f->width;
    dst.bottom = dst.top + f->height;
    src.left = 0;
    src.top = 0;
    src.right = f->width;
    src.bottom = f->height;
    screen_clip(&src, &dst, 0, &g_screen.clip);
    if (src.bottom <= src.top || src.right <= src.left) {
        return 0;
    }
    if (!mask_get(mask_id, &m)) {
        blit(pixels, f->width, src, dst, 0, 1, -1);
        return 1;
    }
    mdst.left = mask_x;
    mdst.top = mask_y;
    mdst.right = mask_x + m.width;
    mdst.bottom = mask_y + m.height;
    msrc.left = 0;
    msrc.top = 0;
    msrc.right = m.width;
    msrc.bottom = m.height;
    screen_clip(&msrc, &mdst, 0, &g_screen.clip);
    blit_masked(pixels, f->width, src, dst, 0, &m, &mdst, mask_x, mask_y, -1);
    return 1;
}

/* Not in the original: a fixed 640 x 480 screen was drawn at the 4:3
 * middle in this frame (since the draw queue was cleared or the last
 * frame was shown), so the sprites drawn against its edges are its own,
 * not a scene's actors. */
static int s_fixed_shown;

/* Not in the original: a fixed 640 x 480 screen drawn at the 4:3
 * middle of a wide view gets its extension art at its sides. */
static void sides(resource_id id, int index, int x, int y, int opaque)
{
    struct graphic_frame f;

    if (x == g_screen.origin_x && g_screen.origin_x > 0 && y == 0 && graphic_frame(id, index, &f)
        && f.width == SCREEN_BASE_WIDTH && f.height == SCREEN_HEIGHT) {
        s_fixed_shown = 1;
        extension_shots_seen(id, index, opaque);
        extension_draw(id, index, x, y, f.width);
    }
}

/* Not in the original: in a wide view, a sprite of a fixed screen whose
 * frame is cut at the 4:3 middle's left or right edge (it covers column
 * 0 or 639 of the 640) gets its extension strips beside it, drawn as the
 * sprite is (colour key, translucency), so they keep its place in the
 * draw order. A mirrored sprite would turn its strips round: it gets
 * none. Returns the edges it touches (1 left, 2 right). */
static int sprite_sides(resource_id id, int index, int x, int y, u32 flags, int colorkey, int draw)
{
    struct graphic_frame f;
    struct extension_strips s;
    struct rect src, dst;
    int left, right, view_left = g_screen.origin_x, view_right = g_screen.origin_x + SCREEN_BASE_WIDTH;
    int edges = 0;

    if (!s_fixed_shown || g_screen.origin_x <= 0 || (flags & SCREEN_FLAG_MIRROR)
        || !graphic_frame(id, index, &f)
        || (f.width == SCREEN_BASE_WIDTH && f.height == SCREEN_HEIGHT)) {
        return 0;
    }
    left = x + f.x;
    right = left + f.width;
    if (left <= view_left && right > view_left) {
        edges |= 1;
    }
    if (left < view_right && right >= view_right) {
        edges |= 2;
    }
    if (edges == 0 || !draw || !extension_strips(id, index, &s) || s.height < f.height) {
        return edges;
    }
    src.left = 0;
    src.top = 0;
    src.bottom = s.height;
    dst.top = y + f.y;
    dst.bottom = dst.top + s.height;
    if ((edges & 1) && s.left_width > 0) {
        struct rect a = src, b = dst;

        a.right = s.left_width;
        b.right = left + s.left_inset;
        b.left = b.right - s.left_width;
        screen_clip(&a, &b, 0, &g_screen.clip);
        blit(s.left, s.left_width, a, b, flags, colorkey, -1);
    }
    if ((edges & 2) && s.right_width > 0) {
        struct rect a = src, b = dst;

        a.right = s.right_width;
        b.left = right - s.right_inset;
        b.right = b.left + s.right_width;
        screen_clip(&a, &b, 0, &g_screen.clip);
        blit(s.right, s.right_width, a, b, flags, colorkey, -1);
    }
    return edges;
}

/* A draw of a frame: its sides in a wide view, and what
 * --extension-sprites notes before it is drawn. */
static void sprite_seen(resource_id id, int index, int x, int y, u32 flags)
{
    int edges = sprite_sides(id, index, x, y, flags, 0, 0);

    if (edges) {
        extension_shots_sprite(id, index, x - g_screen.origin_x, y, edges);
    }
}

/* sntrm.exe 0x434F40 Screen_draw */
int screen_draw(resource_id id, int index, int x, int y, u32 flags)
{
    int drawn;

    sprite_seen(id, index, x, y, flags);
    drawn = draw_core(id, index, x, y, flags, 0, 0, 0, 1);
    if (drawn) {
        sides(id, index, x, y, 0);
        sprite_sides(id, index, x, y, flags, 1, 1);
    }
    return drawn;
}

/* sntrm.exe 0x434FD0 Screen_drawNoColorKey */
int screen_draw_opaque(resource_id id, int index, int x, int y, u32 flags)
{
    int drawn;

    sprite_seen(id, index, x, y, flags);
    drawn = draw_core(id, index, x, y, flags, 0, 0, 0, 0);
    if (drawn) {
        sides(id, index, x, y, 1);
        sprite_sides(id, index, x, y, flags, 0, 1);
    }
    return drawn;
}

/* sntrm.exe 0x434F80 Screen_drawTrans */
int screen_draw_trans(resource_id id, int index, int x, int y, u32 flags, int table)
{
    const u8 *saved = s_trans_table;
    int result;

    screen_select_trans_table(table);
    if (s_trans_table == NULL) {
        flags &= ~SCREEN_FLAG_TRANS;
    } else {
        flags |= SCREEN_FLAG_SOFTWARE | SCREEN_FLAG_TRANS;
    }
    result = screen_draw(id, index, x, y, flags);
    s_trans_table = saved;
    return result;
}

/* sntrm.exe 0x435010 Screen_drawDest */
int screen_draw_masked(resource_id id, int index, int x, int y,
                       resource_id mask, int mask_x, int mask_y, u32 flags)
{
    return draw_core(id, index, x, y, flags, mask, mask_x, mask_y, 1);
}

/* sntrm.exe 0x4348F0 Screen_addGraphicToQueueCrossFade with 0x4329E0
 * Screen_blitCrossfade: dst = table[frame << 8 | under], where `under` is
 * read from frame 0 of graphic `under` at the screen position plus
 * (under_x, under_y). The original does not clip the read from `under`;
 * here pixels outside it count as 0. */
int screen_draw_crossfade(resource_id id, int index, int x, int y,
                          resource_id under, int under_x, int under_y,
                          int colorkey, int table)
{
    const u8 *saved = s_trans_table;
    struct graphic_frame f, u;
    struct rect src, dst;
    int w, h, i, j, hd = hd_enabled();
    u16 top_op = 0, under_op = 0;

    (void)colorkey;     /* the blend skips colour 0 whatever the key */
    if (!graphic_frame(id, index, &f) || !graphic_frame(under, 0, &u)) {
        return 0;
    }
    dst.left = x + f.x;
    dst.top = y + f.y;
    dst.right = dst.left + f.width;
    dst.bottom = dst.top + f.height;
    src.left = 0;
    src.top = 0;
    src.right = f.width;
    src.bottom = f.height;
    screen_clip(&src, &dst, 0, &g_screen.clip);
    screen_select_trans_table(table);
    if (s_trans_table == NULL || src.bottom <= src.top || src.right <= src.left) {
        s_trans_table = saved;
        return 1;
    }
    w = dst.right - dst.left;
    h = dst.bottom - dst.top;
    if (hd) {
        /* The records: the frame translucent over the HD image of
         * `under`, placed where the blend reads it. */
        int under_entry = hd_entry(under, 0, &u);

        top_op = hd_draw_op(hd_entry(id, index, &f), s_trans_table, src, dst, f.width, 0);
        under_op = under_entry >= 0 ? hd_op(HD_IMAGE, under_entry, -under_x, -under_y, u.width, 0, -1, 0)
                                    : 0;
    }
    for (j = 0; j < h; j++) {
        const u8 *in = f.pixels + (size_t)(src.top + j) * f.width + src.left;
        u8 *out = g_screen.pixels + (size_t)(dst.top + j) * g_screen.pitch + dst.left;
        int uy = under_y + dst.top + j;

        for (i = 0; i < w; i++) {
            int ux = under_x + dst.left + i;
            u8 b = 0;

            if (in[i] == 0) {
                continue;
            }
            if (ux >= 0 && ux < u.width && uy >= 0 && uy < u.height) {
                b = u.pixels[(size_t)uy * u.width + ux];
            }
            out[i] = s_trans_table[(in[i] << 8) | b];
            if (hd) {
                size_t at = (size_t)(out + i - g_screen.base);

                hd_put(at, b, out[i], in[i], top_op);
                g_hd_layers.under[at] = under_op;
            }
        }
    }
    s_trans_table = saved;
    return 1;
}

void screen_draw_frame_region(resource_id id, int index, int src_x, int src_y,
                              int w, int h, int x, int y)
{
    struct graphic_frame f;
    const struct graphic_frame *frame = &f;
    struct rect src, dst;

    if (!graphic_frame(id, index, &f)) {
        return;
    }

    /* Keep the region inside the frame first. */
    if (src_x < 0) { x -= src_x; w += src_x; src_x = 0; }
    if (src_y < 0) { y -= src_y; h += src_y; src_y = 0; }
    w = SAN_MIN(w, frame->width - src_x);
    h = SAN_MIN(h, frame->height - src_y);
    if (w <= 0 || h <= 0) {
        return;
    }
    src.left = src_x;
    src.top = src_y;
    src.right = src_x + w;
    src.bottom = src_y + h;
    dst.left = x;
    dst.top = y;
    dst.right = x + w;
    dst.bottom = y + h;
    screen_clip(&src, &dst, 0, &g_screen.clip);
    blit(frame->pixels, frame->width, src, dst, 0, 0, hd_entry(id, index, frame));
}

void screen_draw_line(int x0, int y0, int x1, int y1, u8 colour)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;

    for (;;) {
        if (x0 >= g_screen.clip.left && x0 <= g_screen.clip.right && y0 >= g_screen.clip.top
            && y0 <= g_screen.clip.bottom) {
            if (hd_enabled()) {
                hd_fill(x0, y0, x0, y0, colour);
            }
            g_screen.pixels[(size_t)y0 * g_screen.pitch + x0] = colour;
        }
        if (x0 == x1 && y0 == y1) {
            break;
        }
        e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* sntrm.exe 0x436320 Screen_fillRect */
void screen_fill_rect(int x, int y, int w, int h, u8 colour)
{
    int x0 = SAN_MAX(x, g_screen.clip.left);
    int y0 = SAN_MAX(y, g_screen.clip.top);
    int x1 = SAN_MIN(x + w - 1, g_screen.clip.right);
    int y1 = SAN_MIN(y + h - 1, g_screen.clip.bottom);
    int row;

    if (hd_enabled()) {
        hd_fill(x0, y0, x1, y1, colour);
        return;
    }
    for (row = y0; row <= y1 && x1 >= x0; row++) {
        memset(g_screen.pixels + (size_t)row * g_screen.pitch + x0, colour, (size_t)(x1 - x0 + 1));
    }
}

/* ------------------------------------------------------------------ */
/* Translucency tables                                                 */

/* sntrm.exe 0x433700 Screen_clearTransTables */
void screen_clear_trans_tables(void)
{
    free(s_trans_tables);
    s_trans_tables = NULL;
    s_trans_table = NULL;
    s_trans_count = 0;
}

/* sntrm.exe 0x433640 Screen_setupTransTables. The original aligns its
 * buffer to 64 KB so it can index a table with a register's low word. */
void screen_setup_trans_tables(int count, const resource_id *ids)
{
    int i;

    if (count <= 0) {
        screen_clear_trans_tables();
        return;
    }
    if (count != s_trans_count) {
        screen_clear_trans_tables();
    }
    s_trans_count = count;
    if (s_trans_tables == NULL) {
        s_trans_tables = malloc((size_t)count << 16);
        if (s_trans_tables == NULL) {
            san_fatal("Out of memory for %d translucency tables", count);
        }
        s_trans_table = s_trans_tables;
    }
    for (i = 0; i < count; i++) {
        u32 size;
        const u8 *data = resource_get(ids[i], &size);

        if (size < 65536) {
            san_fatal("Resource %08X is not a translucency table", (unsigned)ids[i]);
        }
        memcpy(s_trans_tables + ((size_t)i << 16), data, 65536);
    }
}

/* sntrm.exe 0x433750 Screen_selectTransTable */
int screen_select_trans_table(int index)
{
    if (index < 0 || index >= s_trans_count) {
        return 0;
    }
    s_trans_table = s_trans_tables + ((size_t)index << 16);
    return 1;
}

int screen_trans_table_count(void)
{
    return s_trans_count;
}

/* ------------------------------------------------------------------ */
/* Draw queue                                                          */

enum {
    QUEUE_GRAPHIC = 1,
    QUEUE_MASKED = 5
};

struct queue_item {
    int type;
    resource_id id, mask;
    int index, x, y;
    u32 flags;
    int table;      /* QUEUE_GRAPHIC: table + 1, or 0 */
    int mask_x, mask_y;
    int next;       /* -1 at the end of a priority */
};

static struct queue_item s_queue[SCREEN_QUEUE_ITEMS];
static int s_queue_count;
static int s_queue_first[SCREEN_QUEUE_PRIORITIES];
static int s_queue_last[SCREEN_QUEUE_PRIORITIES];
static int s_queue_high;    /* highest priority used, + 1 */

/* sntrm.exe 0x4300B0 Screen_clearGraphicsInQueue */
void screen_queue_clear(void)
{
    int i;

    s_fixed_shown = 0;      /* a new frame: its fixed screen, if any, is still to come */

    for (i = 0; i < s_queue_high; i++) {
        s_queue_first[i] = -1;
    }
    if (s_queue_high == 0) {
        for (i = 0; i < SCREEN_QUEUE_PRIORITIES; i++) {
            s_queue_first[i] = -1;
        }
    }
    s_queue_count = 0;
    s_queue_high = 0;
}

/* sntrm.exe 0x4301A0 Screen_createQueueItem. The original has no bound
 * check on either value. */
static struct queue_item *queue_new(int priority)
{
    struct queue_item *item;
    int n;

    if (s_queue_count >= SCREEN_QUEUE_ITEMS) {
        san_log("draw queue full\n");
        return NULL;
    }
    priority = SAN_CLAMP(priority, 0, SCREEN_QUEUE_PRIORITIES - 1);
    n = s_queue_count++;
    item = &s_queue[n];
    memset(item, 0, sizeof(*item));
    item->next = -1;
    if (priority >= s_queue_high) {
        int i;

        for (i = s_queue_high; i <= priority; i++) {
            s_queue_first[i] = -1;
        }
        s_queue_high = priority + 1;
    }
    if (s_queue_first[priority] == -1) {
        s_queue_first[priority] = n;
    } else {
        s_queue[s_queue_last[priority]].next = n;
    }
    s_queue_last[priority] = n;
    return item;
}

/* sntrm.exe 0x430140 Screen_addGraphicToQueue */
void screen_queue_add(resource_id id, int index, int x, int y, u32 flags, int table, int priority)
{
    struct queue_item *item = queue_new(priority);

    if (item == NULL) {
        return;
    }
    item->type = QUEUE_GRAPHIC;
    item->id = id;
    item->index = index;
    item->x = x;
    item->y = y;
    item->flags = flags;
    item->table = table;
}

/* sntrm.exe 0x4301F0 Screen_addGraphicToQueueMasked */
void screen_queue_add_masked(resource_id id, int index, int x, int y, resource_id mask,
                             int mask_x, int mask_y, u32 flags, int priority)
{
    struct queue_item *item = queue_new(priority);

    if (item == NULL) {
        return;
    }
    item->type = QUEUE_MASKED;
    item->id = id;
    item->index = index;
    item->x = x;
    item->y = y;
    item->flags = flags;
    item->mask = mask;
    item->mask_x = mask_x;
    item->mask_y = mask_y;
}

/* sntrm.exe 0x4300F0 Screen_drawGraphicsInQueue with the callback
 * 0x40F510 Screen_drawGraphicsInQueueCallback. The original draws
 * translucent items opaque when the performance setting is 1 or less;
 * they are always translucent here. */
void screen_queue_draw(void)
{
    int p, i;

    for (p = s_queue_high - 1; p >= 0; p--) {
        for (i = s_queue_first[p]; i != -1; i = s_queue[i].next) {
            const struct queue_item *item = &s_queue[i];

            if (item->type == QUEUE_GRAPHIC) {
                if (item->table > 0) {
                    screen_draw_trans(item->id, item->index, item->x, item->y, item->flags,
                                      item->table - 1);
                } else {
                    screen_draw(item->id, item->index, item->x, item->y, item->flags);
                }
            } else if (item->type == QUEUE_MASKED) {
                screen_draw_masked(item->id, item->index, item->x, item->y, item->mask,
                                   item->mask_x, item->mask_y, item->flags);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Palette                                                             */

static struct {
    int running;
    int step, steps, ms;
    u32 next_tick;
    u8 from[256 * 3], to[256 * 3];
} s_fade;

void screen_set_palette(const u8 *rgb)
{
    memcpy(g_screen.palette, rgb, sizeof(g_screen.palette));
    g_screen.palette_dirty = 1;
}

int screen_load_palette(resource_id id)
{
    u8 rgb[256 * 3];

    memcpy(rgb, g_screen.palette, sizeof(rgb));
    if (!graphic_palette(id, rgb)) {
        return 0;
    }
    screen_fade_stop();
    screen_set_palette(rgb);
    screen_gamma_level(id);
    hd_note_palette(id);
    return 1;
}

/* sntrm.exe 0x415360 Screen_setGammaLevel: with the gamma setting on,
 * the palette of `id` brightened (Screen_setPaletteGamma) over the one
 * now. The original calls it after nearly every Screen_setPalette (the
 * scenes, their areas, the puzzles, encounters, titles, the menu), so
 * screen_load_palette does it here. Its second form, a raw palette with
 * id 0, is never used: every caller gives an id. */
void screen_gamma_level(resource_id id)
{
    u8 rgb[256 * 3];

    if (g_config.gamma <= 0) {
        return;
    }
    memcpy(rgb, g_screen.palette, sizeof(rgb));
    screen_palette_gamma(id, g_config.gamma, rgb);
    screen_set_palette(rgb);
}

/* sntrm.exe 0x4153F0 Screen_setPaletteGamma. Every channel is scaled so
 * that the brightest one moves `level` / 63 of the way to full. Like the
 * original, it covers entries 0 to 254 from the start of the block and
 * ignores the block's first entry and count. */
void screen_palette_gamma(resource_id id, int level, u8 *rgb)
{
    int count, first, i, c;
    const u8 *pal = graphic_palette_data(id, &count, &first);

    if (pal == NULL) {
        return;
    }
    pal += 4;
    for (i = 0; i < 255 && i < count; i++) {
        const u8 *in = pal + 3 * i;
        int top = SAN_MAX(SAN_MAX(in[0], in[1]), in[2]);
        int scaled = top + (level * (63 - top) + 31) / 63;

        if (scaled == 0) {
            continue;
        }
        for (c = 0; c < 3; c++) {
            if (in[c] != 0) {
                rgb[3 * i + c] = (u8)(4 * ((top >> 1) + in[c] * scaled) / top);
            }
        }
    }
}

/* One step of the fades: from + step * (to - from) / (steps + 1), with
 * C's truncating division, as the original. */
static void fade_step(const u8 *from, const u8 *to, int step, int steps)
{
    u8 rgb[256 * 3];
    int i;

    for (i = 0; i < 256 * 3; i++) {
        rgb[i] = (u8)(from[i] + step * (to[i] - from[i]) / (steps + 1));
    }
    screen_set_palette(rgb);
}

/* sntrm.exe 0x432460 Screen_palette_doFade. The target is the current
 * palette with the block of `id` laid over it, then brightened by the
 * gamma level. The thread did steps + 1 steps; the last one
 * lands on the target. */
void screen_fade_to_palette(resource_id id, int steps, int ms)
{
    u8 to[256 * 3];

    memcpy(to, g_screen.palette, sizeof(to));
    if (!graphic_palette(id, to) || steps <= 0 || ms < 0) {
        return;
    }
    /* The original brightens the target even at level 0, where its
     * rounding lifts each channel by 1 or 2 of 255: not done at 0, so
     * that the fades land on the palette as stored. */
    if (g_config.gamma > 0) {
        screen_palette_gamma(id, g_config.gamma, to);
    }
    memcpy(s_fade.from, g_screen.palette, sizeof(s_fade.from));
    memcpy(s_fade.to, to, sizeof(s_fade.to));
    hd_note_palette(id);
    s_fade.step = 1;
    s_fade.steps = steps;
    s_fade.ms = ms;
    s_fade.next_tick = platform_ticks();
    s_fade.running = 1;
}

int screen_fade_running(void)
{
    return s_fade.running;
}

void screen_fade_stop(void)
{
    s_fade.running = 0;
}

static void fade_update(void)
{
    u32 now = platform_ticks();

    while (s_fade.running && (s32)(now - s_fade.next_tick) >= 0) {
        fade_step(s_fade.from, s_fade.to, s_fade.step, s_fade.steps);
        s_fade.next_tick += (u32)s_fade.ms;
        if (++s_fade.step > s_fade.steps + 1) {
            s_fade.running = 0;
        }
    }
}

/* sntrm.exe 0x4322E0 Screen_paletteFade */
void screen_fade_to_colour(int index, int steps, int ms)
{
    u8 from[256 * 3], to[256 * 3];
    int i;

    if (index < 0 || index > 255 || ms < 0 || steps <= 0) {
        return;
    }
    screen_fade_stop();
    memcpy(from, g_screen.palette, sizeof(from));
    for (i = 0; i < 256; i++) {
        memcpy(to + 3 * i, from + 3 * index, 3);
    }
    for (i = 1; i <= steps + 1; i++) {
        fade_step(from, to, i, steps);
        screen_present();
        platform_delay((u32)ms);
    }
}

/* sntrm.exe 0x4071D0 Screen_makeGreyPalette: each entry becomes
 * (r + g + b) * 4 / 3 of its 6 bit values, into `rgb` (the rest of
 * `rgb` is left). The original covers 256 entries from the start of the
 * block. */
void screen_grey_of(resource_id id, u8 *rgb)
{
    int count, first, i;
    const u8 *pal = graphic_palette_data(id, &count, &first);

    if (pal == NULL) {
        return;
    }
    for (i = 0; i < count && i < 256; i++) {
        const u8 *in = pal + 4 + 3 * i;
        u8 grey = (u8)((in[0] + in[1] + in[2]) * 4 / 3);

        rgb[3 * i] = rgb[3 * i + 1] = rgb[3 * i + 2] = grey;
    }
}

void screen_grey_palette(resource_id id)
{
    u8 rgb[256 * 3];

    memcpy(rgb, g_screen.palette, sizeof(rgb));
    screen_grey_of(id, rgb);
    screen_fade_stop();
    screen_set_palette(rgb);
}

/* ------------------------------------------------------------------ */

/* Presents the whole output, bars included. */
void screen_present(void)
{
    static int presented_width;

    s_fixed_shown = 0;
    fade_update();
    if (presented_width != g_screen.out_width) {
        platform_video_set_mode(g_screen.out_width, g_screen.height);
        presented_width = g_screen.out_width;
    }
    if (hd_enabled()) {
        int w, h, pitch;
        const u32 *frame;

        static int bench = -1, count;
        static u32 spent;
        u32 start = platform_ticks();

        hd_compose();
        frame = hd_frame(&w, &h, &pitch);
        platform_video_present_rgb(frame, w, h, pitch);
        if (bench < 0) {
            bench = getenv("SANITARIUM_HD_BENCH") != NULL;
        }
        if (bench) {
            /* The time of a whole present, composition and backend. */
            spent += platform_ticks() - start;
            if (++count == 100) {
                printf("HD present: %.2f ms a frame, composition %d us\n", spent / 100.0,
                       hd_compose_time_us());
                spent = 0;
                count = 0;
            }
        }
        return;
    }
    if (g_screen.palette_dirty) {
        platform_video_set_palette(g_screen.palette);
        g_screen.palette_dirty = 0;
    }
    platform_video_present(g_screen.base, g_screen.pitch);
}

int screen_write_ppm(const char *path)
{
    FILE *f;
    int x, y;

    if (hd_enabled()) {
        return hd_write_ppm(path);
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    fprintf(f, "P6\n%d %d\n255\n", g_screen.out_width, g_screen.height);
    for (y = 0; y < g_screen.height; y++) {
        const u8 *row = g_screen.base + (size_t)y * g_screen.pitch;

        for (x = 0; x < g_screen.out_width; x++) {
            fwrite(&g_screen.palette[3 * row[x]], 3, 1, f);
        }
    }
    return fclose(f) == 0;
}
