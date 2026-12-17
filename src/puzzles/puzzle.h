/*
 * puzzle.h - the puzzles (Puzzle_*, g_puzzle_eventHandlers at sntrm.exe
 * 0x445030, by script opcode 0x37's first parameter).
 *
 * The original switches the window's event handler to the puzzle's: the
 * scene stops (no frames, no scripts) until the puzzle switches back to
 * Scene_handleEvent. Here world_update calls puzzle_frame in place of
 * the scene's frame, world_draw calls puzzle_draw in place of the scene,
 * and the viewer hands its input to puzzle_input.
 *
 * With a pad there is no pointer: the directions move between the
 * puzzle's parts and Confirm presses the one in focus (docs/controls.md).
 */

#ifndef SAN_PUZZLE_H
#define SAN_PUZZLE_H

#include "sanitarium.h"

/* Script opcode 0x37: Screen_clear, then Game_switchEventHandler to
 * puzzle `n` (its WM_ASYLUM_INIT). A puzzle not written yet ends at
 * once. */
void puzzle_start(int n);

/* The puzzle running, or -1. */
int puzzle_current(void);

/* Its WM_ASYLUM_UPDATE, once a scene frame (55 ms). */
void puzzle_frame(void);

/* Draws what the last frame queued. */
void puzzle_draw(void);

/* The pointer in 640 x 480 coordinates (-1 when there is none), and the
 * actions. */
void puzzle_input(int pointer_x, int pointer_y);

/* Puts the pad's focus on part `part` (one of the puzzle's targets), as
 * the directions would: for the walkthrough's autoplay. */
void puzzle_focus_part(int part);

/* A new game (Game_reset): every puzzle back to its first state, and
 * the chapters' state kept with them. */
void puzzle_reset(void);

/* The save files' "Blowup Puzzle Data" block (0x2F0 bytes from
 * 0x45A820). The bytes no puzzle here maps are kept as the last load
 * left them, so that a file of the original keeps them when saved
 * again. */
#define PUZZLE_BLOCK_SIZE 0x2F0

void puzzle_block_save(u8 *block);
void puzzle_block_load(const u8 *block);

#endif /* SAN_PUZZLE_H */
