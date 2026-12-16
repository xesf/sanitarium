/*
 * scene.h - the SCN.xxx scene files.
 *
 * Scene n (5..17) is chapter n - 4. A file is:
 *   char[6]  "DFISCN"
 *   block    World Stats   one record of 0xE8678 bytes (g_scene in IDA)
 *   block    Game Polies   numPolys records of 1620 bytes
 *   block    Action Lists  numScripts records of 7096 bytes
 * Each block starts with u32 record size and u32 record count, as read by
 * Resource_readFile (sntrm.exe 0x410D10) and written by Savegame_write
 * (0x411630). Scene_load is at 0x4111C0.
 *
 * Only the WorldStats fields named below have been checked against the
 * data so far. The rest of the record is kept as bytes until each module
 * that uses it is reimplemented (see NOTES.md).
 */

#ifndef SAN_SCENE_H
#define SAN_SCENE_H

#include "resource.h"

#define SCENE_FIRST 5
#define SCENE_LAST 17

#define WORLD_STATS_SIZE 0xE8678
#define POLYGON_RECORD_SIZE 1620
#define SCRIPT_RECORD_SIZE 7096
#define SCRIPT_COUNTER 0x1BB4      /* reset when queued (0x401090) */

/* WorldStats offsets, checked against SCN.005 .. SCN.017. */
enum {
    WS_CHAPTER = 0x00,          /* u32, scene - 4 */
    WS_X_LEFT = 0x04,           /* s32, camera */
    WS_Y_TOP = 0x08,
    WS_BOUNDING_RECT = 0x0C,    /* 4 x s32: the scroll rect, set on entry */
    WS_BACKGROUND = 0x1C,       /* resource id of the background graphic */
    WS_CURSORS = 0x20,          /* resource ids of the cursors (scroll, hand,
                                 * look, talk, grab ...) up to WS_PALETTE */
    WS_FONT1 = 0x54,            /* fonts, among the cursors: speech in */
    WS_FONT2 = 0x58,            /* encounter keywords already chosen */
    WS_FONT3 = 0x5C,            /* "{" texts, and the others */
    WS_PALETTE = 0x60,          /* resource id of the palette graphic */
    WS_SHADE_TABLES = 0x64,     /* 3 resource ids of 64 KB colour tables */
    WS_COORDS = 0x98,           /* 3 x s32: a pan's target x, y, step */
    WS_ENCOUNTER_ARROWS = 0x74, /* 2 resource ids: scroll up, down */
    WS_ENCOUNTER_FRAME = 0x7C,  /* the dialogue box, opening frames */
    WS_WIDTH = 0x80,            /* s32, the background's size */
    WS_HEIGHT = 0x84,
    WS_MOTION = 0x88,           /* s32, how the camera moves (world.h) */
    WS_ACTION_COUNT = 0x90,     /* u32, action areas */
    WS_OBJECT_COUNT = 0x94,     /* u32, objects ("barriers" in 2010) */
    WS_ACTOR_COUNT = 0xB4,      /* u32 */
    WS_STEREO_REVERSED = 0xB8,  /* s32, the "Reverse Stereo" setting */
    WS_SCENE_RECTS = 0xBC,      /* RECTs (4 x s32) the actors stay in */
    WS_SCENE_RECT = 0x11C,      /* s32, the one in use */
    WS_SCENE_SCRIPT = 0x124,    /* s32, queued on entry (1 in every scene) */
    WS_ITEM_HOVER = 0x120,      /* field_120: item under the pointer + 1 */
    WS_RESOURCES = 0x128,       /* the scene's own graphics: palettes,
                                 * fonts, the extra cursors ... */
    WS_TITLE_GRAPHIC = 0x2B8,   /* the title shown while the scene loads */
    WS_TITLE_PALETTE = 0x2BC,
    WS_PLAYER_TYPE = 0x2C0,     /* s32: whose voice the player has (0 Max,
                                 * 1 .. 3), set on entry per chapter */
    WS_SOUNDS = 0x2C4,          /* soundResourceIds: the scene's own sounds
                                 * (pack 6 for chapter 2) */
    WS_AMBIENT = 0x38C,         /* AMBIENT_RECORD_SIZE each, up to 15 */
    WS_AMBIENT_COUNT = 0x6D4,   /* s32 */
    WS_MUSIC_STATUS = 0x6D8,    /* u8: 1 playing, 2 4 8 the fade (world.c) */
    WS_MUSIC_CURRENT = 0x6DC,   /* s32, entry in pack 2; MUSIC_NONE */
    WS_MUSIC_CHANGE = 0x6E0,    /* s32, 1: a change is under way */
    WS_MUSIC_NEXT = 0x6E4,      /* s32, the entry to change to */
    WS_MUSIC_NEXT_STATUS = 0x6E8, /* s32, how: 1 at once, 2 a fade in */
    WS_OBJECTS = 0x6EC,         /* OBJECT_RECORD_SIZE each */
    WS_SCRIPT_COUNT = 0xD6A44,  /* u32 numScripts: the Action Lists block's count
                                 * (checked in SCN.005, 006, 017) */
    WS_ITEM_ICONS_LIT = 0xD6A48, /* resource id per item 1 .. 16 (+4 * item;
                                 * +0 holds the polygon count) */
    WS_ITEM_ICONS = 0xD6A88,    /* resource id per item 1 .. 16 */
    WS_ITEM_CURSORS = 0xD6AC8,  /* the cursor while holding item 1 .. 16
                                 * (cursorResourcesAlternate[31 + item]) */
    WS_ITEM_CURSORS_ACTIVE = 0xD6B08, /* the same over something it can
                                 * be used on ([47 + item]) */
    WS_ACTORS = 0xA6D6C,        /* ACTOR_RECORD_SIZE each */
    WS_PATHS = 0xC4F74,         /* PATH_RECORD_SIZE each, one per actor */
    WS_ACTIONS = 0xD6B4C        /* ACTION_RECORD_SIZE each */
};

