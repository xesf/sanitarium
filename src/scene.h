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

/* WorldStats offsets, checked against SCN.005 .. SCN.017. */
enum {
    WS_CHAPTER = 0x00,          /* u32, scene - 4 */
    WS_X_LEFT = 0x04,           /* s32, camera */
    WS_Y_TOP = 0x08,
    WS_BOUNDING_RECT = 0x0C,    /* 4 x s32 */
    WS_BACKGROUND = 0x1C,       /* resource id of the background graphic */
    WS_CURSORS = 0x20,          /* resource ids of the cursors (scroll, hand,
                                 * look, talk, grab ...) up to WS_PALETTE */
    WS_PALETTE = 0x60,          /* resource id of the palette graphic */
    WS_SHADE_TABLES = 0x64      /* 3 resource ids of 64 KB colour tables */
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

#endif /* SAN_SCENE_H */
