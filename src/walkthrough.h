/*
 * walkthrough.h - a checklist of each chapter's steps, ticked from the
 * game's own state, and an autoplay that performs them (not in the
 * original: the checklist is a player's guide, the autoplay a testing
 * tool for debug mode).
 *
 * The chapters are the walkthroughs' nine: 1 the tower cells (scene 5)
 * .. 9 (scenes 16 and 17). Each step names what proves it happened (a
 * game flag, an object gone, an encounter run, a later scene) and how
 * the autoplay does it (the same calls the pad's Confirm, the inventory
 * and the puzzles' pad focus make). See docs/walkthrough.md.
 */

#ifndef SAN_WALKTHROUGH_H
#define SAN_WALKTHROUGH_H

/* The walkthrough chapter (1 .. 9) a scene (5 .. 17) belongs to, or 0. */
int walkthrough_chapter_of_scene(int scene);

/* The scene chapter n's autoplay starts in (its first one), or 0. */
int walkthrough_chapter_scene(int chapter);

/* How many chapters have steps written. */
int walkthrough_chapter_count(void);

/* The checklist panel over the scene, a guide for every player: F3,
 * Select + Y on a pad, or the debug menu's line. While it is open it
 * takes the directions: up and down scroll, left and right change the
 * chapter; Cancel or the same key closes it. */
extern int g_walkthrough_panel;
void walkthrough_panel_open(int open);
/* Once a frame while open: returns 1 (it takes the input). */
int walkthrough_panel_update(void);
void walkthrough_panel_draw(void);

/* Autoplay, a testing tool (only in debug mode): chapter `chapter`'s
 * steps, one after another, from the game's state (steps already done
 * are skipped). Then once a frame, before the input is handed to the
 * world, puzzles and encounters: it presses actions or uses hotspots,
 * and prints each step's PASS or FAIL. Returns 0 while it runs, 1 when
 * the chapter's last step passed, -1 on a failure or a stop. Each run
 * writes its log (walkthrough_set_log). */
int walkthrough_autoplay_start(int chapter);
int walkthrough_autoplay_frame(void);
int walkthrough_autoplay_active(void);

/* The debug menu's line: starts the current scene's chapter, driven by
 * walkthrough_autoplay_menu_frame (debug_update), or stops a run. */
void walkthrough_autoplay_toggle(void);
void walkthrough_autoplay_menu_frame(void);
/* Stops a run in the window when Cancel or the menu key is pressed (it
 * takes the press): 1 when it did. */
int walkthrough_autoplay_cancel(void);

/* The log's file (--walkthrough-log); NULL: walkthrough.log in the save
 * folder. */
void walkthrough_set_log(const char *path);

#endif /* SAN_WALKTHROUGH_H */
