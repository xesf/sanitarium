/*
 * chapter10.c - chapter 10's code (SCN.014). Spec_chapter10 (0x41D7F0)
 * only calls an empty sound routine (see docs/discarded.txt); its puzzle,
 * the clock, is in puzzles/clock.c.
 */

#include "chapter_int.h"
#include "speech.h"

/* sntrm.exe 0x41D860 Reaction_chapter10 */
void chapter10_reaction(int n)
{
    static const int line[5] = { 91, 92, 93, 94, 95 };

    speech_reaction(n >= 0 && n < 5 ? line[n] : 0);
}
