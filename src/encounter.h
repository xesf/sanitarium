/*
 * encounter.h - conversations (Encounter_*, sntrm.exe 0x411A50 ..
 * 0x414370).
 *
 * SNTRM.DAT holds the encounter variables and one 109 byte record per
 * encounter: the base of its texts, its script (a pack 0 resource of 4
 * byte commands) and 50 keywords, each a text number with flags (0x8000
 * shown, 0x4000 seen elsewhere, 0x2000 already chosen). An encounter
 * shows a box with the two portraits and the keywords the player can
 * choose; a choice runs the script, which plays the lines that follow.
 *
 * The original switches the window's event handler to
 * Encounter_handleEvent while one runs; here world_update calls
 * encounter_frame after the scene's own frame, and world_draw calls
 * encounter_draw over the scene.
 */

#ifndef SAN_ENCOUNTER_H
#define SAN_ENCOUNTER_H

#include "sanitarium.h"

/* sntrm.exe 0x411A50 Encounter_load: SNTRM.DAT. 0 when missing. */
int encounter_load(void);

/* sntrm.exe 0x414370 Encounter_run, then Encounter_handleEvent's
 * WM_ASYLUM_INIT. `exit_disabled`: the player stays disabled after it
 * (script opcode 0x25's fifth parameter). Returns 0 for index < 0. */
int encounter_run(int index, int object1, int object2, int actor, int exit_disabled);

/* sntrm.exe 0x413650 Encounter_event_update with 0x411D90
 * Encounter_updateScreen, once a frame while g_world.encounter is set. */
void encounter_frame(void);

/* Before each scene frame: the player gets back control the frame after
 * an encounter (Scene_handleEvent, g_encounter_flag1). */
void encounter_scene_frame(void);

/* What the last frame drew: the box, portraits, keywords or line. */
void encounter_draw(void);

/* Input while one runs (Encounter_event_mouse / Encounter_event_key),
 * in 640 x 480 view coordinates; the pointer is -1 when there is none.
 * Without a pointer the directions move between the keywords. */
void encounter_input(int pointer_x, int pointer_y);

/* Not in the original (the walkthrough's autoplay): the pad's focus on
 * the first keyword shown never chosen. 1 in focus, 0 none left, -1 not
 * now, -2 a line under way. */
int encounter_focus_unasked(void);

/* Not in the original (the walkthrough's autoplay): whether the script
 * is still to run, as the talk opens or after an animation. Left then,
 * the talk ends before its first line. */
int encounter_script_due(void);

/* The variables (Encounter_getVariable / setVariable), for the
 * scripts and the save files. */
int encounter_variable(int index);
void encounter_set_variable(int index, int value);

/* The save files' "Encounter Data" (encounter_item_count records of
 * ENCOUNTER_ITEM_SIZE bytes, as in SNTRM.DAT) and "Encounter
 * Variables" (encounter_variable_count of 2 bytes). */
#define ENCOUNTER_ITEM_SIZE 109
int encounter_item_count(void);
u8 *encounter_items(void);
int encounter_variable_count(void);

/* Not in the original (the walkthrough's autoplay): the pad's focus on
 * keyword `number`. 1 in focus, 0 not shown, -1 not now. */
int encounter_focus_keyword(int number);

/* Not in the original: a watcher, for the walkthrough's log; NULL (a
 * test) when none. `index` is the encounter; `keyword` the number chosen
 * (KEYWORD, its text in `text`) or the actor talked to (START). */
enum encounter_event { ENCOUNTER_EVENT_START, ENCOUNTER_EVENT_KEYWORD, ENCOUNTER_EVENT_END };
extern void (*g_encounter_watch)(enum encounter_event event, int index, int keyword, const char *text);

/* Show the lines' text (cfgShowEncounterSubtitles). */
extern int g_encounter_subtitles;

#endif /* SAN_ENCOUNTER_H */
