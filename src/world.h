/*
 * world.h - the scene being played: its WorldStats, changed as the game
 * runs (the original's g_scene), and how it is entered and drawn.
 */

#ifndef SAN_WORLD_H
#define SAN_WORLD_H

#include "scene.h"

struct world {
    struct scene_file file;     /* file.world is the live state */
    int scene;                  /* 5..17 */
    int player;                 /* g_playerIndex */
    int view_x, view_y;         /* where the background's (0, 0) lands
                                 * on the view, when it is smaller */
    u32 tick;                   /* the game clock, ms (Game_getTick) */
    int object_x, object_y;     /* g_object_x / g_object_y: centre of the
                                 * tracked object's frame, or -1 */
};

extern struct world g_world;

/* sntrm.exe 0x40E460 Scene_enter, without sound, speech, the scene
 * title, and the scene script (not run yet). Returns 0 when the scene
 * file is missing. */
int world_enter(int scene);
void world_leave(void);

/* One frame of sntrm.exe 0x40B5B0 Scene_updateScene at game time `tick`
 * (ms): for now the objects (Object_update). */
void world_update(u32 tick);

/* The camera: the background pixel at the view's top left corner
 * (g_scene.xLeft, g_scene.yTop). */
int world_camera_x(void);
int world_camera_y(void);
void world_set_camera(int x, int y);

/* The background, the objects and the actors, through the draw queue
 * (sntrm.exe 0x40DD30 Scene_drawScene, partly). */
void world_draw(void);

/* The last action area under (x, y) in background pixels whose flags
 * match, as Scene_findActionArea type 2 searches; -1 when none. */
int world_action_at(int x, int y);

/* Outlines action area `index` in colour `colour`, for debugging. */
void world_outline_action(int index, u8 colour);

#endif /* SAN_WORLD_H */