/* An ambient sound, from WS_AMBIENT (Scene_updateAmbientSounds,
 * 0x409BA0, steps 0x38; 15 of them end at WS_AMBIENT_COUNT). Checked in
 * all 13 files: resources in the scene's pack, flags game flags. */
#define AMBIENT_RECORD_SIZE 0x38
#define AMBIENT_MAX 15
enum {
    AMBIENT_POSITIONAL = 0x00,  /* s32: volume and pan from x, y */
    AMBIENT_FLAGS = 0x04,       /* u8: AMBIENT_LOOP .. */
    AMBIENT_RESOURCE = 0x08,
    AMBIENT_DELTA = 0x0C,       /* s32: the volume less delta * delta */
    AMBIENT_ATTENUATION = 0x10, /* s32: how far it carries */
    AMBIENT_DELAY = 0x14,       /* s32: minutes, or seconds when < 0 */
    AMBIENT_GAME_FLAGS = 0x18,  /* 6 x s32, game_flags_match */
    AMBIENT_X = 0x30,
    AMBIENT_Y = 0x34
};
enum {
    AMBIENT_LOOP = 1,
    AMBIENT_RANDOM = 2,         /* 10 chances in 10000 a frame */
    AMBIENT_TIMED = 4,          /* every AMBIENT_DELAY */
    AMBIENT_ONCE = 8
};
#define MUSIC_NONE (-666)

/* An object's sound slot (Object_playSounds, 0x409880): resource, loops,
 * attenuation, delta. Its frame sounds: resource, frame, slot,
 * attenuation, loops, delta; in frame order, ended by resource 0. */
#define OBJ_SLOT_SIZE 16
#define OBJ_SLOTS 16
#define OBJ_FRAME_SOUND_SIZE 24
#define OBJ_FRAME_SOUNDS_MAX 50

/* An actor record, from WS_ACTORS. 0x9A4 bytes: the stride of
 * g_scene.actors in the export (2468 * index); the 2010 script read
 * 0x9A0 and drifted. With 0x9A4, every actor's resource id at +0x08 lies in
 * the scene's pack or a shared one, in all 13 files. */
#define ACTOR_RECORD_SIZE 0x9A4
/* Offsets from Actor_draw (0x40E050), which walks a pointer to the flags
 * and reads the other fields relative to it. */
