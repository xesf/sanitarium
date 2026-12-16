/*
 * chapter9.h - chapter 9's own code (see chapter9.c): the player changes
 * between the three of them.
 */

#ifndef SAN_CHAPTER9_H
#define SAN_CHAPTER9_H

/* sntrm.exe 0x409270 Actor_updatePlayerChapter9: the player turns into
 * `next` (1 .. 3); status 21 plays the change, chapter9_status21 ends
 * it. */
void chapter9_change_player(int next);

/* sntrm.exe 0x40C250 Actor_updateStatus21: a frame of the change. */
void chapter9_status21(int index);

/* sntrm.exe 0x405140 Scene_changePlayer's chapter 9 part: `index`
 * (1 .. 3) takes the player's place, items and palette. */
void chapter9_take_place(int index);

#endif /* SAN_CHAPTER9_H */
