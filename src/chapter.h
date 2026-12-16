/*
 * chapter.h - each chapter's own code (Spec_*, g_specFunctions at
 * sntrm.exe 0x445158 by chapter): the mutterings of the people around
 * and other things the scene files do not hold.
 */

#ifndef SAN_CHAPTER_H
#define SAN_CHAPTER_H

#include "resource.h"

/* Once a frame for each object the scene updates (Object_update's call
 * through g_specFunctions with actor -1). */
void chapter_object(int index);

/* Once a frame for each actor other than the player, in the status that
 * calls it (Actor_update's call with no object). */
void chapter_actor(int index);

/* sntrm.exe 0x414CB0 Spec_playSoundPanning: a voice from an object (by
 * id) or an actor, quieter and panned with distance. */
void chapter_play_sound(resource_id id, int attenuation, int who, int is_actor);

/* sntrm.exe 0x414E30 Utils_getRandomBool: 30 in 10000. */
int rarely(void);

/* sntrm.exe 0x426620 Reaction_chapter3 */
void chapter3_reaction(int n);

#endif /* SAN_CHAPTER_H */
