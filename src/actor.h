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
 *   slot 10 or 15   status 9 (idle)
 *
 * The status numbers come from the jump table of Actor_updateStatus
 * (sntrm.exe 0x4072A0, table at 0x407838, indexed by status - 1).
 */

#ifndef SAN_ACTOR_H
#define SAN_ACTOR_H

#include "sanitarium.h"

enum actor_status {
    ACTOR_STATUS_WALKING = 1,       /* straight on */
    ACTOR_STATUS_WALKING_PATH = 2,  /* along its path */
    ACTOR_STATUS_3 = 3,             /* plays once, then 7 */
    ACTOR_STATUS_ENABLED = 4,       /* standing */
    ACTOR_STATUS_DISABLED = 5,
    ACTOR_STATUS_6 = 6,
    ACTOR_STATUS_7 = 7,
    ACTOR_STATUS_8 = 8,             /* talking */
    ACTOR_STATUS_IDLE = 9,          /* an idle animation, once */
    ACTOR_STATUS_10 = 10,
    ACTOR_STATUS_11 = 11,           /* no case of its own: above it, the scene statuses */
    ACTOR_STATUS_12 = 12,           /* 12 .. 21: the same, for scenes */
    ACTOR_STATUS_13 = 13,           /* where the player is not in control */
    ACTOR_STATUS_14 = 14,
    ACTOR_STATUS_15 = 15,
    ACTOR_STATUS_16 = 16,
    ACTOR_STATUS_17 = 17,
    ACTOR_STATUS_18 = 18,
    ACTOR_STATUS_19 = 19,
    ACTOR_STATUS_20 = 20,
    ACTOR_STATUS_21 = 21
};

extern int g_actor_enable_status7;

int actor_on_screen(int index, int wide);

/* sntrm.exe 0x407260 Actor_isDefaultDirection: the actor has its own
 * graphic in `slot`, not the standing one again. */
int actor_has_animation(int index, int slot);

/* sntrm.exe 0x4072A0 Actor_updateStatus */
void actor_update_status(int index, enum actor_status status);

/* sntrm.exe 0x40B740 Actor_update: one frame of an actor. */
void actor_update(int index);

/* sntrm.exe 0x408910 Actor_processStatus: walks to (x, y) in the
 * background. Returns 0 when there is no way. */
int actor_walk_to(int index, int x, int y, int say_no);

/* sntrm.exe 0x409230: stops walking and stands. */
void actor_stop(int index);

/* sntrm.exe 0x407A00 Actor_updateFromDirection */
void actor_update_from_direction(int index, int direction);

/* sntrm.exe 0x40A260 Actor_setPosition: the feet at (x, y). */
void actor_set_position(int index, int x, int y, int direction, int frame);

/* sntrm.exe 0x405830 Actor_getDistanceForFrame: pixels per step. */
int actor_step(int index, int direction, int frame);

/* sntrm.exe 0x405670 Actor_getDistance as Actor_update uses it: this
 * frame's step. */
int actor_frame_step(int index);

/* sntrm.exe 0x408B20 Actor_canMove */
int actor_can_move(int index, int x, int y, int direction, int count, int from_here);

/* sntrm.exe 0x4103B0 Actor_canMoveCheckActors */
int actor_clear_of_others(int index, int x, int y, int direction);

/* sntrm.exe 0x408D00 Actor_move */
void actor_move(int index, int direction, int delta);

/* The resource of slot `slot` for the actor's direction, as
 * Actor_updateStatus picks it. */
u32 actor_graphic(int index, int slot);

/* sntrm.exe 0x4093D0 Actor_isResourcePresent: in status 9, playing one
 * of its graphics 15 .. 19 (an idle animation that goes with a line). */
int actor_idle_with_line(int index);

/* sntrm.exe 0x401830 Actor_process_401830 (opcode 0x5D): actor `index`
 * is mirrored by actor `image` while inside area `area_id` (-1: always),
 * on the side `type` of a line at (x, y), or the area's polygon's corner
 * on that side when x is 0. */
void actor_reflect(int index, int image, int area_id, int type, int dx, int dy, int has,
                   int x, int y);

/* sntrm.exe 0x401320 Actor_updateDirection: the image follows the actor
 * (place, direction, graphic and frame). */
void actor_update_reflection(int index);

#endif /* SAN_ACTOR_H */
