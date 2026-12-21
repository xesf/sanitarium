/*
 * scene.c - the SCN.xxx scene files (see scene.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "release.h"
#include "scene.h"
#include "script.h"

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
    if (!release_find(RELEASE_FILES_SCN, name, path, sizeof(path))) {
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
    if (scene_world_u32(out, WS_ACTOR_COUNT) > (WS_PATHS - WS_ACTORS) / ACTOR_RECORD_SIZE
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

/* Every field offset lies inside its record, and the arrays of the
 * WorldStats do not overlap (offsets checked against the data in
 * NOTES.md). */
SAN_STATIC_ASSERT(WS_ACTIONS + 4 <= WORLD_STATS_SIZE, ws_actions_in_record);
SAN_STATIC_ASSERT(WS_AMBIENT + AMBIENT_MAX * AMBIENT_RECORD_SIZE == WS_AMBIENT_COUNT,
                  ambient_before_count);
SAN_STATIC_ASSERT(AMBIENT_Y + 4 == AMBIENT_RECORD_SIZE, ambient_record_size);
SAN_STATIC_ASSERT(WS_MUSIC_NEXT_STATUS + 4 == WS_OBJECTS, music_before_objects);
SAN_STATIC_ASSERT(OBJ_SOUND_SLOTS + OBJ_SLOTS * OBJ_SLOT_SIZE == OBJ_FRAME_SOUNDS, slots_before_frames);
SAN_STATIC_ASSERT(OBJ_FRAME_SOUNDS + OBJ_FRAME_SOUNDS_MAX * OBJ_FRAME_SOUND_SIZE == OBJ_TRANSPARENCY,
                  frame_sounds_before_transparency);
