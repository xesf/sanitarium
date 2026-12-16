/*
 * puzzle_int.h - what the puzzles share (puzzle.c runs them; each one
 * is in its own file here: vcr.c, pipes.c ...).
 */

#ifndef SAN_PUZZLE_INT_H
#define SAN_PUZZLE_INT_H

#include "sanitarium.h"
#include "resource.h"

/* One entry of g_puzzle_eventHandlers (sntrm.exe 0x445030), split by
 * message: WM_ASYLUM_INIT, WM_ASYLUM_UPDATE (state, then the drawing),
 * the left button down and up, and the right button or a key. With a
 * pad, `target` gives the centre of each of the `targets` parts. */
/* A pad target that is not there now (a part that comes and goes). */
#define PUZZLE_NO_TARGET (-10000)

struct puzzle {
    const char *name;
    void (*init)(void);
    void (*frame)(void);
    void (*draw)(void);
    void (*down)(int x, int y);
    void (*up)(void);
    void (*leave)(void);
    void (*target)(int i, int *x, int *y);
    int targets;
};


extern const struct puzzle g_puzzle_vcr;
extern const struct puzzle g_puzzle_pipes;
extern const struct puzzle g_puzzle_tictactoe;
extern const struct puzzle g_puzzle_lock;
extern const struct puzzle g_puzzle_wheel;
extern const struct puzzle g_puzzle_board_salvation;
extern const struct puzzle g_puzzle_board_youth;
extern const struct puzzle g_puzzle_board_key;
extern const struct puzzle g_puzzle_writings;
extern const struct puzzle g_puzzle_morguedoor;
extern const struct puzzle g_puzzle_timemachine;
extern const struct puzzle g_puzzle_hive_machine;
extern const struct puzzle g_puzzle_hive_control;
extern const struct puzzle g_puzzle_fisherman;
extern const struct puzzle g_puzzle_clock;

/* Each puzzle's part of Game_reset. */
void puzzle_vcr_reset(void);
void puzzle_lock_reset(void);
void puzzle_pipes_reset(void);
void puzzle_wheel_reset(void);     /* the boards' with it */
void puzzle_boards_reset(void);
void puzzle_hive_control_reset(void);
void puzzle_morguedoor_reset(void);
void puzzle_timemachine_reset(void);
void puzzle_fisherman_reset(void);
void puzzle_clock_reset(void);

/* The save files' "Blowup Puzzle Data" block: the 752 bytes from
 * 0x45A820 of the exe's data, where some of the puzzles keep their
 * state. PUZZLE_AT gives an address's offset in it. Each hook below
 * writes or reads its puzzle's fields at the original's offsets. */
#define PUZZLE_BLOCK_BASE 0x45A820
#define PUZZLE_AT(addr) ((addr) - PUZZLE_BLOCK_BASE)

void puzzle_vcr_save(u8 *b);
void puzzle_vcr_load(const u8 *b);
void puzzle_lock_save(u8 *b);
void puzzle_lock_load(const u8 *b);
void puzzle_pipes_save(u8 *b);
void puzzle_pipes_load(const u8 *b);
void puzzle_wheel_save(u8 *b);
void puzzle_wheel_load(const u8 *b);
void puzzle_boards_save(u8 *b);
void puzzle_boards_load(const u8 *b);
void puzzle_morguedoor_save(u8 *b);
void puzzle_morguedoor_load(const u8 *b);
void puzzle_timemachine_save(u8 *b);
void puzzle_timemachine_load(const u8 *b);
void puzzle_clock_save(u8 *b);
void puzzle_clock_load(const u8 *b);
void puzzle_fisherman_save(u8 *b);
void puzzle_fisherman_load(const u8 *b);

/* The pointer this frame, 640 x 480; with a pad, the centre of the part
 * in focus. */
extern int g_puzzle_x, g_puzzle_y;

/* The scene's graphic n (g_scene.graphicResourceIds) and sound n
 * (g_scene.soundResourceIds). */
resource_id puzzle_graphic(int n);
resource_id puzzle_sound(int n);

/* Plays graphic n's sound at the effects volume. */
void puzzle_play(int n);

/* Queues frame `frame` of graphic n at (x, y) of the 640 x 480 screen. */
void puzzle_queue(int n, int frame, int x, int y, int priority);

/* Draws frame `frame` of graphic n at (x, y), colour 0 transparent. */
void puzzle_draw_graphic(int n, int frame, int x, int y);

struct rect {
    int left, top, right, bottom;
};

/* sntrm.exe 0x41C0D0 Puzzle_VCR_inPolygon (a rectangle, edges in) */
/* For the pad: where in frame `frame` of graphic `id`, from its origin,
 * a click lands on it: the solid pixel nearest the frame's middle. */
void puzzle_solid_point(resource_id id, int frame, int *x, int *y);

int puzzle_in_rect(const struct rect *r, int x, int y);

/* sntrm.exe 0x422940 Puzzle_hitTest: whether (x, y) is inside the four
 * points from points[index]. */
int puzzle_hit_test(const int points[][2], int x, int y, int index);

/* sntrm.exe 0x42E490 Puzzle_hitTest2: the same, the ray longer. */
int puzzle_hit_test2(const int points[][2], int x, int y, int index);

/* sntrm.exe 0x420070 Puzzle_exit: back to the scene (Game_switchEvent-
 * Handler(Scene_handleEvent), with the scene's WM_ASYLUM_INIT). */
void puzzle_exit(void);

#endif /* SAN_PUZZLE_INT_H */
