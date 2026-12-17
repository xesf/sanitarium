/*
 * route.h - walking the player to a point by a route over the walkable
 * areas, a leg at a time with the game's own walk, and up or down the
 * stairs on the way. Not in the original: its walk (walk.c) finds only
 * short paths, and a player walked with the right button held. A tap or
 * a click on the floor uses this.
 */

#ifndef SAN_ROUTE_H
#define SAN_ROUTE_H

#define ROUTE_MAX_LEGS 64
#define ROUTE_MAX_HOPS 8

struct route_plan {
    int count;                  /* legs; 0 none */
    int x[ROUTE_MAX_LEGS];      /* the end of each leg */
    int y[ROUTE_MAX_LEGS];
    int exact;                  /* the route ends at the point asked for */
    int hops;                   /* stairs on the way; the legs end at the first one's doorstep */
    int link[ROUTE_MAX_HOPS];   /* their stairs (route.c), in order */
    int step_dir;               /* the direction from that doorstep into the stairs */
};

/* Plans a route from the player's feet to (x, y), or, when that is not
 * on the floor he can reach, to the reachable point nearest it. The
 * stairs are kept out of, but the one he stands in, unless the route
 * takes them: then the legs go to the first one's doorstep. Returns the
 * number of legs (0: there, or at the stairs' doorstep; -1 no way). */
int route_plan(int x, int y, struct route_plan *plan);

/* Walks the player to (x, y) by a route (route_update walks it). Returns
 * 0 when there is no way to go. */
int route_start(int x, int y);

/* Forgets the route. With `stop`, a leg under way stops too. */
void route_cancel(int stop);

int route_active(void);

/* Whether the route walks the player into stairs (a free walk, status
 * 1, that nothing held by hand should stop). */
int route_stepping(void);

/* Once a frame, before the world's update: starts the next leg when the
 * last one ended, plans again when one went short or someone stands in
 * the way, steps into the stairs and waits for their script, and gives
 * up when a script, an encounter or a puzzle takes the player, or no
 * leg goes. */
void route_update(void);

#endif /* SAN_ROUTE_H */
