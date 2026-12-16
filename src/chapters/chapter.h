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

/* g_reaction_functions (sntrm.exe 0x445198): the player names item
 * `item` (Reaction_chapterN). */
void chapter_reaction(int item);

/* sntrm.exe 0x42AA90 Scene_hitAreaChapter7 (sceneHitActionAreaFuncs,
 * 0x4450D8): chapter 7's area `id` was clicked. */
void chapter7_hit_area(int id);

#endif /* SAN_CHAPTER_H */
