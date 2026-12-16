/*
 * polygon.c - polygon hit test (see polygon.h).
 */

#include "polygon.h"

/* sntrm.exe 0x42FE30 Polygon_compareDistance: which side of the line
 * (x1, y1) - (x2, y2) the point (x3, y3) is on: 1 or -1, never 0, so a
 * point on the line counts as -1. */
static int side(int x1, int y1, int x2, int y2, int x3, int y3)
{
    return (y3 - y1) * (x2 - x1) <= (x3 - x1) * (y2 - y1) ? -1 : 1;
}

/* sntrm.exe 0x42FE70 Polygon_containsPoints: whether the segments
 * (x1, y1) - (x2, y2) and (x3, y3) - (x4, y4) cross. (The export lost two
 * arguments of the first call to stack variables; the second call of the
 * same expression shows what they are.) */
int polygon_segments_cross(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4)
{
    return side(x1, y1, x2, y2, x3, y3) * side(x1, y1, x2, y2, x4, y4) <= 0
           && side(x3, y3, x4, y4, x1, y1) * side(x3, y3, x4, y4, x2, y2) <= 0;
}

/* sntrm.exe 0x42FFC0 Polygon_contains, with 0x42FF20 Polygon_containsRect.
 * First the bounding rect (Win32 PtInRect: right and bottom excluded), then
 * a ray to the right, 5000 pixels past the rect, counting crossed edges.
 * The original computes the rect on first use; the scene files store it. */
int polygon_contains(const u8 *record, int x, int y)
{
    int count = (int)(rd_u32(record) & 0xFFFF);
    int left = rd_s32(record + POLYGON_RECT), top = rd_s32(record + POLYGON_RECT + 4);
    int right = rd_s32(record + POLYGON_RECT + 8), bottom = rd_s32(record + POLYGON_RECT + 12);
    const u8 *pts = record + 4;
    int ray_x, crossed = 0, i;

    if (count > POLYGON_MAX_POINTS) {
        count = POLYGON_MAX_POINTS;
    }
    if (count == 0 || x < left || x >= right || y < top || y >= bottom) {
        return 0;
    }
    ray_x = right + 5000;
    for (i = 0; i < count - 1; i++) {
        if (polygon_segments_cross(x, y, ray_x, y, rd_s32(pts + 8 * i), rd_s32(pts + 8 * i + 4),
                           rd_s32(pts + 8 * (i + 1)), rd_s32(pts + 8 * (i + 1) + 4))) {
            crossed++;
        }
    }
    if (polygon_segments_cross(x, y, ray_x, y, rd_s32(pts + 8 * (count - 1)),
                       rd_s32(pts + 8 * (count - 1) + 4), rd_s32(pts), rd_s32(pts + 4))) {
        crossed++;
    }
    return crossed & 1;
}
