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

    return rd_u32(graphic_data(id, &size) + 0x04);
}

/* sntrm.exe 0x4327D0 GraphicResource_getFrameCount */
int graphic_frame_count(resource_id id)
{
    u32 size;

    return rd_u16(graphic_data(id, &size) + 0x18);
}

int graphic_max_width(resource_id id)
{
    u32 size;

    return rd_u16(graphic_data(id, &size) + 0x1A);
}

/* sntrm.exe 0x4327F0 GraphicResource_getFrameData */
int graphic_frame(resource_id id, int index, struct graphic_frame *out)
{
    u32 size;
    const u8 *data = graphic_data(id, &size);
    int count = rd_u16(data + 0x18);
    u32 offset;
    const u8 *frame;

    memset(out, 0, sizeof(*out));
    if (index < 0 || index >= count) {
        return 0;
    }
    if (D3GR_HEADER_SIZE + 4 * (u32)(index + 1) > size) {
        san_fatal("Graphic %08X: frame table out of range", (unsigned)id);
    }
    offset = rd_u32(data + 0x08) + rd_u32(data + D3GR_HEADER_SIZE + 4 * index);
    if (offset > size || size - offset < D3GR_FRAME_HEADER_SIZE) {
        san_fatal("Graphic %08X: frame %d out of range", (unsigned)id, index);
    }
    frame = data + offset;
    out->flags = rd_u32(frame + 0x04);
    out->x = rd_s16(frame + 0x08);
    out->y = rd_s16(frame + 0x0A);
    out->height = rd_u16(frame + 0x0C);
    out->width = rd_u16(frame + 0x0E);
    out->pixels = frame + D3GR_FRAME_HEADER_SIZE;
    if ((u32)out->width * (u32)out->height > size - offset - D3GR_FRAME_HEADER_SIZE) {
        san_fatal("Graphic %08X: frame %d pixels out of range", (unsigned)id, index);
    }
    return 1;
}

/* sntrm.exe 0x432280 Screen_getPaletteData, 0x4322A0 Screen_setPalette and
 * 0x4320E0 Screen_setupPalette. The original also clears the graphics cache
 * and remaps the 20 Windows system colours when the desktop runs in 256
 * colours (Screen_updatePalTrans); a true colour presenter needs neither. */
int graphic_palette(resource_id id, u8 *rgb)
{
    u32 size;
    const u8 *data = graphic_data(id, &size);
    u32 offset;
    int count, first, i;

    if ((rd_u32(data + 0x04) & GRAPHIC_FLAG_PALETTE) == 0) {
        return 0;
    }
    offset = rd_u32(data + 0x0C);
    if (offset > size || size - offset < 4) {
        return 0;
    }
    count = rd_u16(data + offset);
    first = data[offset + 2];
    /* Screen_setupPalette ignores a range that leaves the 256 entries. */
    if (first + count > 256 || 4 + 3 * (u32)count > size - offset) {
        return 0;
    }
    for (i = 0; i < 3 * count; i++) {
        rgb[3 * first + i] = (u8)(data[offset + 4 + i] * 4);
    }
    return 1;
}
