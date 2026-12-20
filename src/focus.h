/*
 * focus.h - play without a pointer (docs/controls.md): the hotspot in
 * focus, chosen from where the player stands and faces, and the
 * inventory ring with the directions. Not in the original.
 */

#ifndef SAN_FOCUS_H
#define SAN_FOCUS_H

/* Once a frame in direct mode (no pointer). Returns 1 when the
 * directions belong to the focus (the inventory is open, or the
 * hotspots are shown), so the player does not walk with them. */
int focus_update(void);

/* The focus outline, its cursor and the button to press. */
void focus_draw(void);

/* Forget the focus (a new scene, back to the pointer). */
void focus_reset(void);
/* While the game holds the player: the hotspot just used is kept. */
void focus_hold(void);

/* The hotspot in focus: its index and hit type, or -1. */
int focus_current(int *type);

#endif /* SAN_FOCUS_H */