enum {
    ACTOR_X = 0x00,             /* drawing offset from the position */
    ACTOR_Y = 0x04,
    ACTOR_RESOURCE = 0x08,
    ACTOR_MASK_OBJECT = 0x0C,   /* object whose mask hides the actor */
    ACTOR_FRAME = 0x10,
    ACTOR_FRAME_COUNT = 0x14,   /* frames >= count play backwards */
    ACTOR_X1 = 0x18,            /* position in the background */
    ACTOR_Y1 = 0x1C,
    ACTOR_RECT = 0x28,          /* 4 x s32, relative to x1, y1 */
    ACTOR_X2 = 0x20,            /* the feet, from the top left */
    ACTOR_Y2 = 0x24,
    ACTOR_AREA = 0x64,          /* walkable area the feet are in */
    ACTOR_DIRECTION = 0x38,     /* 0..7; 5 and up are drawn mirrored */
    ACTOR_STATUS = 0x40,
    ACTOR_PRIORITY = 0x48,
    ACTOR_FLAGS = 0x4C,
    ACTOR_REACTIONS = 0x618,    /* 8 x s32: inventory items (1 .. 16) */
    ACTOR_FIELD_638 = 0x638,    /* set by scripts; while set, a click
                                 * on the player cancels (0x40F8A0) */
    ACTOR_GRAPHICS = 0x654,     /* 55 resource ids, see actor.h */
    ACTOR_NAME = 0x730,         /* 52 bytes? NUL terminated */
    ACTOR_STEPS_NS = 0x830,     /* 20 x s32: pixels per walking frame, */
    ACTOR_STEPS_DIAGONAL = 0x880, /* north and south, diagonal, */
    ACTOR_STEPS_EW = 0x8D0,     /* east and west */
    ACTOR_WANDER_AREA = 0x920,  /* action area id to wander in, or -1 */
    ACTOR_LAST_UPDATE = 0x928,  /* frame count of its last idle check */
    ACTOR_SCRIPT = 0x92C,       /* run when clicked (Scene_handleHit) */
    ACTOR_ACTION_FLAGS = 0x930, /* bits the scripts test */
    ACTOR_BEHIND_SET = 0x934,   /* field_934: an object set its priority */
    ACTOR_FIELD_938 = 0x938,    /* set to 1 by Scene_processUpdateList */
    ACTOR_SOUND = 0x93C,        /* speech resource playing, or 0 */
    ACTOR_COUNT_VALUE = 0x940,  /* numberValue01: a count kept with items */
    ACTOR_KIND = 0x944,         /* 0 person; 1 and 4 walk anywhere;
                                 * 5 has no standing animation */
    ACTOR_HALF_WIDTH = 0x948,   /* the feet's box for collisions */
    ACTOR_HALF_HEIGHT = 0x94C,
    ACTOR_REFLECTION = 0x970,   /* drawn reflected (Actor_updateDirection) */
    ACTOR_HAS_REFLECTION = 0x974, /* field_974: actor REFLECTED_BY is its */
    ACTOR_REFLECT_TYPE = 0x978, /* field_978: the mirror's side, 0 .. 8 */
    ACTOR_REFLECT_AREA = 0x97C, /* actionIdx1: reflected only inside, or -1 */
    ACTOR_REFLECTED_BY = 0x980,   /* reflection (opcode 0x5D) */
    ACTOR_REFLECT_X = 0x984,    /* field_984 / 988: the mirror's line */
    ACTOR_REFLECT_Y = 0x988,
    ACTOR_REFLECT_DX = 0x98C,   /* field_98C / 990: added to the image */
    ACTOR_REFLECT_DY = 0x990,
    ACTOR_REFLECT_ENDS = 0x994, /* field_994 .. 9A0: the line's ends, 1000
                                 * on each side at 30 degrees (unread) */
    ACTOR_SOUND_ATTENUATION = 0x968, /* field_968: of ACTOR_SOUND */
    ACTOR_TRANSPARENCY = 0x96C  /* table + 1 for the draw queue, or 0 */
};
/* Direction +0x38: `cmp [edi+0x38], 5` in Actor_getGraphicsFlags
 * (0x40A191). Status +0x40: the last store of Actor_updateStatus
 * (0x4075E9). Graphics +0x654: with it, all 3070 non-zero ids of the 13
 * files are resource ids, and Actor_updateStatus reads slot 15 at actor
 * base + 0x690 (0x4072FC). */

enum {
    ACTOR_VISIBLE = 0x1,
    ACTOR_MASKED = 0x2          /* kActorFlagMasked */
};

