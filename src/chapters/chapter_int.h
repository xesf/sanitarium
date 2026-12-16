/*
 * chapter_int.h - what the chapters share (chapter.c runs them; each one
 * is in its own chapterN.c).
 */

#ifndef SAN_CHAPTER_INT_H
#define SAN_CHAPTER_INT_H

#include "sanitarium.h"
#include "resource.h"

/* The "Performance" setting (4, its default): above 2 the chapters play
 * their sounds. */
#define PERFORMANCE 4

/* sntrm.exe 0x414CB0 Spec_playSoundPanning: a voice from an object (by
 * id) or an actor, quieter and panned with distance. */
void chapter_play_sound(resource_id id, int attenuation, int who, int is_actor);

/* sntrm.exe 0x414E30 Utils_getRandomBool: 30 in 10000. */
int rarely(void);

/* Each chapter's Spec_ (object `o`, or actor `actor` with o NULL) and
 * Reaction_. */
void chapter1_object(int index);
void chapter1_reaction(int n);
void chapter3_spec(const u8 *o, int actor);
void chapter3_reaction(int n);
void chapter4_spec(const u8 *o, int actor);
void chapter4_reaction(int n);
void chapter5_spec(u8 *o, int actor);
void chapter5_reaction(int n);
void chapter6_spec(const u8 *o, int actor);
void chapter6_reaction(int n);
void chapter7_spec(const u8 *o, int actor);
void chapter7_reaction(int n);
void chapter8_spec(const u8 *o, int actor);
void chapter8_reaction(int n);

void chapter9_spec(const u8 *o, int actor);
void chapter9_reaction(int n);
void chapter10_reaction(int n);
void chapter11_spec(u8 *o, int actor);
void chapter11_reaction(int n);
void chapter12_spec(const u8 *o, int actor);
void chapter12_reaction(int n);
void chapter13_spec(u8 *o, int actor);

#endif /* SAN_CHAPTER_INT_H */
