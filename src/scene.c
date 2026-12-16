/*
 * scene.c - the SCN.xxx scene files (see scene.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "scene.h"

/* sntrm.exe 0x410D10 Resource_readFile: a block of `count` records of
 * `size` bytes, preceded by the size and count it was written with. The
 * original fails when they differ from what it expects. */
static u8 *read_block(FILE *f, const char *path, const char *what, u32 size, u32 *count,
                      int fixed_count)
{
    u8 header[8];
    u8 *data;
    u32 file_size, file_count;

    if (fread(header, 8, 1, f) != 1) {
        san_fatal("%s: cannot read %s", path, what);
    }
    file_size = rd_u32(header);
    file_count = rd_u32(header + 4);
    if (file_size != size || (fixed_count && file_count != *count)) {
        san_fatal("%s: %s has records of %u x %u bytes, expected %u", path, what,
                  (unsigned)file_count, (unsigned)file_size, (unsigned)size);
    }
    *count = file_count;
    if (file_count == 0) {
        return NULL;
    }
    data = malloc((size_t)size * file_count);
    if (data == NULL) {
        san_fatal("Out of memory reading %s", what);
    }
    if (fread(data, size, file_count, f) != file_count) {
        san_fatal("%s: %s is cut short", path, what);
    }
    return data;
}

/* sntrm.exe 0x4111C0 Scene_load */
int scene_file_load(int number, struct scene_file *out)
{
    char name[16];
    char path[1024];
    char magic[6];
    u32 one = 1;
    FILE *f;

    memset(out, 0, sizeof(*out));
    snprintf(name, sizeof(name), "SCN.%03d", number);
    if (!platform_find_data_file(name, path, sizeof(path))) {
        return 0;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    if (fread(magic, 6, 1, f) != 1 || memcmp(magic, "DFISCN", 6) != 0) {
        san_fatal("%s: Read Error", path);
    }
    out->number = number;
    out->world = read_block(f, path, "World Stats", WORLD_STATS_SIZE, &one, 1);
    out->polygons = read_block(f, path, "Game Polies", POLYGON_RECORD_SIZE, &out->polygon_count, 0);
    out->scripts = read_block(f, path, "Action Lists", SCRIPT_RECORD_SIZE, &out->script_count, 0);
    fclose(f);
    if (scene_world_u32(out, WS_OBJECT_COUNT)
        > (WORLD_STATS_SIZE - WS_OBJECTS) / OBJECT_RECORD_SIZE) {
        san_fatal("%s: too many objects", path);
    }
    if (scene_world_u32(out, WS_ACTOR_COUNT) > (WS_ACTIONS - WS_ACTORS) / ACTOR_RECORD_SIZE
        || scene_world_u32(out, WS_ACTION_COUNT)
               > (WORLD_STATS_SIZE - WS_ACTIONS) / ACTION_RECORD_SIZE) {
        san_fatal("%s: too many actors or action areas", path);
    }

    san_log("scene: %s chapter %u, %u polygons, %u scripts\n", path,
            (unsigned)scene_world_u32(out, WS_CHAPTER), (unsigned)out->polygon_count,
            (unsigned)out->script_count);
    return 1;
}

void scene_file_free(struct scene_file *scene)
{
    free(scene->world);
    free(scene->polygons);
    free(scene->scripts);
    memset(scene, 0, sizeof(*scene));
}
