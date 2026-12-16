/*
 * cursor.h - the animated mouse cursor.
 *
 * The original drew the cursor straight onto the front buffer, saving and
 * restoring what was under it (Cursor_draw_base / Cursor_draw_anim). Here
 * it is drawn into the frame just before it is presented, and only in
 * pointer mode: with a gamepad, the hotspot focus replaces it (see
 * docs/controls.md).
 *
 * A cursor is a D3GR graphic with a hotspot per frame (graphic.h). It
 * plays frames first .. last:
 *   CURSOR_ANIM_NONE   shows `first` only
 *   CURSOR_ANIM_LOOP   first .. last, then first again
 *   CURSOR_ANIM_BOUNCE first .. last .. first
 * one frame every 100 ms. With a counter other than -1, the animation
 * stops after that many returns to `first`, and the game is told (the
 * original sent WM_ASYLUM_CURSOR to the current event handler).
 */

#ifndef SAN_CURSOR_H
#define SAN_CURSOR_H

/* An animated cursor's frame time (cursorUpdateTicks). */
#define CURSOR_FRAME_MS 100

#include "resource.h"

enum cursor_anim {
    CURSOR_ANIM_NONE = 0,
    CURSOR_ANIM_LOOP = 1,
    CURSOR_ANIM_BOUNCE = 2
};

/* sntrm.exe 0x435400 Cursor_set */
void cursor_set(resource_id id, int first, int last, int counter, enum cursor_anim anim);

/* sntrm.exe 0x435590 Cursor_show, 0x435530 Cursor_hide and 0x435610
 * Cursor_isHidden. Calls nest: show after hide shows again. */
void cursor_show(void);
void cursor_hide(void);
int cursor_hidden(void);

/* sntrm.exe 0x435180 Cursor_updateFrame. Called by cursor_draw. */
void cursor_update(void);

/* Draws the cursor with its hotspot at (x, y) in frame pixels.
 * sntrm.exe 0x435350 Cursor_draw_anim. */
void cursor_draw(int x, int y);

/* Returns 1 once after an animation with a counter has stopped. */
int cursor_take_finished(void);

/* The current cursor, for the save files: sntrm.exe 0x435060
 * Cursor_getCursorGfxInfo. */
struct cursor_info {
    resource_id id;
    int first, last, counter;
    enum cursor_anim anim;
};
void cursor_get_info(struct cursor_info *info);

#endif /* SAN_CURSOR_H */
