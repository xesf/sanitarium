/*
 * game.h - the game state shared by every module.
 */

#ifndef SAN_GAME_H
#define SAN_GAME_H

#include "sanitarium.h"

/* The game flags, a bit array at the start of the 1512 byte "Game Stats"
 * block that the saves write (Savegame_saveData) and a new game clears.
 * Flag numbers in the scene files go up to 9999. */
#define GAME_FLAG_COUNT (1512 * 8)

/* sntrm.exe 0x407C90 Game_setGameFlag, 0x407CD0 Game_clearGameFlag,
 * 0x407D10 Game_toggleGameFlag and 0x407D50 Game_isGameFlagSet. The
 * original indexes with flag / 32 and |flag| % 32, so a negative flag
 * reads before the array; here it is ignored. */
void game_flag_set(int flag);
void game_flag_clear(int flag);
void game_flag_toggle(int flag);
int game_flag_get(int flag);
void game_flags_reset(void);

/* A condition list as stored in objects and actions: up to `count` flag
 * numbers, ended by 0. A positive number must be set, a negative one
 * clear. Object_isVisible (0x40AD10). */
int game_flags_match(const s32 *flags, int count);

/* The C library's rand() of the original (Microsoft's: 15 bits from a 32
 * bit linear congruential generator), so random events have the same
 * distribution. */
int game_rand(void);
void game_srand(u32 seed);

#endif /* SAN_GAME_H */
