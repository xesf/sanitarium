/*
 * script.h - the scene scripts ("action lists") and the queue that runs
 * them.
 *
 * A script is a record of SCRIPT_RECORD_SIZE bytes: 161 commands of
 * SCRIPT_COMMAND_SIZE bytes (a line count in the first, the opcode, nine
 * parameters), then a variable (opcodes 0x54 and 0x55) and a counter.
 * Commands keep their own state in their parameters (a wait started, a
 * sound playing), so the records are changed as they run.
 *
 * The queue holds up to 9 scripts, each with the line it is at and the
 * actor it runs for, linked in the order they were queued. Every scene
 * frame runs each queued script until it ends or waits; one that waits
 * goes on at the same line next frame.
 */

#ifndef SAN_SCRIPT_H
#define SAN_SCRIPT_H

#include "sanitarium.h"

#define SCRIPT_QUEUE_SIZE 10    /* entry 0 is never used */
#define SCRIPT_COMMAND_SIZE 0x2C
#define SCRIPT_LINES 161
#define SCRIPT_VARIABLE 0x1BB0  /* field_1BB0 */

struct script_entry {
    int script;                 /* -1: free */
    int line;
    int actor;
    int next, prev;             /* entry indices, 0: none */
};

struct script_queue {
    struct script_entry entries[SCRIPT_QUEUE_SIZE];
    int first, last;
    int skip;                   /* g_skipProcessing: nothing is queued */
};

extern struct script_queue g_scripts;

/* Set by --shot: there is no window, so the blocking palette fades of
 * the scripts are skipped. */
extern int g_script_headless;

/* sntrm.exe 0x401020 Script_resetQueue */
void script_reset(void);
/* sntrm.exe 0x401050 Script_queueScript */
void script_queue(int script, int actor);
/* sntrm.exe 0x401000 Script_isInQueue */
int script_in_queue(int script);
/* sntrm.exe 0x402120 Script_process: runs the queue for one frame.
 * Returns 1 when a script left the scene. */
int script_process(void);

/* The actor's 8 item slots (Actor_process_41BDB0 / 41BC00 / 41BCC0). */
int script_has_item(int actor, int item, int count);
void script_add_item(int actor, int item, int count);
void script_remove_item(int actor, int item, int count);
/* sntrm.exe 0x40A230 Actor_hide and 0x40A210 Actor_show */
void script_actor_hide(int actor);
void script_actor_show(int actor);

/* Print each command run (SAN_SCRIPT_TRACE, the debug menu). */
extern int g_script_trace;

#endif /* SAN_SCRIPT_H */
