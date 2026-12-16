/*
 * chapter11.h - chapter 11's code (see chapter11.c): what the engine
 * calls besides Spec_ and Reaction_.
 */

#ifndef SAN_CHAPTER11_H
#define SAN_CHAPTER11_H

#include "sanitarium.h"

/* Actor_update's chapter 11 statuses (12, 14 .. 17); 1 when it must
 * return at once (status 12 of actors 1 .. 8 and 10 .. 15). */
int chapter11_update(int index);

/* sntrm.exe 0x41D8E0 Scene_hitAreaChapter11 and 0x41E6A0
 * Scene_hitActorChapter11 (sceneHitAreaFuncs, sceneHitActorFuncs). */
void chapter11_hit_area(int id);
void chapter11_hit_actor(int index);

/* sntrm.exe 0x41F3C0 Scene_checkVisibleActorsPriority (Scene_drawScene,
 * chapter 11, before the actors are drawn). */
void chapter11_priorities(void);

/* sntrm.exe 0x41F220, chapter 11's entry in the Game_reset table. */
void chapter11_reset(void);

#endif /* SAN_CHAPTER11_H */
