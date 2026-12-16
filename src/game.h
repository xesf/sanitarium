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

/* The flags the engine itself reads or writes. A chapter's own flags are
 * named in its file. */
enum {
    GAME_FLAG_SCRIPT_BUSY = 183,    /* scripts run, or a line is waited on: no idle line */
    GAME_FLAG_4 = 4,                /* set as a new game starts (after the intro) */
    GAME_FLAG_12 = 12,              /* likewise */
    GAME_FLAG_SPEECH_HELD = 219,    /* Escape does not cut the line short */
    GAME_FLAG_RAIN = 249            /* chapter 5: rain over the scene */
};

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

/* sntrm.exe 0x4355F0 Game_setGlobalFlag1 and 0x435600
 * Game_ClearGlobalFlag1: g_flag1 (0x45755E). While it is set the mouse
 * buttons still reach the game with the cursor hidden; otherwise a
 * hidden cursor drops them (the window procedure). */
void game_global_flag1_set(int on);
int game_global_flag1(void);

/* Whether a button press reaches the game: the cursor shows, or
 * g_flag1. */
int game_takes_clicks(void);

/* The C library's rand() of the original (Microsoft's: 15 bits from a 32
 * bit linear congruential generator), so random events have the same
 * distribution. */
int game_rand(void);
void game_srand(u32 seed);

/* The flags in the save files' "Game Stats" block (0x5431A0): its
 * first GAME_FLAG_SAVED bytes, up to 0x5433A8, where the ambient
 * sounds' state follows. A flag past them is not saved (none is used:
 * the scripts' highest is 2000) and is logged when set. */
#define GAME_FLAG_SAVED 0x208

void game_flags_save(u8 *block);
void game_flags_load(const u8 *block);

#endif /* SAN_GAME_H */