/* An action area record, from WS_ACTIONS. 180 bytes: the stride of
 * Scene_world_getActionAreaIndexById (0x407970). In all 13 files the
 * records end at the count, followed by zero bytes. Ids repeat in some
 * scenes; lookups go from the last record down, as in the original. */
#define ACTION_RECORD_SIZE 180
enum {
    ACTION_NAME = 0x00,         /* 52 bytes */
    ACTION_ID = 0x34,
    ACTION_FLAGS = 0x48,        /* 1: walkable */
    ACTION_SCRIPT = 0x4C,       /* script run when an actor walks in */
    ACTION_SCRIPT_LEAVE = 0x50, /* script run when an actor walks out */
    ACTION_TYPE = 0x54,
    ACTION_GAME_FLAGS = 0x58,   /* 10 x s32, see game.h */
    ACTION_POLYGON = 0x84,      /* index into the scene's polygons */
    ACTION_PALETTE = 0x98,      /* palette faded to when the player enters */
    ACTION_LINKS = 0x9C         /* 5 x s32: ids of the areas it joins */
};
/* The flags end one dword before the polygon index: Scene_findActionArea
 * walks &actions[i].polyIndex and reads the flags at polyIndex - 44. Both
 * +0x80 and +0x84 hold valid polygon indexes in the data; +0x54 holds the
 * type, so the flags cannot start there, which leaves +0x84. */

/* An object record, from WS_OBJECTS. Checked against SCN.005 .. SCN.017:
 * every resource id lies in the scene's own pack; the priority offset is
 * the one Actor_updateAndDraw reads (flags + 35 dwords), and the
 * translucency field the one Object_draw reads (0x40E1A0). */
#define OBJECT_RECORD_SIZE 0x6A8
#define OBJECT_FLAG_COUNT 10
enum {
    OBJ_ID = 0x00,
    OBJ_RESOURCE = 0x04,
    OBJ_X = 0x08,
    OBJ_Y = 0x0C,
    OBJ_RECT = 0x10,            /* 4 x s32, relative to x, y */
    OBJ_FRAME = 0x24,
    OBJ_FRAME_COUNT = 0x28,
    OBJ_FLAGS = 0x38,
    OBJ_STATUS = 0x3C,          /* 4 for every object in the files */
    OBJ_NAME = 0x40,            /* 52 bytes */
    OBJ_GAME_FLAGS = 0x8C,      /* OBJECT_FLAG_COUNT x s32, see game.h */
    OBJ_FPS = 0xB4,             /* frames a second */
    OBJ_TICK = 0xB8,            /* last frame change, ms */
    OBJ_WAIT = 0xBC,            /* seconds between random restarts */
    OBJ_CHANCE = 0xC0,          /* 1 in n per frame to restart */
    OBJ_MASK_LINE = 0x74,       /* 4 x s32: with flag 2, actors above the
                                 * line from (l, t) to (r, b) are behind */
    OBJ_MASK_POLYGON = 0x84,    /* with flag 0x40, actors inside are behind */
    OBJ_ACTION_FLAGS = 0x88,    /* bits the scripts test (0x1A .. 0x3A) */
    OBJ_PRIORITY = 0xC4,
    OBJ_SCRIPT = 0xC8,          /* run when clicked (Scene_handleHit) */
    OBJ_SOUND = 0x6A0,          /* a sound playing, stopped by a click */
    OBJ_SOUND_ATTENUATION = 0x6A4, /* field_6A4: of OBJ_SOUND */
    OBJ_SOUND_SLOTS = 0xCC,     /* 16 x OBJ_SLOT_SIZE: the sounds playing */
    OBJ_FRAME_SOUNDS = 0x1CC,   /* 50 x OBJ_FRAME_SOUND_SIZE, by frame */
    OBJ_SOUND_X = 0x680,        /* where they come from; 0, 0: the frame's */
    OBJ_SOUND_Y = 0x684,        /* centre */
    OBJ_TRANSPARENCY = 0x67C,   /* 1..3 crossfade, 4.. translucent */
    OBJ_TRACK = 0x688,          /* 1: the frame centre is followed */
    OBJ_RANDOM_IDS = 0x68C      /* 5 resource ids an idle object picks from
                                 * (0: none), Object_getRandomResourceId */
};
/* +0x3C .. +0x68C: Object_update (0x40CBD0, decompiled in IDA) walks a
 * pointer at +0xBC and reads these relative to it. */

