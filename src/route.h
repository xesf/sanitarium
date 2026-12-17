/*
 * route.h - walking the player to a point by a route over the walkable
 * areas, a leg at a time with the game's own walk. Not in the original:
 * its walk (walk.c) finds only short paths, and a player walked with the
 * right button held. A tap or a click on the floor uses this.
 */

#ifndef SAN_ROUTE_H
#define SAN_ROUTE_H

#define ROUTE_MAX_LEGS 64

struct route_plan {
    int count;                  /* legs; 0 none */
    int x[ROUTE_MAX_LEGS];      /* the end of each leg */
    int y[ROUTE_MAX_LEGS];
    int exact;                  /* the last leg ends at the point asked for */
};

/* Plans a route from the player's feet to (x, y), or, when that is not
 * on the floor he can reach, to the reachable point nearest it. The
 * stairs (areas whose script moves the player) are kept out of, but the
 * one he stands in. Returns the number of legs (0: no way, or there). */
int route_plan(int x, int y, struct route_plan *plan);

/* Walks the player to (x, y) by a route (route_update walks it). Returns
 * 0 when there is no way to go. */
int route_start(int x, int y);

/* Forgets the route. With `stop`, a leg under way stops too. */
void route_cancel(int stop);

int route_active(void);

/* Once a frame, before the world's update: starts the next leg when the
 * last one ended, plans again when one went short or someone stands in
 * the way, and gives up when a script, an encounter or a puzzle takes
 * the player, or no leg goes. */
void route_update(void);

#endif /* SAN_ROUTE_H */
