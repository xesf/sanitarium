/*
 * debug.h - the debug menu and overlays (not in the original).
 *
 * Only with --debug or SAN_DEBUG. F1, or Select held with Start on a
 * pad, opens the menu over the game; up and down choose a line, left and
 * right change it (L1 / R1 or Page Up / Down by 10 / 100), A or Return
 * runs it, B or Escape closes the menu. Every option also has a command
 * line flag (main.c), so --shot runs can use it.
 */

#ifndef SAN_DEBUG_H
#define SAN_DEBUG_H

enum debug_camera {
    DEBUG_CAMERA_FOLLOW,    /* as the original: on the player */
    DEBUG_CAMERA_FREE       /* WASD, the right stick (and the edges) */
};

struct debug_state {
    int enabled;            /* --debug: the menu can open */
    int open;
    int line;               /* the chosen line */
    enum debug_camera camera;
    int edge_scroll;        /* the free camera also scrolls at the edges */
    int show_areas;         /* outline the action areas */
    int show_actors;        /* the actors' frames and feet */
    int show_hotspots;      /* what the direct controls can focus */
    int show_fps;
    int paused;
    int step;               /* frames to run while paused */
    int scene, flag, script, movie, encounter; /* the numbers the lines work on */
    float fps;
};

extern struct debug_state g_debug;

/* "areas,actors,hotspots,fps": sets those overlays; 0 for an unknown
 * name. */
int debug_overlays(const char *list);

/* Once a frame: opens or closes the menu and runs its lines, opens the
 * walkthrough checklist (for every player, debug mode or not) and runs an
 * autoplay the menu started while both are shut. Returns 1 while the
 * menu or the checklist is open (it takes the input). */
int debug_update(void);

/* The overlays, then the menu, over the frame. */
void debug_draw(void);

/* Whether the world should run this frame (not paused, or stepping). */
int debug_run_frame(void);

#endif /* SAN_DEBUG_H */