SAN_STATIC_ASSERT(WS_ACTION_COUNT + 4 <= WORLD_STATS_SIZE, ws_action_count_in_record);
SAN_STATIC_ASSERT(WS_ACTORS + 4 <= WORLD_STATS_SIZE, ws_actors_in_record);
SAN_STATIC_ASSERT(WS_ACTOR_COUNT + 4 <= WORLD_STATS_SIZE, ws_actor_count_in_record);
SAN_STATIC_ASSERT(WS_BACKGROUND + 4 <= WORLD_STATS_SIZE, ws_background_in_record);
SAN_STATIC_ASSERT(WS_BOUNDING_RECT + 4 <= WORLD_STATS_SIZE, ws_bounding_rect_in_record);
SAN_STATIC_ASSERT(WS_CHAPTER + 4 <= WORLD_STATS_SIZE, ws_chapter_in_record);
SAN_STATIC_ASSERT(WS_COORDS + 4 <= WORLD_STATS_SIZE, ws_coords_in_record);
SAN_STATIC_ASSERT(WS_CURSORS + 4 <= WORLD_STATS_SIZE, ws_cursors_in_record);
SAN_STATIC_ASSERT(WS_HEIGHT + 4 <= WORLD_STATS_SIZE, ws_height_in_record);
SAN_STATIC_ASSERT(WS_MOTION + 4 <= WORLD_STATS_SIZE, ws_motion_in_record);
SAN_STATIC_ASSERT(WS_OBJECTS + 4 <= WORLD_STATS_SIZE, ws_objects_in_record);
SAN_STATIC_ASSERT(WS_OBJECT_COUNT + 4 <= WORLD_STATS_SIZE, ws_object_count_in_record);
SAN_STATIC_ASSERT(WS_PALETTE + 4 <= WORLD_STATS_SIZE, ws_palette_in_record);
SAN_STATIC_ASSERT(WS_PATHS + 4 <= WORLD_STATS_SIZE, ws_paths_in_record);
SAN_STATIC_ASSERT(WS_RESOURCES + 4 <= WORLD_STATS_SIZE, ws_resources_in_record);
SAN_STATIC_ASSERT(WS_SCENE_RECT + 4 <= WORLD_STATS_SIZE, ws_scene_rect_in_record);
SAN_STATIC_ASSERT(WS_SCENE_RECTS + 4 <= WORLD_STATS_SIZE, ws_scene_rects_in_record);
SAN_STATIC_ASSERT(WS_SCENE_SCRIPT + 4 <= WORLD_STATS_SIZE, ws_scene_script_in_record);
SAN_STATIC_ASSERT(WS_SHADE_TABLES + 4 <= WORLD_STATS_SIZE, ws_shade_tables_in_record);
SAN_STATIC_ASSERT(WS_WIDTH + 4 <= WORLD_STATS_SIZE, ws_width_in_record);
SAN_STATIC_ASSERT(WS_X_LEFT + 4 <= WORLD_STATS_SIZE, ws_x_left_in_record);
SAN_STATIC_ASSERT(WS_Y_TOP + 4 <= WORLD_STATS_SIZE, ws_y_top_in_record);
SAN_STATIC_ASSERT(ACTOR_ACTION_FLAGS + 4 <= ACTOR_RECORD_SIZE, actor_action_flags_in_record);
SAN_STATIC_ASSERT(ACTOR_AREA + 4 <= ACTOR_RECORD_SIZE, actor_area_in_record);
SAN_STATIC_ASSERT(ACTOR_BEHIND_SET + 4 <= ACTOR_RECORD_SIZE, actor_behind_set_in_record);
SAN_STATIC_ASSERT(ACTOR_COUNT_VALUE + 4 <= ACTOR_RECORD_SIZE, actor_count_value_in_record);
SAN_STATIC_ASSERT(ACTOR_DIRECTION + 4 <= ACTOR_RECORD_SIZE, actor_direction_in_record);
SAN_STATIC_ASSERT(ACTOR_FIELD_638 + 4 <= ACTOR_RECORD_SIZE, actor_field_638_in_record);
SAN_STATIC_ASSERT(ACTOR_FIELD_938 + 4 <= ACTOR_RECORD_SIZE, actor_field_938_in_record);
SAN_STATIC_ASSERT(ACTOR_FLAGS + 4 <= ACTOR_RECORD_SIZE, actor_flags_in_record);
SAN_STATIC_ASSERT(ACTOR_FRAME + 4 <= ACTOR_RECORD_SIZE, actor_frame_in_record);
SAN_STATIC_ASSERT(ACTOR_FRAME_COUNT + 4 <= ACTOR_RECORD_SIZE, actor_frame_count_in_record);
SAN_STATIC_ASSERT(ACTOR_GRAPHICS + 4 <= ACTOR_RECORD_SIZE, actor_graphics_in_record);
SAN_STATIC_ASSERT(ACTOR_HALF_HEIGHT + 4 <= ACTOR_RECORD_SIZE, actor_half_height_in_record);
SAN_STATIC_ASSERT(ACTOR_HALF_WIDTH + 4 <= ACTOR_RECORD_SIZE, actor_half_width_in_record);
SAN_STATIC_ASSERT(ACTOR_HAS_REFLECTION + 4 <= ACTOR_RECORD_SIZE, actor_has_reflection_in_record);
SAN_STATIC_ASSERT(ACTOR_KIND + 4 <= ACTOR_RECORD_SIZE, actor_kind_in_record);
SAN_STATIC_ASSERT(ACTOR_LAST_UPDATE + 4 <= ACTOR_RECORD_SIZE, actor_last_update_in_record);
SAN_STATIC_ASSERT(ACTOR_MASK_OBJECT + 4 <= ACTOR_RECORD_SIZE, actor_mask_object_in_record);
SAN_STATIC_ASSERT(ACTOR_NAME + 4 <= ACTOR_RECORD_SIZE, actor_name_in_record);
SAN_STATIC_ASSERT(ACTOR_PRIORITY + 4 <= ACTOR_RECORD_SIZE, actor_priority_in_record);
SAN_STATIC_ASSERT(ACTOR_REACTIONS + 4 <= ACTOR_RECORD_SIZE, actor_reactions_in_record);
SAN_STATIC_ASSERT(ACTOR_RECT + 4 <= ACTOR_RECORD_SIZE, actor_rect_in_record);
SAN_STATIC_ASSERT(ACTOR_REFLECTED_BY + 4 <= ACTOR_RECORD_SIZE, actor_reflected_by_in_record);
SAN_STATIC_ASSERT(ACTOR_REFLECTION + 4 <= ACTOR_RECORD_SIZE, actor_reflection_in_record);
SAN_STATIC_ASSERT(ACTOR_RESOURCE + 4 <= ACTOR_RECORD_SIZE, actor_resource_in_record);
SAN_STATIC_ASSERT(ACTOR_SCRIPT + 4 <= ACTOR_RECORD_SIZE, actor_script_in_record);
SAN_STATIC_ASSERT(ACTOR_SOUND + 4 <= ACTOR_RECORD_SIZE, actor_sound_in_record);
SAN_STATIC_ASSERT(ACTOR_STATUS + 4 <= ACTOR_RECORD_SIZE, actor_status_in_record);
SAN_STATIC_ASSERT(ACTOR_STEPS_DIAGONAL + 4 <= ACTOR_RECORD_SIZE, actor_steps_diagonal_in_record);
SAN_STATIC_ASSERT(ACTOR_STEPS_EW + 4 <= ACTOR_RECORD_SIZE, actor_steps_ew_in_record);
SAN_STATIC_ASSERT(ACTOR_STEPS_NS + 4 <= ACTOR_RECORD_SIZE, actor_steps_ns_in_record);
SAN_STATIC_ASSERT(ACTOR_TRANSPARENCY + 4 <= ACTOR_RECORD_SIZE, actor_transparency_in_record);
SAN_STATIC_ASSERT(ACTOR_WANDER_AREA + 4 <= ACTOR_RECORD_SIZE, actor_wander_area_in_record);
SAN_STATIC_ASSERT(ACTOR_X + 4 <= ACTOR_RECORD_SIZE, actor_x_in_record);
SAN_STATIC_ASSERT(ACTOR_X1 + 4 <= ACTOR_RECORD_SIZE, actor_x1_in_record);
SAN_STATIC_ASSERT(ACTOR_X2 + 4 <= ACTOR_RECORD_SIZE, actor_x2_in_record);
SAN_STATIC_ASSERT(ACTOR_Y + 4 <= ACTOR_RECORD_SIZE, actor_y_in_record);
SAN_STATIC_ASSERT(ACTOR_Y1 + 4 <= ACTOR_RECORD_SIZE, actor_y1_in_record);
SAN_STATIC_ASSERT(ACTOR_Y2 + 4 <= ACTOR_RECORD_SIZE, actor_y2_in_record);
SAN_STATIC_ASSERT(ACTION_FLAGS + 4 <= ACTION_RECORD_SIZE, action_flags_in_record);
SAN_STATIC_ASSERT(ACTION_GAME_FLAGS + 4 <= ACTION_RECORD_SIZE, action_game_flags_in_record);
SAN_STATIC_ASSERT(ACTION_ID + 4 <= ACTION_RECORD_SIZE, action_id_in_record);
SAN_STATIC_ASSERT(ACTION_LINKS + 4 <= ACTION_RECORD_SIZE, action_links_in_record);
SAN_STATIC_ASSERT(ACTION_NAME + 4 <= ACTION_RECORD_SIZE, action_name_in_record);
SAN_STATIC_ASSERT(ACTION_PALETTE + 4 <= ACTION_RECORD_SIZE, action_palette_in_record);
SAN_STATIC_ASSERT(ACTION_POLYGON + 4 <= ACTION_RECORD_SIZE, action_polygon_in_record);
SAN_STATIC_ASSERT(ACTION_SCRIPT + 4 <= ACTION_RECORD_SIZE, action_script_in_record);
SAN_STATIC_ASSERT(ACTION_SCRIPT_LEAVE + 4 <= ACTION_RECORD_SIZE, action_script_leave_in_record);
SAN_STATIC_ASSERT(ACTION_TYPE + 4 <= ACTION_RECORD_SIZE, action_type_in_record);
SAN_STATIC_ASSERT(OBJ_ACTION_FLAGS + 4 <= OBJECT_RECORD_SIZE, obj_action_flags_in_record);
SAN_STATIC_ASSERT(OBJ_CHANCE + 4 <= OBJECT_RECORD_SIZE, obj_chance_in_record);
SAN_STATIC_ASSERT(OBJ_FLAGS + 4 <= OBJECT_RECORD_SIZE, obj_flags_in_record);
SAN_STATIC_ASSERT(OBJ_FPS + 4 <= OBJECT_RECORD_SIZE, obj_fps_in_record);
SAN_STATIC_ASSERT(OBJ_FRAME + 4 <= OBJECT_RECORD_SIZE, obj_frame_in_record);
SAN_STATIC_ASSERT(OBJ_FRAME_COUNT + 4 <= OBJECT_RECORD_SIZE, obj_frame_count_in_record);
SAN_STATIC_ASSERT(OBJ_GAME_FLAGS + 4 <= OBJECT_RECORD_SIZE, obj_game_flags_in_record);
SAN_STATIC_ASSERT(OBJ_ID + 4 <= OBJECT_RECORD_SIZE, obj_id_in_record);
SAN_STATIC_ASSERT(OBJ_MASK_LINE + 4 <= OBJECT_RECORD_SIZE, obj_mask_line_in_record);
SAN_STATIC_ASSERT(OBJ_MASK_POLYGON + 4 <= OBJECT_RECORD_SIZE, obj_mask_polygon_in_record);
SAN_STATIC_ASSERT(OBJ_NAME + 4 <= OBJECT_RECORD_SIZE, obj_name_in_record);
SAN_STATIC_ASSERT(OBJ_PRIORITY + 4 <= OBJECT_RECORD_SIZE, obj_priority_in_record);
SAN_STATIC_ASSERT(OBJ_RANDOM_IDS + 20 <= OBJECT_RECORD_SIZE, obj_random_ids_in_record);
SAN_STATIC_ASSERT(OBJ_RECT + 4 <= OBJECT_RECORD_SIZE, obj_rect_in_record);
SAN_STATIC_ASSERT(OBJ_RESOURCE + 4 <= OBJECT_RECORD_SIZE, obj_resource_in_record);
SAN_STATIC_ASSERT(OBJ_SCRIPT + 4 <= OBJECT_RECORD_SIZE, obj_script_in_record);
SAN_STATIC_ASSERT(OBJ_SOUND + 4 <= OBJECT_RECORD_SIZE, obj_sound_in_record);
SAN_STATIC_ASSERT(OBJ_STATUS + 4 <= OBJECT_RECORD_SIZE, obj_status_in_record);
SAN_STATIC_ASSERT(OBJ_TICK + 4 <= OBJECT_RECORD_SIZE, obj_tick_in_record);
SAN_STATIC_ASSERT(OBJ_TRACK + 4 <= OBJECT_RECORD_SIZE, obj_track_in_record);
SAN_STATIC_ASSERT(OBJ_TRANSPARENCY + 4 <= OBJECT_RECORD_SIZE, obj_transparency_in_record);
SAN_STATIC_ASSERT(OBJ_WAIT + 4 <= OBJECT_RECORD_SIZE, obj_wait_in_record);
SAN_STATIC_ASSERT(OBJ_X + 4 <= OBJECT_RECORD_SIZE, obj_x_in_record);
SAN_STATIC_ASSERT(OBJ_Y + 4 <= OBJECT_RECORD_SIZE, obj_y_in_record);
SAN_STATIC_ASSERT(WS_OBJECTS + 400 * OBJECT_RECORD_SIZE <= WS_ACTORS, objects_before_actors);
SAN_STATIC_ASSERT(WS_ACTORS + 50 * ACTOR_RECORD_SIZE <= WS_PATHS, actors_before_paths);
SAN_STATIC_ASSERT(WS_PATHS + 50 * 1448 <= WS_ACTIONS, paths_before_actions);
SAN_STATIC_ASSERT(SCRIPT_VARIABLE + 4 <= SCRIPT_COUNTER, script_variable_before_counter);
SAN_STATIC_ASSERT(SCRIPT_COUNTER + 4 <= SCRIPT_RECORD_SIZE, script_counter_in_record);
SAN_STATIC_ASSERT(SCRIPT_LINES * SCRIPT_COMMAND_SIZE <= SCRIPT_VARIABLE, script_commands_fit);
