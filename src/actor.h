/*
 * actor.h - actors: the player and the other characters of a scene.
 *
 * An actor's animations are in its graphics table (ACTOR_GRAPHICS, 55
 * resource ids), in slots of five: one graphic per direction 0..4.
 * Directions 5, 6 and 7 use the graphics of 3, 2 and 1, drawn mirrored.
 * The slot an animation starts at depends on the status:
 *
 *   slot  0   status 1 and 12   (walking)
 *   slot  5   status 4, 6, 14   (standing; 4 is "enabled")
 *   slot 10   status 15
 *   slot 15   status 16
 *   slot 20   status 8, 10, 17
 *
 * The status numbers come from the jump table of Actor_updateStatus
 * (sntrm.exe 0x4072A0, table at 0x407838, indexed by status - 1).
 */

#ifndef SAN_ACTOR_H
#define SAN_ACTOR_H

#include "sanitarium.h"

enum actor_status {
    ACTOR_STATUS_WALKING = 1,
    ACTOR_STATUS_ENABLED = 4,
    ACTOR_STATUS_6 = 6,
    ACTOR_STATUS_7 = 7,
    ACTOR_STATUS_8 = 8,
    ACTOR_STATUS_9 = 9,
    ACTOR_STATUS_10 = 10,
    ACTOR_STATUS_12 = 12,
    ACTOR_STATUS_14 = 14,
    ACTOR_STATUS_15 = 15,
    ACTOR_STATUS_16 = 16,
    ACTOR_STATUS_17 = 17,
    ACTOR_STATUS_18 = 18
};

/* sntrm.exe 0x4072A0 Actor_updateStatus */
void actor_update_status(int index, enum actor_status status);

/* The resource of slot `slot` for the actor's direction, as
 * Actor_updateStatus picks it. */
u32 actor_graphic(int index, int slot);

#endif /* SAN_ACTOR_H */
