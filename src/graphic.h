/*
 * graphic.h - D3GR graphic resources: sprites, backgrounds and palettes.
 *
 * Layout (little endian), offsets from the start of the resource:
 *   0x00  char[4]  "D3GR"
 *   0x04  u32      flags     0x2000 has a palette; 0x8000 / 0x10000 asked
 *                            for system / video memory surfaces; the low
 *                            nibble >= 2 mirrors around the max width
 *   0x08  u32      frame_base  added to every frame offset
 *   0x0C  u32      palette     offset of the palette, when flags & 0x2000
 *   0x10  u32      hotspots  offset of u8 x, u8 y per frame, when
 *                            flags & 0x1000 (cursors)
 *   0x14  u32      unknown
 *   0x18  u16      frame count
 *   0x1A  u16      max width   used to mirror frames
 *   0x1C  u32[n]   frame offsets, from frame_base
 *
 * Frame (16 byte header, then width * height bytes of 8 bit pixels, rows
 * top to bottom, no compression):
 *   0x00  u32  size of header and pixels
 *   0x04  u32  flags
 *   0x08  s16  x   position of the frame inside the graphic
 *   0x0A  s16  y
 *   0x0C  u16  height
 *   0x0E  u16  width
 * Index 0 is transparent when drawn with a colour key.
 *
 * Palette: u16 count, u8 first, u8 unused, then count * 3 bytes of 6 bit
 * VGA values (0..63).
 *
 * Read by GraphicResource_getFrameData (sntrm.exe 0x4327F0),
 * Screen_initializeGraphicStruct (0x433D10) and Screen_getPaletteData
 * (0x432280).
 */

#ifndef SAN_GRAPHIC_H
#define SAN_GRAPHIC_H

#include "resource.h"

#define GRAPHIC_FLAG_PALETTE 0x2000
#define GRAPHIC_FLAG_HOTSPOTS 0x1000

struct graphic_frame {
    int x, y;
    int width, height;
    u32 flags;
    const u8 *pixels;   /* width * height bytes */
};

/* Whether the resource is a D3GR graphic. */
int graphic_is_valid(resource_id id);

u32 graphic_flags(resource_id id);
int graphic_frame_count(resource_id id);   /* GraphicResource_getFrameCount (0x4327D0) */
int graphic_max_width(resource_id id);

/* Fills `out` with frame `index`. Returns 0 when the index is out of
 * range, like GraphicResource_getFrameData (0x4327F0). */
int graphic_frame(resource_id id, int index, struct graphic_frame *out);

/* Converts the palette of a graphic to 8 bit RGB in `rgb` (256 * 3),
 * changing only the entries it sets. Returns 0 when it has none.
 * Screen_setPalette (0x4322A0) with Screen_setupPalette (0x4320E0), which
 * multiplies each 6 bit value by 4. */
int graphic_palette(resource_id id, u8 *rgb);

/* The hotspot of a cursor frame, (0, 0) when the graphic has none.
 * Cursor_getHotspot (0x432770). */
void graphic_hotspot(resource_id id, int index, int *x, int *y);

/* The raw palette block (u16 count, u8 first, u8 unused, 6 bit RGB), or
 * NULL. Screen_getPaletteData (0x432280). Sets *count and *first. */
const u8 *graphic_palette_data(resource_id id, int *count, int *first);

#endif /* SAN_GRAPHIC_H */
