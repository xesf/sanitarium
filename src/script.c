/*
 * script.c - the scene scripts (see script.h).
 */

#include "script.h"
#include "world.h"

struct script_queue g_scripts;

void script_reset(void)
{
    int i;

    for (i = 0; i < SCRIPT_QUEUE_SIZE; i++) {
        g_scripts.entries[i].script = -1;
        g_scripts.entries[i].line = 0;
        g_scripts.entries[i].actor = 0;
        g_scripts.entries[i].next = g_scripts.entries[i].prev = 0;
    }
    g_scripts.first = g_scripts.last = 0;
}

/* sntrm.exe 0x401000 Script_isInQueue. Like the original, it looks at
 * entries 1 .. 9 whether they are linked or not. */
int script_in_queue(int script)
{
    int i;

    for (i = 1; i < SCRIPT_QUEUE_SIZE; i++) {
        if (g_scripts.entries[i].script == script) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x401050 Script_queueScript. A full queue drops the script,
 * as the original does. */
void script_queue(int script, int actor)
{
    struct script_entry *e;
    int i;

    if (g_scripts.skip) {
        return;
    }
    for (i = 1; i < SCRIPT_QUEUE_SIZE && g_scripts.entries[i].script != -1; i++) {
    }
    if (i == SCRIPT_QUEUE_SIZE) {
        return;
    }
    if (script >= 0 && (u32)script < g_world.file.script_count) {
        wr_u32(g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE + SCRIPT_COUNTER, 0);
    }
    e = &g_scripts.entries[i];
    e->next = e->prev = 0;
    if (g_scripts.first != 0) {
        g_scripts.entries[g_scripts.last].next = i;
        e->prev = g_scripts.last;
    } else {
        g_scripts.first = i;
    }
    g_scripts.last = i;
    e->script = script;
    e->line = 0;
    e->actor = actor;
    san_log("script %d queued for actor %d (not run: no interpreter yet)\n", script, actor);
}
