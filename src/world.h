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
    u32 next_frame;             /* tick of the next scene frame */
    u32 frames;                 /* g_screenUpdateCount: scene frames */
    u32 last_idle_line;         /* g_lastScreenUpdate */
    int encounter;              /* g_encounter_isRunning */
    int speech;                 /* a speech sound is playing */
    int no_wander;              /* g_actorUpdateEnabledCheck */
    int steer;                  /* while walking (status 1): 0 none, */
    int steer_x, steer_y;       /* 1 towards this background point, */
    int steer_dir;              /* 2 in this direction */
    int next_scene;             /* Game_switchScene asked by a script, or 0;
                                 * -1: the game quits (opcode 0x50) */
    int show_menu;              /* Menu_show asked by a script (opcode 0x62):
                                 * the game ends in the credits */
    int skip_draw;              /* g_skipDrawSceneFlag */
    int busy;                   /* g_globalFlag1: a script holds the player */
    int next_player;            /* g_scene.nextPlayer (chapter 9), or -1 */
    int run;                    /* not in the original: the player runs */
    int scene_flag1;            /* g_sceneFlag1 */
    /* The matte bars of movies and encounters (Encounter_drawScreen):
     * g_matteBarsHeight, g_matteVar1 (a movie), g_matteVar2,
     * g_matteInitialized, g_mattePlaySound, and the movie (0x5437B4). */
    int matte, matte_movie, matte_var2, matte_init, matte_sound, movie;
    int matte_bars;             /* the bars' height drawn this frame */
    int matte_once;             /* the bars go once they are back (a puzzle's) */
    int script_bars;            /* the bars of script opcode 0x3E */
    u8 matte_grey[768];         /* g_palette: the scene in grey */
    /* A camera pan (motion 2 and 5): g_scene_offsetIndex,
     * g_scene_offsetAdd, and the 4:3 view's start, g_scene_xLeft and
     * g_scene_yTop, all floats in the original. */
    float pan_index, pan_add, pan_x, pan_y;
    int pan_at;                 /* not in the original: the pan's place on its
                                 * longer axis, in the 4:3 view, which the wide
                                 * view's clamps may keep the camera from */
    u32 ambient_next[AMBIENT_MAX];  /* 0x5433E4: when a timed one plays */
    int ambient_done[AMBIENT_MAX];  /* 0x5433A8: a once one has played */
    int music_volume;               /* g_scene_music_volume (0x44E1D8) */
    int pointer_x, pointer_y;   /* the pointer on the background, for the
                                 * inventory's highlight; -1: none */
    int item_focus;             /* without a pointer, the lit item, or -1 */
    int object_x, object_y;     /* g_object_x / g_object_y: centre of the
                                 * tracked object's frame, or -1 */
};

extern struct world g_world;

/* sntrm.exe 0x40E460 Scene_enter, without sound, speech, the scene
 * title, and the scene script (not run yet). Returns 0 when the scene
 * file is missing. */
int world_enter(int scene);
void world_leave(void);

/* sntrm.exe 0x40E2C0 Scene_enterLoaded: scene `scene` with the world
 * record (WORLD_STATS_SIZE bytes) and scripts of a save file. The
 * player and the rest of the Game Stats are set after it; then
 * world_saved_player. Returns 0 when the scene file is missing. */
int world_enter_saved(int scene, const u8 *world, const u8 *scripts, u32 script_count);
void world_saved_player(void);

/* The scene's music, as Game_playIntro (0x41B630) starts it after the
 * opening movie; none when the scene has none. */
void world_play_music(void);

/* The game clock (Game_getTick) goes on from `tick` at the next
 * world_update (Sound_resetSoundTimerThread), the next scene frame due
 * at `next_frame` (g_nextScreenUpdate). */
void world_set_clock(u32 tick, u32 next_frame);

/* The game clock now (Game_getTick), as of the last world_update; the
 * last frame's time is g_world.tick. */
u32 world_clock(void);

/* When the next scene frame is due (g_nextScreenUpdate), a load's
 * included. */
u32 world_next_frame(void);

/* The scene runs in frames of WORLD_FRAME_MS (Scene_event_update,
 * 0x40F810, waits 55 ms after each). Runs the frames due at `tick` (ms):
 * sntrm.exe 0x40B5B0 Scene_updateScene, for now the actors and objects. */
#define WORLD_FRAME_MS 55
void world_update(u32 tick);

/* sntrm.exe 0x419660 Game_updateReverseStereo */
void world_update_reverse_stereo(void);

