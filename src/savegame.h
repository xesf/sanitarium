/*
 * savegame.h - the save files (Savegame_*, sntrm.exe 0x410E00 ..
 * 0x41B810).
 *
 * The files are the original's, byte for byte: SAVES/SAVE<nn>.SAV in
 * the save folder (platform_save_dir), a run of blocks, each
 * [u32 size][u32 count][size * count bytes] (Savegame_write):
 *
 *   Level                4 x 1     the chapter
 *   Game Name            1 x 45    the name, 0 ended
 *   Version Length       4 x 1     11
 *   Version              1 x 11    "v1.01 FINAL"
 *   Build                4 x 1     851
 *   Game Stats           1512 x 1  0x5431A0: the flags, the script
 *                                  queue, the player, ... (savegame.c)
 *   World Stats          0xE8678 x 1   the world record (g_scene)
 *   Blowup Puzzle Data   752 x 1   0x45A820 (puzzle.h)
 *   Encounter Data       109 x n   SNTRM.DAT's encounters
 *   Encounter Variables  2 x n     SNTRM.DAT's variables
 *   Action Lists         7096 x n  the scripts; absent when n is 0
 *   Time                 4 x 1     the game clock, ms
 *
 * Slots 0 .. 24 are the menu's; 25 is the quick save's.
 */

#ifndef SAN_SAVEGAME_H
#define SAN_SAVEGAME_H

#include <stddef.h>

#include "sanitarium.h"

#define SAVEGAME_SLOTS 25
#define SAVEGAME_QUICK 25
#define SAVEGAME_NAME_SIZE 45
#define SAVEGAME_STATS_SIZE 1512

/* sntrm.exe 0x414FE0 Savegame_getFilename: the slot's file, the folder
 * made if needed. */
void savegame_filename(int slot, char *out, size_t size);

/* sntrm.exe 0x4151A0 Savegame_save and 0x4114E0 Savegame_saveData: the
 * game now into the slot, under `name`. Returns 0 when it cannot be
 * saved: no scene, a puzzle or an encounter running, or a write error. */
int savegame_save(int slot, const char *name);

/* sntrm.exe 0x41B750 Savegame_load and 0x411770 Savegame_loadData: the
 * slot's game, in place of this one. Returns 0, the game unchanged,
 * when the file is missing or not a save of this game's data. */
int savegame_load(int slot);

/* sntrm.exe 0x41B2E0 Savegame_loadList's entry: whether the slot has a
 * save, its chapter and name (SAVEGAME_NAME_SIZE bytes). */
int savegame_info(int slot, int *chapter, char *name);

/* sntrm.exe 0x41A840 Savegame_hasSavegames: one of the menu's slots
 * has a save. */
int savegame_any(void);

/* sntrm.exe 0x417A40 Savegame_remove */
int savegame_remove(int slot);

/* sntrm.exe 0x4150C0 Savegame_quickSave and 0x414F90 Savegame_quick-
 * Load. The original saved to slot 24, the menu's last, and loaded
 * slot 25, which nothing wrote; both use slot 25 here. */
int savegame_quick_save(void);
int savegame_quick_load(void);

/* sntrm.exe 0x415830 Game_restart's resets, before the first scene of
 * a new game is entered. */
void savegame_new_game(void);

/* A load asked for while a frame runs (the debug menu): done by the
 * viewer between frames. -1: none. */
extern int g_savegame_load_request;

#endif /* SAN_SAVEGAME_H */
