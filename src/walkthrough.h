/*
 * walkthrough.h - a checklist of each chapter's steps, ticked from the
 * game's own state, and an autoplay that performs them (not in the
 * original; a debugging and testing aid).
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

/* How many chapters have steps written. */
int walkthrough_chapter_count(void);

/* The checklist panel over the scene (with --debug: F3, Select + Y on a
 * pad, or the debug menu's line). While it is open it takes the
 * directions: up and down scroll, left and right change the chapter;
 * Cancel or the same key closes it. */
extern int g_walkthrough_panel;
void walkthrough_panel_open(int open);
/* Once a frame while open: returns 1 (it takes the input). */
int walkthrough_panel_update(void);
void walkthrough_panel_draw(void);

/* Autoplay: chapter `chapter`'s steps, one after another. Start it in
 * the chapter's first scene. Then once a frame, before the input is
 * handed to the world, puzzles and encounters: it presses actions or
 * uses hotspots, and prints each step's PASS or FAIL. Returns 0 while
 * it runs, 1 when the chapter's last step passed, -1 on a failure. */
int walkthrough_autoplay_start(int chapter);
int walkthrough_autoplay_frame(void);
int walkthrough_autoplay_active(void);

#endif /* SAN_WALKTHROUGH_H */
