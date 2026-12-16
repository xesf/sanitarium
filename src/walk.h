/*
 * walk.h - finding the path an actor walks to a point.
 *
 * The path is kept in the scene state (scene_path): its points, the
 * direction to each, and the one the actor walks to now.
 */

#ifndef SAN_WALK_H
#define SAN_WALK_H

#include "sanitarium.h"

#define WALK_MAX_AREAS 400

/* sntrm.exe 0x4460F0 deltaPointsArray: (x, y) per direction 0..7, north
 * first, turning left (0 N, 1 NW, 2 W, 3 SW, 4 S, 5 SE, 6 E, 7 NE). */
extern const int walk_delta[8][2];

/* Finds a path from the actor's feet to (x, y) and turns the actor to
 * its first leg. Returns 0 when there is none. */
int walk_find_path(int actor, int x, int y);

/* The walkable area `index` if (x, y) is in it, else -1. */
int walk_in_area(int x, int y, int index);

void walk_path_set(int actor, int count, int current);
void walk_path_point(int actor, int index, int *x, int *y, int *direction);

#endif /* SAN_WALK_H */