/* Walking by hand. sntrm.exe 0x40F8A0 Scene_event_clickDown, for the
 * right button: the player starts walking (status 1) or stops a
 * reaction. sntrm.exe 0x40FDB0 Scene_event_activate, for its release:
 * the player stands. While walking, g_world.steer picks the direction
 * each frame (sntrm.exe 0x40D190 Scene_updateMouse for a point). */
void world_walk_start(void);
void world_walk_stop(void);

/* WS_MOTION values: how the camera moves. */
#define WORLD_MOTION_FOLLOW 1   /* follows the player */

/* sntrm.exe 0x40DAE0 Scene_updateCoordinates: moves the camera. */
void world_update_camera(void);

/* --camera-check: the camera's range and the view past the art. */
void world_camera_check(void);

/* sntrm.exe 0x407930 Scene_world_getObjectIndexById and 0x407970
 * Scene_world_getActionAreaIndexById: the last record with that id, or
 * -1. */
int world_object_index(int id);
int world_action_index(int id);

/* The object with that id; a zeroed scratch record when there is none,
 * where the original wrote before its array. */
u8 *world_object_by_id(int id);

/* sntrm.exe 0x407C50 Object_checkFlags: visible and playing once. */
int world_object_playing(int id);
/* sntrm.exe 0x407BF0 Object_setNextFrame */
void world_object_start(int id, u32 flags);
/* sntrm.exe 0x407900 Object_disable */
void world_object_disable(int id);

/* sntrm.exe 0x405140 Scene_changePlayer */
void world_change_player(int index);

/* sntrm.exe 0x410690 Actor_direction: the direction from one point to
 * another, in 8 sectors of the original's angle tables. */
int world_direction(int x1, int y1, int x2, int y2);
/* sntrm.exe 0x4087A0 Actor_faceTarget: `from` 0 an object id, 1 an
 * action area id, 2 an actor, else the point (param, param). */
void world_face(int actor, int param, int from);

/* Whether (x, y) is in the scene's rectangle (WS_SCENE_RECTS). */
int world_in_scene_rect(int x, int y);

/* sntrm.exe 0x408980 Scene_findActionArea: the last action area that
 * holds (x, y) and whose flags match; type 1 counts only walkable
 * areas. -1 if none. */
int world_find_action_area(int type, int x, int y);

/* sntrm.exe 0x406970 Scene_rectIntersect: (x, y)-(x1, y1) meets
 * (x2, y2)-(x3, y3). */
int world_rects_meet(int x, int y, int x1, int y1, int x2, int y2, int x3, int y3);

/* sntrm.exe 0x4079A0 Scene_world_getRandomActionAreaIndexById: one of
 * the (at most 5 last) areas with that id, at random, or -1. */
int world_random_action_by_id(int id);

/* The camera: the background pixel at the view's top left corner
 * (g_scene.xLeft, g_scene.yTop). */
/* The left of the original 640 pixel view, which the scripts work with
 * (g_scene.xLeft); the wide view extends it on both sides. */
/* The width of the background the view shows: a room narrower than
 * the view (drawn centred), else the view's. */
int world_visible_width(void);
int world_view43_x(void);
void world_set_view43_x(int x);

/* Encounter_drawScreen's state machine for the matte bars, once a frame
 * while they are up. The bars, palette and movie are not drawn yet. */
void world_matte_step(void);

int world_camera_x(void);
int world_camera_y(void);
void world_set_camera(int x, int y);

/* The background, the objects and the actors, through the draw queue
 * (sntrm.exe 0x40DD30 Scene_drawScene, partly). */
void world_draw(void);

/* sntrm.exe 0x40AD80 Scene_drawRain, over the view at (x, y), w x h. */
void world_draw_rain(int x, int y, int w, int h);

/* The last action area under (x, y) in background pixels whose flags
 * match, as Scene_findActionArea type 2 searches; -1 when none. */
int world_action_at(int x, int y);

/* What a click hits (HitType in the original). */
enum { WORLD_HIT_AREA = 2, WORLD_HIT_OBJECT = 3, WORLD_HIT_ACTOR = 4 };

/* The inventory: the player's items in a ring around him while his
 * status is 6 or 10. Item i of n (0 ..) has its 40 x 40 icon at this
 * background point (Game_getSinCosValues, 0x41BBB0). */
int world_item_count(void);
void world_item_place(int i, int n, int *x, int *y);

/* A background point where a click hits the object, or 0. */
int world_object_point(int index, int *x, int *y);

