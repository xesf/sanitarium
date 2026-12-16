/*
 * graphic.c - D3GR graphic resources (see graphic.h).
 *
 * The original copied every frame into a DirectDraw surface on first use
 * (GraphicCache_getSurface, sntrm.exe 0x433E10). Frames are drawn straight
 * from the resource bytes here, so there is no surface cache.
 */

#include <string.h>

#include "graphic.h"

#define D3GR_HEADER_SIZE 0x1C
#define D3GR_FRAME_HEADER_SIZE 16

/* The header's fields and a frame's (see graphic.h). */
enum {
    D3GR_FLAGS = 0x04,
    D3GR_FRAME_BASE = 0x08,
    D3GR_PALETTE = 0x0C,
    D3GR_HOTSPOTS = 0x10,
    D3GR_FRAME_COUNT = 0x18,
    D3GR_MAX_WIDTH = 0x1A
};

enum {
    FRAME_FLAGS = 0x04,
    FRAME_X = 0x08,
    FRAME_Y = 0x0A,
    FRAME_HEIGHT = 0x0C,
    FRAME_WIDTH = 0x0E
};

static const u8 *graphic_data(resource_id id, u32 *size)
{
    const u8 *data = resource_get(id, size);

    if (*size < D3GR_HEADER_SIZE || memcmp(data, "D3GR", 4) != 0) {
        san_fatal("Resource %08X is not a graphic", (unsigned)id);
    }
    return data;
}

int graphic_is_valid(resource_id id)
{
    u32 size;
    const u8 *data = resource_try_get(id, &size);

    return data != NULL && size >= D3GR_HEADER_SIZE && memcmp(data, "D3GR", 4) == 0;
}

u32 graphic_flags(resource_id id)
{
    u32 size;

    return rd_u32(graphic_data(id, &size) + D3GR_FLAGS);
}

/* sntrm.exe 0x4327D0 GraphicResource_getFrameCount */
int graphic_frame_count(resource_id id)
{
    u32 size;

    return rd_u16(graphic_data(id, &size) + D3GR_FRAME_COUNT);
}

int graphic_max_width(resource_id id)
{
    u32 size;

    return rd_u16(graphic_data(id, &size) + D3GR_MAX_WIDTH);
}

/* sntrm.exe 0x4327F0 GraphicResource_getFrameData */
int graphic_frame(resource_id id, int index, struct graphic_frame *out)
{
    u32 size;
    const u8 *data = graphic_data(id, &size);
    int count = rd_u16(data + D3GR_FRAME_COUNT);
    u32 offset;
    const u8 *frame;

    memset(out, 0, sizeof(*out));
    if (index < 0 || index >= count) {
        return 0;
    }
    if (D3GR_HEADER_SIZE + 4 * (u32)(index + 1) > size) {
        san_fatal("Graphic %08X: frame table out of range", (unsigned)id);
    }
    offset = rd_u32(data + D3GR_FRAME_BASE) + rd_u32(data + D3GR_HEADER_SIZE + 4 * index);
    if (offset > size || size - offset < D3GR_FRAME_HEADER_SIZE) {
        san_fatal("Graphic %08X: frame %d out of range", (unsigned)id, index);
    }
    frame = data + offset;
    out->flags = rd_u32(frame + FRAME_FLAGS);
    out->x = rd_s16(frame + FRAME_X);
    out->y = rd_s16(frame + FRAME_Y);
    out->height = rd_u16(frame + FRAME_HEIGHT);
    out->width = rd_u16(frame + FRAME_WIDTH);
    out->pixels = frame + D3GR_FRAME_HEADER_SIZE;
    if ((u32)out->width * (u32)out->height > size - offset - D3GR_FRAME_HEADER_SIZE) {
        san_fatal("Graphic %08X: frame %d pixels out of range", (unsigned)id, index);
    }
    return 1;
}

/* sntrm.exe 0x432770 Cursor_getHotspot */
void graphic_hotspot(resource_id id, int index, int *x, int *y)
{
    u32 size;
    const u8 *data;
    u32 offset;

    *x = 0;
    *y = 0;
    if (id == 0) {
        return;
    }
    data = graphic_data(id, &size);
    if (!(rd_u32(data + D3GR_FLAGS) & GRAPHIC_FLAG_HOTSPOTS) || index < 0
        || index >= rd_u16(data + D3GR_FRAME_COUNT)) {
        return;
    }
    offset = rd_u32(data + D3GR_HOTSPOTS) + 2 * (u32)index;
    if (offset + 2 > size) {
        return;
    }
    *x = data[offset];
    *y = data[offset + 1];
}

/* sntrm.exe 0x432280 Screen_getPaletteData */
const u8 *graphic_palette_data(resource_id id, int *count, int *first)
{
    u32 size;
    const u8 *data = graphic_data(id, &size);
    u32 offset;

    if ((rd_u32(data + D3GR_FLAGS) & GRAPHIC_FLAG_PALETTE) == 0) {
        return NULL;
    }
    offset = rd_u32(data + D3GR_PALETTE);
    if (offset > size || size - offset < 4) {
        return NULL;
    }
    *count = rd_u16(data + offset);
    *first = data[offset + 2];
    if (*first + *count > 256 || 4 + 3 * (u32)*count > size - offset) {
        return NULL;
    }
    return data + offset;
}

/* sntrm.exe 0x4322A0 Screen_setPalette with 0x4320E0 Screen_setupPalette,
 * which multiplies each 6 bit value by 4. The original also clears the
 * graphics cache and remaps the 20 Windows system colours when the desktop
 * runs in 256 colours (Screen_updatePalTrans); a true colour presenter
 * needs neither. Out of a 256 colour desktop, Screen_setupPalette puts
 * the system palette's first and last entries, black and white, in
 * entries 0 and 255 (some palettes, such as the VCR puzzle's, hold white
 * in entry 0). */
int graphic_palette(resource_id id, u8 *rgb)
{
    int count, first, i;
    const u8 *pal = graphic_palette_data(id, &count, &first);

    if (pal == NULL) {
        return 0;
    }
    for (i = 0; i < 3 * count; i++) {
        rgb[3 * first + i] = (u8)(pal[4 + i] * 4);
    }
    rgb[0] = rgb[1] = rgb[2] = 0;
    rgb[765] = rgb[766] = rgb[767] = 255;
    return 1;
}
