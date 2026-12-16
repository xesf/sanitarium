/*
 * chapter2.h - chapter 2's own code (see chapter2.c).
 */

#ifndef SAN_CHAPTER2_H
#define SAN_CHAPTER2_H

#include "sanitarium.h"

/* Game_reset's part (0x4234C0): the chapter's state at a new game. */
void chapter2_reset(void);

/* Scene_changePlayer(668): no blows taken yet (g_actorData[40]). */
void chapter2_fight_start(void);

/* sntrm.exe 0x4216F0 Spec_chapter2, for an object (actor -1) or an
 * actor (object NULL). */
void chapter2_spec(u8 *object, int actor);

/* Actor_update for statuses 12 .. 18 in chapter 2. Returns 1 when the
 * update ends there (status 12 of the creatures and the big one). */
int chapter2_update(int index);

/* Actor_updateStatus to 18, to 2 or 13 (1: the player may not walk), to
 * 7, and Actor_updateStatus3_19's player part. */
void chapter2_status18(int index);
int chapter2_no_walk(int index);
void chapter2_status7(int index);
void chapter2_status19_player(void);

/* Actor_updateStatusEnabled's round for actor 8. */
void chapter2_round(void);

/* Scene_hitTestActor's chapter 2 part (background coordinates), and
 * Scene_hitActorChapter2 / Scene_hitAreaChapter2 after a hit. */
int chapter2_hit_actor(int x, int y);
void chapter2_hit_actor_script(int index);
void chapter2_hit_area(int id);

/* sntrm.exe 0x4222C0 Reaction_chapter2 */
void chapter2_reaction(int item);

#endif /* SAN_CHAPTER2_H */