/* sntrm.exe 0x4094C0 Sound_calculateVolumeAdjustement: a sound at a
 * background point, quieter the further it is from the player (or from
 * object_x, y when set), by `attenuation`; less delta * delta. */
int world_sound_volume(int x, int y, int attenuation, int delta);

/* sntrm.exe 0x409420 Sound_calculatePanningAtPoint: from the point's
 * place in the 640 wide view. */
int world_sound_pan(int x, int y);

/* sntrm.exe 0x409EC0 Sound_changeMusic: to entry `music` of pack 2, at
 * once (how 1) or with a fade (how 2); the change runs in the frames. */
void world_change_music(int music, int how);

/* Scene_handleEvent's WM_ASYLUM_INIT, back from a puzzle: the cursor,
 * the font, the palette and the translucency tables. */
void world_resume(void);

/* sntrm.exe 0x409BA0 Scene_updateAmbientSounds (the puzzles call it
 * too). */
void world_update_ambient(void);

/* sntrm.exe 0x4341E0 Scene_hitTestPixel: whether (x, y), relative to the
 * graphic's origin, lands on a non zero pixel of the frame. */
int world_hit_pixel(resource_id id, int frame, int x, int y, int mirrored);

/* sntrm.exe 0x4054C0 Screen_updatePalette: step 0 .. 20 of the scene
 * going grey (to g_world.matte_grey, 4 / 85 a step); from 21 the grey,
 * fading to black. */
void world_grey_step(int step);

/* The palette of the player's action area, or the scene's. */
resource_id world_scene_palette(void);

/* sntrm.exe 0x40EA50 Scene_hitTest, at a background point. */
int world_hit_test(int x, int y, int *type);
/* sntrm.exe 0x40E7F0 Scene_hitTestPlayer */
int world_hit_player(int x, int y);
/* sntrm.exe 0x40F050 Scene_handleHit */
void world_handle_hit(int index, int type);
/* sntrm.exe 0x40F8A0 Scene_event_clickDown, the left button, at a
 * background point. Returns what was hit and its type, or -1. */
int world_click(int x, int y, int walking, int *type);

/* The inventory: open (player status 6 or 10); open or close it as a
 * click on the player does (0 when it cannot); take item i (-1: none)
 * into the hand and close it; put the held item away. */
int world_inventory_open(void);
int world_toggle_inventory(void);
void world_pick_item(int i);
void world_drop_item(void);

/* What a hotspot answers to (an area's ACTION_TYPE, an object's or an
 * actor's action flags). */
enum {
    HOTSPOT_LOOK = 1,
    HOTSPOT_TALK = 2,
    HOTSPOT_USE = 4,
    HOTSPOT_TAKES_ITEMS = 8,    /* the only ones hit while an item is held */
    HOTSPOT_TALK_OTHER = 16
};

/* The scene's cursors (WS_CURSORS) by slot. Each is the pointer's arrow
 * with an icon; frame 0 of the look cursor is the plain arrow. */
enum {
    CURSOR_SLOT_WALK = 0,       /* 0 .. 7, by direction */
    CURSOR_SLOT_USE = 8,
    CURSOR_SLOT_LOOK = 9,
    CURSOR_SLOT_TALK = 10,
    CURSOR_SLOT_ITEMS = 11,     /* over the player: the items' ring */
    CURSOR_SLOT_TALK_OTHER = 12 /* and chapter 2's other player's arrow */
};

/* sntrm.exe 0x40D580 Scene_updateCursor: the cursor's shape for the
 * pointer at background (x, y); `walking`: the right button is held. */
void world_update_cursor(int x, int y, int walking);
/* The cursor slot (WS_CURSORS) for a hotspot's action flags, or -1. */
int world_hotspot_cursor(u32 action_type);

/* Hotspots for the direct controls: what a click could use now, with a
 * background point on screen where it lies and the background box
 * around it (an area's polygon, an object's or an actor's frame). */
struct world_hotspot {
    int index, type;    /* as world_hit_test gives */
    int x, y;
    int left, top, right, bottom;
    u32 action;         /* its action flags */
};
int world_hotspots(struct world_hotspot *out, int max);
/* The background box of an actor's frame, when it is visible. */
int world_actor_box(int index, int *l, int *t, int *r, int *b);
/* What a click on the hotspot does. */
void world_use_hotspot(int index, int type);

/* Outlines action area `index` in colour `colour`, for debugging. */
void world_outline_action(int index, u8 colour);

#endif /* SAN_WORLD_H */