/* Object flags, as Object_draw and Object_isVisible test them. */
enum {
    OBJECT_VISIBLE = 0x1,
    OBJECT_MASK_BY_LINE = 0x2,  /* actors above OBJ_MASK_LINE are behind */
    OBJECT_MASKS_ACTORS = 0x4,  /* not drawn: a mask for actors behind it */
    OBJECT_ONCE = 0x8,          /* plays forward once */
    OBJECT_IDLE = 0x10,         /* plays, then waits and restarts at random */
    OBJECT_LOOP = 0x20,
    OBJECT_BOUNCE_UP = 0x200,   /* ping-pong, going forward */
    OBJECT_BOUNCE_DOWN = 0x400, /* ping-pong, going back */
    OBJECT_RANDOM_STEP = 0x800, /* one frame on at random, every wait */
    OBJECT_MASK_BY_POLYGON = 0x40, /* actors in OBJ_MASK_POLYGON are behind */
    OBJECT_MIRROR = 0x1000,     /* drawn with SCREEN_FLAG_MIRROR */
    OBJECT_ONLY_IN_FRONT = 0x2000, /* OBJECT_HIDDEN until an actor has been
                                  * behind it (Scene_processUpdateList) */
    OBJECT_HIDDEN = 0x4000,
    OBJECT_IN_FRONT = 0x8000,   /* an actor has been behind it */
    OBJECT_ONCE_BACK = 0x10000, /* plays backward once */
    OBJECT_SLOW_DOWN = 0x40000, /* slows at the last frame, then stops */
    OBJECT_DESTROYED = 0x20000, /* Object_disableAndRemoveFromQueue */
    /* Every way of playing: the scripts clear these (0xFFFEF1C7) or test
     * them. */
    OBJECT_ANIMATING = 0x10E38
};

struct scene_file {
    int number;
    u8 *world;                  /* WORLD_STATS_SIZE bytes */
    u32 polygon_count;
    u8 *polygons;
    u32 script_count;
    u8 *scripts;
};

/* Loads SCN.<number>. Returns 0 if the file is missing; fatal if damaged. */
int scene_file_load(int number, struct scene_file *out);
void scene_file_free(struct scene_file *scene);

static inline u32 scene_world_u32(const struct scene_file *scene, u32 offset)
{
    return rd_u32(scene->world + offset);
}

static inline u8 *scene_object(const struct scene_file *scene, int index)
{
    return scene->world + WS_OBJECTS + (u32)index * OBJECT_RECORD_SIZE;
}

static inline u8 *scene_actor(const struct scene_file *scene, int index)
{
    return scene->world + WS_ACTORS + (u32)index * ACTOR_RECORD_SIZE;
}

static inline u8 *scene_action(const struct scene_file *scene, int index)
{
    return scene->world + WS_ACTIONS + (u32)index * ACTION_RECORD_SIZE;
}

static inline const u8 *scene_polygon(const struct scene_file *scene, int index)
{
    if (index < 0 || (u32)index >= scene->polygon_count) {
        return NULL;
    }
    return scene->polygons + (u32)index * POLYGON_RECORD_SIZE;
}

/* An actor's walk: up to 120 points and the direction to each.
 * Checked in sntrm.exe 0x407DD0 (the block of actor 0 is at 0x51FA94). */
#define PATH_RECORD_SIZE 1448
#define PATH_MAX_POINTS 120
enum {
    PATH_COUNT = 0,
    PATH_CURRENT = 4,
    PATH_POINTS = 8,            /* s32 x, y */
    PATH_DIRECTIONS = 968       /* s32 */
};

static inline u8 *scene_path(const struct scene_file *scene, int actor)
{
    return scene->world + WS_PATHS + (u32)actor * PATH_RECORD_SIZE;
}

static inline int scene_actor_count(const struct scene_file *scene)
{
    return (int)scene_world_u32(scene, WS_ACTOR_COUNT);
}

static inline int scene_action_count(const struct scene_file *scene)
{
    return (int)scene_world_u32(scene, WS_ACTION_COUNT);
}

static inline int scene_object_count(const struct scene_file *scene)
{
    return (int)scene_world_u32(scene, WS_OBJECT_COUNT);
}

#endif /* SAN_SCENE_H */
