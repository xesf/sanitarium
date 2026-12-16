/*
 * polygon.h - the scene polygons ("Game Polies" in SCN.xxx) and the hit
 * test on them.
 *
 * A record is 1620 bytes, checked against all 1756 polygons of the 13
 * scene files:
 *   0x000  u32       point count (at most 108 in the data; room for 200)
 *   0x004  s32[2][200] points x, y, in background pixels
 *   0x644  s32[4]    bounding rect: left, top, right, bottom of the points
 *                    (all 0 for the 13 polygons without points)
 */

#ifndef SAN_POLYGON_H
#define SAN_POLYGON_H

#include "sanitarium.h"

#define POLYGON_MAX_POINTS 200
#define POLYGON_RECT 0x644

/* sntrm.exe 0x42FFC0 Polygon_contains on a polygon record. */
int polygon_contains(const u8 *record, int x, int y);

#endif /* SAN_POLYGON_H */
